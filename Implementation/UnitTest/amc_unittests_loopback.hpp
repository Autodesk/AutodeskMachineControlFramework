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

#pragma once

#include <cstdint>
#include <cstddef>
#include <functional>
#include <memory>
#include <vector>

namespace AMCUnitTest {

	// A single scripted peer. Listen on an ephemeral IPv4 loopback port only.
	// Keep the listener open across sessions so a client can reconnect to it.
	class CLoopbackDevice {
		using Buffer = std::vector<uint8_t>;
		struct SImpl;
		std::unique_ptr<SImpl> m_Impl;

	public:
		static constexpr const char* address = "127.0.0.1";
		explicit CLoopbackDevice(bool listenForClients = true);
		~CLoopbackDevice();

		uint16_t port() const;
		void acceptClient();
		void closeClient();
		bool clientClosed();
		void sendBytes(const Buffer& bytes);
		Buffer receiveBytes(std::size_t count);
		void sendFragments(const Buffer& bytes, std::size_t split);

		// Run the peer script in a worker and propagate both sides' errors to the test.
		void run(const std::function<void()>& peer, const std::function<void()>& client);

		// Check the complete request against independent wire bytes. Return the
		// transaction ID so the reply can echo it without assuming a particular seed.
		struct SRequest {
			uint16_t transaction;
			Buffer pdu;
		};
		SRequest receiveRequest();
		uint16_t expectRequest(const Buffer& pdu);
		static Buffer response(uint16_t transaction, const Buffer& pdu);
		void transact(const Buffer& request, const Buffer& reply, const std::function<void()>& client);
	};
}
