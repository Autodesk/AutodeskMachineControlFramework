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

#ifndef __AMCTEST_DEFINITION
#define __AMCTEST_DEFINITION


#include <string>
#include <memory>
#include <map>
#include <vector>
#include <stdexcept>

#include "libmcdata_dynamic.hpp"


namespace AMCTest {
	uint32_t parsePositive(const std::string& value, const std::string& option);

	struct CInstanceFailure : std::runtime_error { using std::runtime_error::runtime_error; };
	struct CTestTimeout : std::runtime_error { using std::runtime_error::runtime_error; };
	

	class CTestDefinition {
	private:
		std::string m_sDescription;
		std::vector<std::string> m_Instances;
		std::map<std::string, bool> m_ExpectFailure;
	public:
		std::string name;
		uint32_t timeoutMS = 180000;
		std::map<std::string, std::string> overrides;
		bool restart = false;
		std::map<std::string, std::string> restartOverrides;

		CTestDefinition(const std::string & sDescription);
		virtual ~CTestDefinition();

		void addInstance(const std::string & sInstanceName);
		void expect(const std::string& instance, bool failure);
		bool expectsFailure(const std::string& instance) const;

		bool hasInstances();

		std::string getDescription ();
		std::vector<std::string> & getInstances ();
	};

	typedef std::shared_ptr<CTestDefinition> PTestDefinition;
		

	
	
	
}

#endif //__AMCTEST_DEFINITION
