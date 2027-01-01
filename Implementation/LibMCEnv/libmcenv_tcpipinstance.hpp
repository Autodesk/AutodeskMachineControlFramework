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


#ifndef __LIBMCDRIVER_TCPIPINSTANCE
#define __LIBMCDRIVER_TCPIPINSTANCE

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>
#include <memory>


namespace LibMCEnv {
namespace Impl {


	class CTCPIPSocketConnection {
	private:
#ifdef _WIN32
		uintptr_t m_Socket;
#else
		int m_Socket;
#endif
		uint32_t m_TimeoutInMs;
		std::vector<uint8_t> m_Pending;

	public:

		CTCPIPSocketConnection(const std::string & sIPAddress, uint32_t nPort, uint32_t nTimeoutInMs);
		
		~CTCPIPSocketConnection();
		
		void sendBuffer (const uint8_t * pBuffer, size_t nCount);

		void receiveBuffer(std::vector<uint8_t>& Buffer, size_t nCount, bool bMustReceiveAll, uint32_t nTimeOutInMs);

		void receiveUntil(std::vector<uint8_t>& buffer, size_t count, bool fixed, std::chrono::steady_clock::time_point deadline);

		void disconnect();

		bool isConnected();

		bool waitForData(uint32_t timeOutInMS);

		static void initializeNetworking();

	};

	typedef std::shared_ptr<CTCPIPSocketConnection> PTCPIPSocketConnection;

} // namespace Impl
} // namespace LibMCEnv

#endif // __LIBMCDRIVER_TCPIPINSTANCE
