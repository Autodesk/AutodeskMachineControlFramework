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


#include "amc_unittest_framework.hpp"
#include "pugixml.hpp"
#include <chrono>


using namespace AMCUnitTest;


CUnitTestFramework::CUnitTestFramework(PUnitTestIO pIO)
	: m_pIO (pIO)
{
	if (pIO == nullptr)
		throw std::runtime_error ("Invalid UnitTest IO parameter");
}

CUnitTestFramework::~CUnitTestFramework()
{

}

void CUnitTestFramework::registerTestGroup(PUnitTestGroup pTestGroup)
{
	if (pTestGroup.get() == nullptr)
		throw std::runtime_error("invalid param: UnitTestGroup");

	std::string sGroupName = pTestGroup->getTestGroupName();
	auto iIterator = m_TestGroupMap.find(sGroupName);
	if (iIterator != m_TestGroupMap.end())
		throw std::runtime_error("UnitTestGroup with name " + sGroupName + " already registered");

	m_TestGroupMap.insert(std::make_pair (sGroupName, pTestGroup));
	m_TestGroupList.push_back(pTestGroup);

	pTestGroup->setOwner(this);
	pTestGroup->registerTests();

}

namespace {
	using Clock = std::chrono::steady_clock;

	double elapsedSeconds(Clock::time_point start)
	{
		return std::chrono::duration<double>(Clock::now() - start).count();
	}

	template <class Callback>
	bool tryRun(Callback callback, std::string& sError)
	{
		try {
			callback();
			return true;
		}
		catch (const std::exception& e) {
			sError = e.what();
		}
		catch (...) {
			sError = "Unknown exception";
		}
		return false;
	}
}

sUnitTestResult CUnitTestFramework::runAllTests(const std::string& sJUnitFile, const std::string& sGroupFilter,
	const std::string& sTestFilter, bool bListOnly)
{
	sUnitTestResult result;
	const auto start = Clock::now();
	uint32_t nTestCount = 0;
	std::vector<std::pair<PUnitTestGroup, std::list<std::string>>> selection;
	for (const auto& group : m_TestGroupList) {
		if (!sGroupFilter.empty() && group->getTestGroupName() != sGroupFilter)
			continue;
		auto names = group->getTestNames();
		if (!sTestFilter.empty())
			names.remove_if([&](const std::string& sName) { return sName != sTestFilter; });
		if (!names.empty()) {
			nTestCount += static_cast<uint32_t>(names.size());
			selection.emplace_back(group, std::move(names));
		}
	}
	if (bListOnly) {
		for (const auto& [group, names] : selection)
			for (const auto& name : names)
				m_pIO->logMessageString(group->getTestGroupName() + "/" + name);
		if (selection.empty())
			throw std::runtime_error("No tests matched the selection");
		return result;
	}

	pugi::xml_document report;
	auto suite = report.append_child("testsuite");
	suite.append_attribute("name") = "amc_unittest";
	suite.append_attribute("filtered") = !sGroupFilter.empty() || !sTestFilter.empty();

	auto addCase = [&](const std::string& sGroup, const std::string& sName) {
		auto test = suite.append_child("testcase");
		test.append_attribute("classname") = sGroup.c_str();
		test.append_attribute("name") = sName.c_str();
		return test;
	};

	auto setupError = [&](const std::string& sGroup, const std::string& sError) {
		result.m_nSetupErrors++;
		m_pIO->writeTestError(sGroup + " setup: " + sError);
		auto error = addCase(sGroup, "setup").append_child("error");
		error.append_attribute("message") = sError.c_str();
		error.text().set(sError.c_str());
	};

	if (nTestCount == 0)
		setupError("amc_unittest", sGroupFilter.empty() && sTestFilter.empty()
			? "No tests registered" : "No tests matched group '" + sGroupFilter + "' and test '" + sTestFilter + "'");

	for (const auto& selected : selection) {
		const auto& pTestGroup = selected.first;
		const auto sGroup = pTestGroup->getTestGroupName();
		std::string sError;
		const bool bReady = tryRun([&]() { pTestGroup->initializeTests(); }, sError);
		if (!bReady)
			setupError(sGroup, sError);

		for (const auto& sName : selected.second) {
			auto test = addCase(sGroup, sName);
			const bool bMandatory = pTestGroup->getTestCategory(sName) == eUnitTestCategory::utMandatoryPass;
			test.append_attribute("category") = bMandatory ? "mandatory" : "optional";
			if (!bReady) {
				result.m_nSkipped++;
				test.append_child("skipped").append_attribute("message") = "Group setup failed";
				continue;
			}

			result.m_nAttempted++;
			const auto testStart = Clock::now();
			const bool bPassed = tryRun([&]() { pTestGroup->runTest(sName); }, sError);
			test.append_attribute("time") = elapsedSeconds(testStart);
			if (bPassed) {
				result.m_nPassed++;
			}
			else {
				const auto sMessage = sGroup + "/" + sName + ": " + sError;
				if (bMandatory) {
					result.m_nMandatoryFailed++;
					m_pIO->writeTestError(sMessage);
				}
				else {
					result.m_nOptionalFailed++;
					m_pIO->writeTestWarning(sMessage);
				}

				auto failure = test.append_child("failure");
				failure.append_attribute("type") = bMandatory ? "MandatoryFailure" : "OptionalFailure";
				failure.append_attribute("message") = sError.c_str();
				failure.text().set(sError.c_str());
			}

			m_pIO->writeTestResult(sGroup, sName, result.m_nAttempted + result.m_nSkipped, nTestCount, bPassed);
		}
	}

	m_pIO->logMessageString("Tests attempted: " + std::to_string(result.m_nAttempted)
		+ ", passed: " + std::to_string(result.m_nPassed)
		+ ", mandatory failures: " + std::to_string(result.m_nMandatoryFailed)
		+ ", optional failures: " + std::to_string(result.m_nOptionalFailed)
		+ ", skipped: " + std::to_string(result.m_nSkipped)
		+ ", setup errors: " + std::to_string(result.m_nSetupErrors));

	if (!sJUnitFile.empty()) {
		suite.append_attribute("time") = elapsedSeconds(start);
		suite.append_attribute("tests") = nTestCount + result.m_nSetupErrors;
		suite.append_attribute("failures") = result.m_nMandatoryFailed + result.m_nOptionalFailed;
		suite.append_attribute("errors") = result.m_nSetupErrors;
		suite.append_attribute("skipped") = result.m_nSkipped;
		if (!report.save_file(sJUnitFile.c_str()))
			throw std::runtime_error("Could not write JUnit report: " + sJUnitFile);
	}
	return result;
}

void CUnitTestFramework::logTestWarning(const std::string& sMessage)
{
	m_pIO->writeTestWarning(sMessage);
}

void CUnitTestFramework::logTestInfo(const std::string& sMessage)
{
	m_pIO->writeTestInfo(sMessage);
}

