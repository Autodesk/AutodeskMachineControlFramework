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
#include <algorithm>
#include <random>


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

void CUnitTestFramework::runTests(AMCTest::CTestReport& report, const sRunOptions& options, uint32_t iteration)
{
	const auto& sGroupFilter = options.group;
	const auto& sTestFilter = options.test;
	const auto suffix = options.repeat > 1 ? " #" + std::to_string(iteration) : "";
	auto addCase = [&](const std::string& group, const std::string& name) {
		auto test = report.addCase(group, name + suffix);
		if (options.repeat > 1)
			test.append_attribute("iteration") = iteration;
		if (options.seed)
			test.append_attribute("seed") = options.seed;
		return test;
	};
	auto& result = report.result;
	uint32_t nTestCount = 0;
	std::vector<std::pair<PUnitTestGroup, std::vector<std::string>>> selection;
	for (const auto& group : m_TestGroupList) {
		if (!sGroupFilter.empty() && group->getTestGroupName() != sGroupFilter)
			continue;
		auto names = group->getTestNames();
		if (!sTestFilter.empty())
			names.remove_if([&](const std::string& sName) { return sName != sTestFilter; });
		if (!names.empty()) {
			nTestCount += static_cast<uint32_t>(names.size());
			selection.emplace_back(group, std::vector<std::string>(names.begin(), names.end()));
		}
	}
	if (options.seed) {
		m_pIO->logMessageString("Shuffle seed: " + std::to_string(options.seed));
		std::mt19937 engine(options.seed);
		std::shuffle(selection.begin(), selection.end(), engine);
		for (auto& group : selection)
			std::shuffle(group.second.begin(), group.second.end(), engine);
	}
	if (options.listOnly) {
		for (const auto& [group, names] : selection)
			for (const auto& name : names)
				m_pIO->logMessageString(group->getTestGroupName() + "/" + name + suffix);
		if (selection.empty())
			throw std::runtime_error("No tests matched the selection");
		return;
	}

	auto setupError = [&](const std::string& sGroup, const std::string& sError) {
		m_pIO->writeTestError(sGroup + " setup: " + sError);
		report.error(addCase(sGroup, "setup"), sError);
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

			if (options.seed || options.repeat > 1)
				m_pIO->logMessageString("Running " + sGroup + "/" + sName + suffix);
			const auto testStart = AMCTest::Clock::now();
			const bool bPassed = tryRun([&]() { pTestGroup->runTest(sName); }, sError);
			report.record(test, AMCTest::elapsedSeconds(testStart), bPassed, sError, bMandatory);
			if (!bPassed) {
				const auto message = sGroup + "/" + sName + suffix + ": " + sError;
				if (bMandatory)
					m_pIO->writeTestError(message);
				else
					m_pIO->writeTestWarning(message);
			}

			m_pIO->writeTestResult(sGroup, sName + suffix, result.m_nAttempted + result.m_nSkipped, nTestCount * options.repeat, bPassed);
		}
	}
}

void CUnitTestFramework::logTestWarning(const std::string& sMessage)
{
	m_pIO->writeTestWarning(sMessage);
}

void CUnitTestFramework::logTestInfo(const std::string& sMessage)
{
	m_pIO->writeTestInfo(sMessage);
}

