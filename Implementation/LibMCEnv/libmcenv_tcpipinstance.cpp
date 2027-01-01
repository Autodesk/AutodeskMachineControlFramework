/*++

Copyright (C) 2020 Autodesk Inc.

All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
    * Redistributions of source code must retain the above copyright
      notice, this list of conditions and the following disclaimer.
    * Redistributions in binary form must reproduce the above copyright
      notice, this list of conditions and the following disclaimer in the
      documentation and/or other materials provided with the distribution.
    * Neither the name of the Autodesk Inc. nor the
      names of its contributors may be used to endorse or promote products
      derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS 'AS IS' AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL AUTODESK INC. BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.


*/

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "libmcenv_tcpipinstance.hpp"
#include "libmcenv_interfaceexception.hpp"

#include <algorithm>
#include <climits>

using namespace LibMCEnv::Impl;

namespace {
	using Clock = std::chrono::steady_clock;
	constexpr size_t maxTransfer = 256 * 1024 * 1024;
#ifdef _WIN32
	using Socket = SOCKET;
	constexpr Socket invalidSocket = INVALID_SOCKET;
	constexpr int sendFlags = 0;

	void closeSocket(Socket socket) { closesocket(socket); }
	bool retryIO() { return WSAGetLastError() == WSAEWOULDBLOCK; }

	bool setNonblocking(Socket socket)
	{
		u_long enabled = 1;
		return ioctlsocket(socket, FIONBIO, &enabled) == 0;
	}
#else
	using Socket = int;
	constexpr Socket invalidSocket = -1;
	constexpr int sendFlags = MSG_NOSIGNAL;

	void closeSocket(Socket socket) { close(socket); }
	bool retryIO() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

	bool setNonblocking(Socket socket)
	{
		int flags = fcntl(socket, F_GETFL);
		return flags >= 0 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
	}
#endif

	// Use a single monotonic deadline across fragments. A zero timeout still
	// polls once so callers can consume data already queued by the OS.
	int waitForSocket(Socket socket, bool writing, Clock::time_point deadline)
	{
		for (;;) {
			auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
			int ms = static_cast<int>(std::clamp<int64_t>(remaining, 0, INT_MAX));
#ifdef _WIN32
			fd_set ready, errors;
			FD_ZERO(&ready);
			FD_ZERO(&errors);
			FD_SET(socket, &ready);
			FD_SET(socket, &errors);
			timeval timeout{ms / 1000, (ms % 1000) * 1000};
			int result = select(0, writing ? nullptr : &ready, writing ? &ready : nullptr, &errors, &timeout);
			if (result == SOCKET_ERROR && WSAGetLastError() == WSAEINTR)
				continue;
#else
			pollfd descriptor{socket, static_cast<short>(writing ? POLLOUT : POLLIN), 0};
			int result = poll(&descriptor, 1, ms);
			if (result < 0 && errno == EINTR)
				continue;
#endif
			if (result != 0 || Clock::now() >= deadline)
				return result;
		}
	}

	bool connectSocket(Socket socket, const addrinfo& endpoint, Clock::time_point deadline)
	{
		if (!setNonblocking(socket))
			return false;
		if (connect(socket, endpoint.ai_addr, static_cast<int>(endpoint.ai_addrlen)) == 0)
			return true;
#ifdef _WIN32
		if (!retryIO())
			return false;
		int length = sizeof(int);
#else
		if (errno != EINPROGRESS)
			return false;
		socklen_t length = sizeof(int);
#endif
		if (waitForSocket(socket, true, deadline) <= 0)
			return false;
		int error = 0;
		return getsockopt(socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &length) == 0 && !error;
	}
}

CTCPIPSocketConnection::CTCPIPSocketConnection(const std::string& sIPAddress, uint32_t nPort, uint32_t nTimeoutInMs)
	: m_Socket(invalidSocket), m_TimeoutInMs(nTimeoutInMs)
{
	if (nPort == 0 || nPort > 65535)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

	addrinfo hints{};
#ifdef _WIN32
	hints.ai_family = AF_UNSPEC;
#else
	hints.ai_family = AF_INET;
	hints.ai_flags = AI_NUMERICHOST;
#endif
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;
	addrinfo* addresses = nullptr;
	if (getaddrinfo(sIPAddress.c_str(), std::to_string(nPort).c_str(), &hints, &addresses) != 0 || !addresses)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNOTGETADDRESSINFO, sIPAddress);

	std::unique_ptr<addrinfo, decltype(&freeaddrinfo)> owner(addresses, &freeaddrinfo);
	const auto deadline = Clock::now() + std::chrono::milliseconds(m_TimeoutInMs);
	for (auto* entry = addresses; entry; entry = entry->ai_next) {
		Socket candidate = socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
		if (candidate == invalidSocket)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNOTCREATESOCKET);

		if (connectSocket(candidate, *entry, deadline)) {
			m_Socket = candidate;
			return;
		}
		closeSocket(candidate);
	}
	throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNOTCONNECT, sIPAddress + ":" + std::to_string(nPort));
}

CTCPIPSocketConnection::~CTCPIPSocketConnection()
{
	disconnect();
}

void CTCPIPSocketConnection::sendBuffer(const uint8_t* pBuffer, size_t nCount)
{
	if (nCount > maxTransfer)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_SENDCOUNTEXCEEDSMAXIMUM);
	if (!isConnected())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_SOCKETNOTCONNECTED);
	if (!pBuffer && nCount)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

	const auto deadline = Clock::now() + std::chrono::milliseconds(m_TimeoutInMs);
	size_t sent = 0;
	while (sent < nCount) {
		if (waitForSocket(m_Socket, true, deadline) > 0) {
			auto count = send(m_Socket, reinterpret_cast<const char*>(pBuffer + sent), static_cast<int>(nCount - sent), sendFlags);
			if (count > 0) {
				sent += count;
				continue;
			}
			if (count < 0 && retryIO() && Clock::now() < deadline)
				continue;
		}
		// Once a prefix has been sent it is unsafe to retry the whole message.
		disconnect();
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_SENDERROR);
	}
}

bool CTCPIPSocketConnection::waitForData(uint32_t timeOutInMS)
{
	if (!isConnected())
		return false;
	if (!m_Pending.empty())
		return true;
	const auto deadline = Clock::now() + std::chrono::milliseconds(timeOutInMS);
	int ready = waitForSocket(m_Socket, false, deadline);
	if (!ready)
		return false;
	if (ready > 0) {
		char byte;
		auto count = recv(m_Socket, &byte, 1, MSG_PEEK);
		if (count > 0)
			return true;
		if (count == 0) {
			disconnect();
			return false;
		}
		if (retryIO())
			return false;
	}
	disconnect();
	throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_RECEIVEERROR);
}

void CTCPIPSocketConnection::receiveBuffer(std::vector<uint8_t>& buffer, size_t count, bool fixed, uint32_t timeoutInMs)
{
	receiveUntil(buffer, count, fixed, Clock::now() + std::chrono::milliseconds(timeoutInMs));
}

void CTCPIPSocketConnection::receiveUntil(std::vector<uint8_t>& buffer, size_t count, bool fixed, Clock::time_point deadline)
{
	if (count > maxTransfer)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_RECEIVECOUNTEXCEEDSMAXIMUM);
	if (!isConnected())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_SOCKETNOTCONNECTED);
	if (!count)
		return;

	// An incomplete fixed packet stays available for the next read.
	if (m_Pending.size() >= count || (!fixed && !m_Pending.empty())) {
		auto end = m_Pending.begin() + (std::min)(count, m_Pending.size());
		buffer.insert(buffer.end(), m_Pending.begin(), end);
		m_Pending.erase(m_Pending.begin(), end);
		return;
	}

	const size_t offset = buffer.size();
	buffer.resize(offset + count);
	size_t received = m_Pending.size();
	std::copy(m_Pending.begin(), m_Pending.end(), buffer.begin() + offset);
	m_Pending.clear();
	while (received < count) {
		int ready = waitForSocket(m_Socket, false, deadline);
		if (!ready) {
			m_Pending.assign(buffer.begin() + offset, buffer.begin() + offset + received);
			buffer.resize(offset);
			return;
		}
		if (ready > 0) {
			auto bytes = recv(m_Socket, reinterpret_cast<char*>(buffer.data() + offset + received),
				static_cast<int>(count - received), 0);
			if (bytes > 0) {
				received += bytes;
				if (!fixed)
					break;
				continue;
			}
			if (bytes == 0) {
				disconnect();
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONNECTIONCLOSED);
			}
			if (retryIO())
				continue;
		}
		disconnect();
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_RECEIVEERROR);
	}
	buffer.resize(offset + received);
}

void CTCPIPSocketConnection::disconnect()
{
	if (isConnected())
		closeSocket(m_Socket);
	m_Socket = invalidSocket;
	m_Pending.clear();
}

bool CTCPIPSocketConnection::isConnected()
{
	return m_Socket != invalidSocket;
}

void CTCPIPSocketConnection::initializeNetworking()
{
#ifdef _WIN32
	struct Winsock {
		Winsock()
		{
			WSADATA data{};
			if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNOTCREATESOCKET);
		}
		~Winsock() { WSACleanup(); }
	};
	static Winsock networking;
#endif
}

