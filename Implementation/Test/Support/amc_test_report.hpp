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

#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <pugixml.hpp>

namespace AMCTest {

	using Clock = std::chrono::steady_clock;

	inline double elapsedSeconds(Clock::time_point start)
	{
		return std::chrono::duration<double>(Clock::now() - start).count();
	}

	struct sTestResult {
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

	class CTestReport {
		pugi::xml_document m_Document;
		pugi::xml_node m_Suite;
		Clock::time_point m_Start = Clock::now();

	public:
		sTestResult result;

		CTestReport(const char* name, bool filtered)
			: m_Suite(m_Document.append_child("testsuite"))
		{
			m_Suite.append_attribute("name") = name;
			m_Suite.append_attribute("filtered") = filtered;
		}

		pugi::xml_node addCase(const std::string& group, const std::string& name)
		{
			auto test = m_Suite.append_child("testcase");
			test.append_attribute("classname") = group.c_str();
			test.append_attribute("name") = name.c_str();
			return test;
		}

		void error(pugi::xml_node test, const std::string& message, const char* type = "SetupError")
		{
			++result.m_nSetupErrors;
			auto error = test.append_child("error");
			error.append_attribute("type") = type;
			error.append_attribute("message") = message.c_str();
			error.text().set(message.c_str());
		}

		void record(pugi::xml_node test, double seconds, bool passed, const std::string& message,
			bool mandatory = true, const char* failureType = nullptr)
		{
			test.append_attribute("time") = seconds;
			++result.m_nAttempted;
			if (passed) {
				++result.m_nPassed;
				return;
			}
			if (mandatory)
				++result.m_nMandatoryFailed;
			else
				++result.m_nOptionalFailed;
			auto failure = test.append_child("failure");
			failure.append_attribute("type") = failureType ? failureType : (mandatory ? "MandatoryFailure" : "OptionalFailure");
			failure.append_attribute("message") = message.c_str();
			failure.text().set(message.c_str());
		}

		void save(const std::string& path)
		{
			if (path.empty())
				return;
			m_Suite.append_attribute("time") = elapsedSeconds(m_Start);
			m_Suite.append_attribute("tests") = result.m_nAttempted + result.m_nSkipped + result.m_nSetupErrors;
			m_Suite.append_attribute("failures") = result.m_nMandatoryFailed + result.m_nOptionalFailed;
			m_Suite.append_attribute("errors") = result.m_nSetupErrors;
			m_Suite.append_attribute("skipped") = result.m_nSkipped;
			if (!m_Document.save_file(path.c_str()))
				throw std::runtime_error("Could not write JUnit report: " + path);
		}
	};
}
