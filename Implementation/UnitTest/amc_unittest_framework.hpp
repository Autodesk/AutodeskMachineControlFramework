/*++

Copyright (C) 2025 Autodesk Inc.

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

#ifndef __AMC_UNITTEST_FRAMEWORK
#define __AMC_UNITTEST_FRAMEWORK


#include "amc_unittest_group.hpp"
#include "amc_unittest_io.hpp"

#include <vector>
#include <map>

namespace AMCUnitTest {

	struct sUnitTestResult {
		uint32_t m_nAttempted = 0;
		uint32_t m_nPassed = 0;
		uint32_t m_nMandatoryFailed = 0;
		uint32_t m_nOptionalFailed = 0;
		uint32_t m_nSkipped = 0;
		uint32_t m_nSetupErrors = 0;

		bool successful() const
		{
			return m_nAttempted > 0 && m_nMandatoryFailed == 0 && m_nSetupErrors == 0;
		}
	};

	class CUnitTestFramework : public CUnitTestOwner {
	private:
		std::map<std::string, PUnitTestGroup> m_TestGroupMap;
		std::vector<PUnitTestGroup> m_TestGroupList;
		PUnitTestIO m_pIO;

	public:

		CUnitTestFramework(PUnitTestIO pIO);

		virtual ~CUnitTestFramework();

		void registerTestGroup(PUnitTestGroup pTestGroup);

		sUnitTestResult runAllTests(const std::string& sJUnitFile = "", const std::string& sGroupFilter = "",
			const std::string& sTestFilter = "", bool bListOnly = false);

		void logTestWarning(const std::string& sMessage) override;

		void logTestInfo(const std::string& sMessage)  override;

	};
	
	
}

#endif //__AMCTEST_UNITTEST_FRAMEWORK
