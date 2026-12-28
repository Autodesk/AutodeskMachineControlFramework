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


#include <string>
#include <iostream>
#include <charconv>
#include <memory>

#include "amc_unittest_framework.hpp"
#include "amc_unittest_io.hpp"
#include "amc_unittest_group.hpp"
#include "amc_unittests.hpp"

#define __STRINGIZE(x) #x
#define __STRINGIZE_VALUE_OF(x) __STRINGIZE(x)

using namespace AMCUnitTest;

static uint32_t positiveNumber(const std::string& option, const std::string& text, uint32_t maximum)
{
	uint32_t value = 0;
	auto end = text.data() + text.size();
	auto parsed = std::from_chars(text.data(), end, value);
	if (parsed.ec != std::errc() || parsed.ptr != end || value == 0 || value > maximum)
		throw std::runtime_error(option + " requires an integer from 1 to " + std::to_string(maximum));
	return value;
}

int main(int argc, char* argv[])
{

	try
	{

		std::string sGitHash = __STRINGIZE_VALUE_OF(__GITHASH);

		std::string sJUnitFile;
		sRunOptions options;
		for (int idx = 1; idx < argc; idx++) {
			std::string sArgument = argv[idx];
			if (sArgument == "--help") {
				std::cout << "amc_unittest [--list] [--group NAME] [--test NAME] [--junit FILE] [--githash HASH]\n             [--shuffle SEED] [--repeat COUNT]\n"
					<< "Names are exact and case sensitive. Use --group with --test to select a single case.\n";
				return 0;
			}
			if (sArgument == "--list") {
				options.listOnly = true;
				continue;
			}
			if (sArgument != "--githash" && sArgument != "--junit" && sArgument != "--group" && sArgument != "--test"
				&& sArgument != "--shuffle" && sArgument != "--repeat")
				throw std::runtime_error("unknown option: " + sArgument);
			if (++idx >= argc || !argv[idx][0] || std::string(argv[idx]).find("--") == 0)
				throw std::runtime_error("missing " + sArgument + " value");
			if (sArgument == "--githash")
				sGitHash = argv[idx];
			else if (sArgument == "--junit")
				sJUnitFile = argv[idx];
			else if (sArgument == "--group")
				options.group = argv[idx];
			else if (sArgument == "--shuffle")
				options.seed = positiveNumber(sArgument, argv[idx], UINT32_MAX);
			else if (sArgument == "--repeat")
				options.repeat = positiveNumber(sArgument, argv[idx], 1000);
			else
				options.test = argv[idx];
		}
		if (options.listOnly && !sJUnitFile.empty())
			throw std::runtime_error("--list cannot create a JUnit report");

		auto pTestIO = std::make_shared <CUnitTestStdIO>();
		pTestIO->logMessageString("----------------------------------------------------------------------------------");
		pTestIO->logMessageString("Autodesk Machine Control Unit Testing Framework");
		pTestIO->logMessageString("----------------------------------------------------------------------------------");
		pTestIO->logMessageString("Using core git hash " + sGitHash + "...");

		AMCTest::CTestReport report("amc_unittest", !options.group.empty() || !options.test.empty());
		for (uint32_t iteration = 1; iteration <= options.repeat; ++iteration) {
			// Recreate registrations and group fixtures while retaining every outcome.
			CUnitTests unitTests(pTestIO);
			unitTests.runTests(report, options, iteration);
			if (options.seed)
				options.seed = options.seed == UINT32_MAX ? 1 : options.seed + 1;
		}
		if (options.listOnly)
			return 0;
		const auto& result = report.result;
		pTestIO->logMessageString("Tests attempted: " + std::to_string(result.m_nAttempted)
			+ ", passed: " + std::to_string(result.m_nPassed)
			+ ", mandatory failures: " + std::to_string(result.m_nMandatoryFailed)
			+ ", optional failures: " + std::to_string(result.m_nOptionalFailed)
			+ ", skipped: " + std::to_string(result.m_nSkipped)
			+ ", setup errors: " + std::to_string(result.m_nSetupErrors));

		report.save(sJUnitFile);
		return result.successful() ? 0 : 1;
	}
	catch (std::exception& E)
	{
		std::cout << "Fatal error: " << E.what () << std::endl;
		return -1;
	}
	catch (...)
	{
		std::cout << "Unhandled fatal exception!" << std::endl;
		return -1;
	}
}
