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

#include "amc_test.hpp"
#include "Support/amc_test_directory.hpp"
#include "Support/amc_test_process.hpp"
#include "Support/amc_test_report.hpp"

#include <fstream>
#include <iostream>

#define AMC_STRINGIZE(x) #x
#define AMC_STRINGIZE_VALUE(x) AMC_STRINGIZE(x)

using namespace AMCTest;
namespace fs = std::filesystem;

namespace {
	struct Options {
		std::string hash = AMC_STRINGIZE_VALUE(__GITHASH);
		std::vector<fs::path> files;
		std::string group, name, junit;
		bool list = false;
		uint32_t timeoutMS = 0;
		uint32_t repeat = 1;
	};

	Options parseOptions(int argc, char** argv)
	{
		Options options;
		for (int i = 1; i < argc; ++i) {
			const std::string option = argv[i];
			if (option == "--list") {
				options.list = true;
				continue;
			}
			if (++i >= argc || !argv[i][0] || std::string(argv[i]).find("--") == 0)
				throw std::runtime_error("Missing value for " + option);
			const std::string value = argv[i];
			if (option == "--testdefinition")
				options.files.push_back(fs::absolute(value));
			else if (option == "--group")
				options.group = value;
			else if (option == "--test")
				options.name = value;
			else if (option == "--junit")
				options.junit = value;
			else if (option == "--githash")
				options.hash = value;
			else if (option == "--timeout-ms")
				options.timeoutMS = parsePositive(value, option);
			else if (option == "--repeat")
				options.repeat = parsePositive(value, option);
			else
				throw std::runtime_error("Unknown option " + option);
		}
		if (options.files.empty())
			throw std::runtime_error("Missing --testdefinition FILE");
		if (options.list && !options.junit.empty())
			throw std::runtime_error("--list cannot create a JUnit report");
		return options;
	}

	// Only the worker loads plugins. Its structured outcome is kept separate from plugin logs.
	int worker(const std::string& hash, size_t index, uint32_t timeout, bool restarting)
	{
		pugi::xml_document result;
		auto outcome = result.append_child("outcome");
		int code = 1;
		try {
			auto io = std::make_shared<CTestStdIO>();
			CTest test(io, io->readConfigurationXMLString("case.xml"), hash);
			if (restarting && !fs::is_regular_file("output.db"))
				throw std::runtime_error("Missing database before restart");
			test.executeBlocking(test.definitions().at(index), timeout, restarting);
			if (!fs::is_regular_file("output.db"))
				throw std::runtime_error("Missing simulation database");
			code = 0;
		}
		catch (const CInstanceFailure& e) {
			outcome.append_attribute("type") = "InstanceFailure";
			outcome.text().set(e.what());
		}
		catch (const CTestTimeout& e) {
			outcome.append_attribute("type") = "Timeout";
			outcome.text().set(e.what());
		}
		catch (const std::exception& e) {
			outcome.append_attribute("type") = "ExecutionError";
			outcome.text().set(e.what());
		}
		outcome.append_attribute("exit") = code;
		if (!result.save_file(restarting ? "restart-outcome.xml" : "outcome.xml"))
			throw std::runtime_error("Could not save worker outcome");
		return code;
	}

	void runCase(CTestReport& report, const Options& options, const std::string& group, const std::string& name,
		const std::string& xml, size_t index, uint32_t timeout, bool restart)
	{
		auto test = report.addCase(group, name);
		test.append_attribute("category") = "mandatory";
		const auto start = Clock::now();
		std::cout << "Running " << group << "/" << name << std::endl;
		std::string diagnostics;
		try {
			CTestDirectory sandbox;
			std::ofstream input(sandbox.path() / "case.xml", std::ios::binary);
			input << xml;
			input.close();
			if (!input)
				throw std::runtime_error("Could not stage test configuration");

			pugi::xml_document result;
			auto launch = [&](bool restarting) {
				auto child = runProcess(executablePath(), {restarting ? "--restart-worker" : "--worker",
					options.hash, std::to_string(index), std::to_string(timeout)},
					sandbox.path(), std::chrono::milliseconds(timeout) + std::chrono::seconds(30));
				diagnostics += child.output;
				std::cout << child.output << std::flush;
				if (child.timedOut)
					throw std::runtime_error("Worker exceeded deadline including setup and shutdown allowance");
				auto path = sandbox.path() / (restarting ? "restart-outcome.xml" : "outcome.xml");
				if (!result.load_file(path.c_str()) || result.child("outcome").attribute("exit").as_int(-1) != child.exitCode)
					throw std::runtime_error("Worker did not return a valid result, exit " + std::to_string(child.exitCode));
				return child.exitCode;
			};
			auto exitCode = launch(false);
			if (restart && exitCode == 0) {
				std::cout << "Restarting with the same database" << std::endl;
				exitCode = launch(true);
			}

			auto outcome = result.child("outcome");
			const std::string message = outcome.child_value();
			const auto type = outcome.attribute("type").value();
			if (exitCode != 0)
				std::cerr << group << "/" << name << ": " << message << std::endl;
			if (std::string(type) == "ExecutionError") {
				test.append_attribute("time") = elapsedSeconds(start);
				report.error(test, message, type);
			}
			else
				report.record(test, elapsedSeconds(start), exitCode == 0, message, true, type);
		}
		catch (const std::exception& e) {
			std::cerr << group << "/" << name << ": " << e.what() << std::endl;
			test.append_attribute("time") = elapsedSeconds(start);
			report.error(test, e.what(), "WorkerError");
		}
		if (!diagnostics.empty() && (test.child("error") || test.child("failure")))
			test.append_child("system-out").text().set(diagnostics.c_str());
	}

	int run(const Options& options)
	{
		CTestReport report("amc_test", !options.group.empty() || !options.name.empty());
		size_t matched = 0;
		auto io = std::make_shared<CTestStdIO>();
		for (const auto& file : options.files) {
			const auto group = file.stem().string();
			if (!options.group.empty() && options.group != group)
				continue;
			try {
				const auto xml = io->readConfigurationXMLString(file.string());
				CTest suite(io, xml, options.hash);
				for (size_t i = 0; i < suite.definitions().size(); ++i) {
					const auto& definition = suite.definitions()[i];
					if (!options.name.empty() && options.name != definition->name)
						continue;
					++matched;
					if (options.list) {
						std::cout << group << "/" << definition->name << std::endl;
						continue;
					}
					const auto timeout = options.timeoutMS ? options.timeoutMS : definition->timeoutMS;
					for (uint32_t attempt = 1; attempt <= options.repeat; ++attempt) {
						auto name = definition->name;
						if (options.repeat > 1)
							name += " #" + std::to_string(attempt);
						runCase(report, options, group, name, xml, i, timeout, definition->restart);
					}
				}
			}
			catch (const std::exception& e) {
				std::cerr << file << ": " << e.what() << std::endl;
				report.error(report.addCase(group, "setup"), e.what());
			}
		}

		const auto& result = report.result;
		if (!matched && !result.m_nSetupErrors) {
			std::cerr << "No tests matched the selection" << std::endl;
			report.error(report.addCase("amc_test", "selection"), "No tests matched the selection");
		}
		if (options.list)
			return result.m_nSetupErrors ? 1 : 0;
		report.save(options.junit);
		std::cout << "System tests passed: " << result.m_nPassed << ", failed: " << result.m_nMandatoryFailed
			<< ", errors: " << result.m_nSetupErrors << std::endl;
		return result.successful() ? 0 : 1;
	}
}

int main(int argc, char** argv)
{
	try {
		if (argc == 5 && (std::string(argv[1]) == "--worker" || std::string(argv[1]) == "--restart-worker"))
			return worker(argv[2], std::stoul(argv[3]), parsePositive(argv[4], "worker timeout"),
				std::string(argv[1]) == "--restart-worker");
		if (argc == 2 && std::string(argv[1]) == "--help") {
			std::cout << "amc_test --testdefinition FILE ... [--list] [--group FILE_STEM] [--test NAME] "
				"[--repeat COUNT] [--timeout-ms MS] [--junit FILE] [--githash HASH]\n";
			return 0;
		}
		return run(parseOptions(argc, argv));
	}
	catch (const std::exception& e) {
		std::cerr << "Fatal error: " << e.what() << std::endl;
	}
	catch (...) {
		std::cerr << "Unhandled fatal exception" << std::endl;
	}
	return 2;
}
