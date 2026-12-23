/*++

Copyright (C) 2026 Autodesk Inc.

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

Abstract: This is the class declaration of CScanLabSDKJournal, shared by the RTC6 and the RTC4 SDK wrappers.

*/


#ifndef __LIBMCDRIVER_SCANLAB_SDKJOURNAL
#define __LIBMCDRIVER_SCANLAB_SDKJOURNAL

#include <memory>
#include <map>
#include <string>
#include <vector>
#include <fstream>
#include <mutex>
#include <chrono>

namespace LibMCDriver_ScanLab {
	namespace Impl {

		class CScanLabSDKJournal {
		private:
			std::map<std::string, uint32_t> m_DefinedVariables;
			// Explicit stream buffer, installed before the file is opened. The journal records every
			// single SDK call, so on list-heavy paths (millions of microvectors) a per-line flush
			// dominates the runtime. See writeCLine().
			std::vector<char> m_StreamBuffer;
			std::ofstream m_CStream;
			std::mutex m_Mutex;
			std::chrono::steady_clock::time_point m_LastFlushTime;

			void writeCLine(const std::string & sLine);

		public:

			CScanLabSDKJournal(const std::string & sDebugFileName);
			virtual ~CScanLabSDKJournal();

			void logCall (const std::string & sFunctionName, const std::string & sCParameters);

			std::string defineDoubleVariable(const std::string & sVariableBaseName);
			std::string defineUint32Variable(const std::string& sVariableBaseName);
			std::string defineInt32Variable(const std::string& sVariableBaseName);

			std::string getVariableSuffix(const std::string& sVariableBaseName);

			std::string escapeString(const std::string & sString);
		};

		typedef std::shared_ptr<CScanLabSDKJournal> PScanLabSDKJournal;

	} 
} 

#endif // __LIBMCDRIVER_SCANLAB_SDKJOURNAL
