/*++

Copyright (C) 2022 Autodesk Inc.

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

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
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

#include "amc_unittests_loopback.hpp"

#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <chrono>
#include <future>
#include <stdexcept>
#include <thread>

namespace AMCUnitTest {
	namespace {
#ifdef _WIN32
		using Socket = SOCKET;
		using AddressLength = int;
		constexpr Socket invalid = INVALID_SOCKET;
		constexpr int sendFlags = 0;
#else
		using Socket = int;
		using AddressLength = socklen_t;
		constexpr Socket invalid = -1;
		constexpr int sendFlags = MSG_NOSIGNAL;
#endif
		constexpr int timeoutMS = 5000;

		void closeSocket(Socket& socket)
		{
			if (socket == invalid)
				return;
#ifdef _WIN32
			closesocket(socket);
#else
			close(socket);
#endif
			socket = invalid;
		}

		void awaitReadable(Socket socket)
		{
#ifdef _WIN32
			fd_set reads;
			FD_ZERO(&reads);
			FD_SET(socket, &reads);
			timeval timeout{timeoutMS / 1000, 0};
			int ready = select(0, &reads, nullptr, nullptr, &timeout);
#else
			pollfd descriptor{socket, POLLIN, 0};
			int ready = poll(&descriptor, 1, timeoutMS);
#endif
			if (ready != 1)
				throw std::runtime_error("Loopback device timed out waiting for the client");
		}
	}

	struct CLoopbackDevice::SImpl {
		Socket listener = invalid;
		Socket client = invalid;
		uint16_t port = 0;

		SImpl()
		{
#ifdef _WIN32
			WSADATA data{};
			if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
				throw std::runtime_error("Loopback Winsock initialization failed");
#endif
		}

		~SImpl()
		{
			closeSocket(client);
			closeSocket(listener);
#ifdef _WIN32
			WSACleanup();
#endif
		}
	};

	CLoopbackDevice::CLoopbackDevice(bool listenForClients) : m_Impl(std::make_unique<SImpl>())
	{
		auto& listener = m_Impl->listener;
		listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		sockaddr_in endpoint{};
		endpoint.sin_family = AF_INET;
		endpoint.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		AddressLength size = sizeof(endpoint);
		if (listener == invalid || ::bind(listener, reinterpret_cast<sockaddr*>(&endpoint), size) != 0 ||
			getsockname(listener, reinterpret_cast<sockaddr*>(&endpoint), &size) != 0)
			throw std::runtime_error("Cannot bind loopback device");
		m_Impl->port = ntohs(endpoint.sin_port);
		if (listenForClients && listen(listener, 4) != 0)
			throw std::runtime_error("Cannot listen on loopback device");
	}

	CLoopbackDevice::~CLoopbackDevice() = default;

	uint16_t CLoopbackDevice::port() const
	{
		return m_Impl->port;
	}

	void CLoopbackDevice::acceptClient()
	{
		closeClient();
		awaitReadable(m_Impl->listener);
		auto& client = m_Impl->client;
		client = accept(m_Impl->listener, nullptr, nullptr);
#ifdef _WIN32
		DWORD timeout = timeoutMS;
#else
		timeval timeout{timeoutMS / 1000, 0};
#endif
		if (client == invalid || setsockopt(client, SOL_SOCKET, SO_SNDTIMEO,
			reinterpret_cast<const char*>(&timeout), sizeof(timeout)) != 0)
			throw std::runtime_error("Cannot set up loopback session");
	}

	void CLoopbackDevice::closeClient()
	{
		closeSocket(m_Impl->client);
	}

	bool CLoopbackDevice::clientClosed()
	{
		awaitReadable(m_Impl->client);
		char byte;
		return recv(m_Impl->client, &byte, 1, MSG_PEEK) == 0;
	}

	void CLoopbackDevice::sendBytes(const Buffer& bytes)
	{
		size_t offset = 0;
		while (offset < bytes.size()) {
			auto sent = send(m_Impl->client, reinterpret_cast<const char*>(bytes.data() + offset),
				static_cast<int>(bytes.size() - offset), sendFlags);
			if (sent <= 0)
				throw std::runtime_error("Loopback write failed");
			offset += sent;
		}
	}

	CLoopbackDevice::Buffer CLoopbackDevice::receiveBytes(size_t count)
	{
		Buffer bytes(count);
		size_t offset = 0;
		while (offset < count) {
			awaitReadable(m_Impl->client);
			auto received = recv(m_Impl->client, reinterpret_cast<char*>(bytes.data() + offset),
				static_cast<int>(count - offset), 0);
			if (received <= 0)
				throw std::runtime_error("Client closed during loopback read");
			offset += received;
		}
		return bytes;
	}

	void CLoopbackDevice::sendFragments(const Buffer& bytes, size_t split)
	{
		if (split == 0 || split >= bytes.size())
			throw std::runtime_error("Invalid loopback fragment boundary");
		sendBytes(Buffer(bytes.begin(), bytes.begin() + split));
		// Model a delayed remainder. Correctness does not depend on packet coalescing.
		std::this_thread::sleep_for(std::chrono::milliseconds(15));
		sendBytes(Buffer(bytes.begin() + split, bytes.end()));
	}

	void CLoopbackDevice::run(const std::function<void()>& peer, const std::function<void()>& client)
	{
		std::promise<void> finished;
		auto done = finished.get_future();
		auto worker = std::async(std::launch::async, [&]() {
			try {
				peer();
				// Wake a blocked client even if the implementation ignores its own timeout.
				if (done.wait_for(std::chrono::milliseconds(timeoutMS)) != std::future_status::ready)
					throw std::runtime_error("Loopback client did not finish in time");
			}
			catch (...) {
				closeClient();
				throw;
			}
		});
		try {
			client();
		}
		catch (...) {
			finished.set_value();
			worker.get();
			throw;
		}
		finished.set_value();
		worker.get();
	}

	CLoopbackDevice::SRequest CLoopbackDevice::receiveRequest()
	{
		auto header = receiveBytes(7);
		const size_t length = (size_t(header[4]) << 8) | header[5];
		if (header[2] || header[3] || header[6] != 255 || length < 2 || length > 254)
			throw std::runtime_error("Unexpected Modbus request header");
		const uint16_t transaction = (uint16_t(header[0]) << 8) | header[1];
		return {transaction, receiveBytes(length - 1)};
	}

	uint16_t CLoopbackDevice::expectRequest(const Buffer& pdu)
	{
		auto request = receiveRequest();
		if (request.pdu != pdu)
			throw std::runtime_error("Unexpected Modbus function or request data");
		return request.transaction;
	}

	CLoopbackDevice::Buffer CLoopbackDevice::response(uint16_t transaction, const Buffer& pdu)
	{
		const auto length = pdu.size() + 1;
		Buffer bytes{uint8_t(transaction >> 8), uint8_t(transaction), 0, 0, uint8_t(length >> 8), uint8_t(length), 255};
		bytes.insert(bytes.end(), pdu.begin(), pdu.end());
		return bytes;
	}

	void CLoopbackDevice::transact(const Buffer& request, const Buffer& reply, const std::function<void()>& client)
	{
		run([&]() { sendBytes(response(expectRequest(request), reply)); }, client);
	}
}
