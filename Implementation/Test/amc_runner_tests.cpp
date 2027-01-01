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

#include "Support/amc_test_directory.hpp"
#include "Support/amc_test_process.hpp"
#include "Support/amc_test_report.hpp"
#include "amc_test_support.hpp"

#include <fstream>
#include <iostream>
#include <thread>

using namespace AMCTest;
using namespace std::chrono_literals;

namespace {
	using Arguments = std::vector<std::string>;

	void contains(const std::string& text, const std::string& expected)
	{
		require(text.find(expected) != std::string::npos, "Missing '" + expected + "' in " + text);
	}

	// The existing unit console returns -1 on command line and report errors.
#ifdef _WIN32
	constexpr int consoleError = -1;
#else
	constexpr int consoleError = 255;
#endif

	struct Run {
		CTestDirectory directory;
		pugi::xml_document document;
		pugi::xml_node suite;
		std::string output;

		void execute(const std::string& executable, Arguments args, int expected, bool report = true)
		{
			if (report)
				args.insert(args.end(), {"--junit", "test results.xml"});
			auto path = executablePath();
			path.replace_filename(executable + path.extension().string());
			auto result = runProcess(path, args, directory.path(), 45s);
			output = result.output;
			require(!result.timedOut, "Runner hung: " + output);
			require(result.exitCode == expected, "Unexpected exit " + std::to_string(result.exitCode) + ": " + output);
			if (!report)
				return;
			require(document.load_file((directory.path() / "test results.xml").c_str()), "Missing JUnit output: " + output);
			suite = document.child("testsuite");
			int tests = 0, failures = 0, errors = 0, skipped = 0;
			for (auto test : suite.children("testcase")) {
				++tests;
				if (test.child("failure")) ++failures;
				if (test.child("error")) ++errors;
				if (test.child("skipped")) ++skipped;
			}
			require(tests > 0 && suite.attribute("tests").as_int(-1) == tests &&
				suite.attribute("failures").as_int(-1) == failures && suite.attribute("errors").as_int(-1) == errors &&
				suite.attribute("skipped").as_int(-1) == skipped, "Inconsistent JUnit totals: " + output);
		}

		void unit(const char* scenario, int expected, Arguments args = {}, bool report = true)
		{
			std::ofstream(directory.path() / "scenario.txt") << scenario;
			execute("amc_unittest_runner_fixture", args, expected, report);
		}

		void stopped(const std::string& instance)
		{
			auto message = "Stopped instance " + instance;
			contains(output, message);
			require(output.find(message) == output.rfind(message), "Duplicate cleanup for " + instance);
		}
	};

	template<class Function>
	void check(CTestReport& report, const char* name, Function body)
	{
		std::cout << "Checking " << name << std::endl;
		auto test = report.addCase("Runner", name);
		auto start = Clock::now();
		try {
			body();
			report.record(test, elapsedSeconds(start), true, "");
		}
		catch (const std::exception& e) {
			std::cerr << name << ": " << e.what() << std::endl;
			report.record(test, elapsedSeconds(start), false, e.what());
		}
	}

	void unitChecks(CTestReport& report)
	{
		check(report, "ShuffleReplay", [] {
			auto order = [](const char* seed) {
				Run run;
				run.unit("shuffle", 0, {"--shuffle", seed});
				Arguments names;
				for (auto test : run.suite.children("testcase")) {
					require(test.attribute("seed").value() == std::string(seed), "Missing replay seed");
					names.emplace_back(test.attribute("name").value());
				}
				require(names.size() == 12, "Shuffling lost cases");
				return names;
			};
			auto first = order("41");
			require(first == order("41") && first != order("42"), "Shuffle did not respect seed");
		});
		check(report, "RepeatFailure", [] {
			Run run;
			run.unit("firstFailure", 1, {"--test", "Intermittent", "--repeat", "2", "--shuffle", "41"});
			auto first = run.suite.find_child_by_attribute("testcase", "name", "Intermittent #1");
			auto next = run.suite.find_child_by_attribute("testcase", "name", "Intermittent #2");
			require(first.child("failure") && next && !next.child("failure") &&
				next.attribute("seed").as_uint() == 42 && run.suite.attribute("tests").as_uint() == 2,
				"Retry lost original failure or used wrong seed");
		});
		check(report, "InvalidDiagnostics", [] {
			for (const Arguments& args : std::vector<Arguments>{{"--repeat", "0"}, {"--repeat", "1001"},
				{"--repeat", "3x"}, {"--shuffle", "4294967296"}, {"--shuffle", "-1"}, {"--shuffle", "0"}})
				Run().unit("mandatory", consoleError, args, false);
		});
		check(report, "SelectCase", [] {
			Run run;
			run.unit("mandatory", 0, {"--group", "RunnerFixtureWithLongGroupName", "--test", "LaterTest"});
			contains(run.output, "attempted: 1");
			auto test = run.suite.child("testcase");
			require(run.suite.attribute("tests").as_int() == 1 && run.suite.attribute("filtered").as_bool() &&
				std::string(test.attribute("name").value()) == "LaterTest" &&
				std::string(test.attribute("category").value()) == "mandatory", "Wrong filtered case");
			auto time = test.attribute("time").as_double(-1);
			require(time >= 0 && run.suite.attribute("time").as_double(-1) >= time, "Invalid timing");
		});
		check(report, "NoMatch", [] {
			for (auto flag : {"--group", "--test"}) {
				Run run;
				run.unit("mandatory", 1, {flag, "Unknown"});
				contains(run.output, "No tests matched");
				require(run.suite.attribute("errors").as_int() == 1, "Missing selection error");
			}
		});
		check(report, "ListWithoutSetup", [] {
			Run run;
			run.unit("setup", 0, {"--list", "--test", "LaterTest"}, false);
			contains(run.output, "RunnerFixtureWithLongGroupName/LaterTest");
			require(run.output.find("DeliberatelyFailing") == std::string::npos, "List ignored filter");
		});
		check(report, "BadArguments", [] {
			for (const Arguments& args : std::vector<Arguments>{{"--group"}, {"--test", "--list"},
				{"--list", "--junit", "unused.xml"}, {"--typo"}})
				Run().unit("mandatory", consoleError, args, false);
		});
		check(report, "MandatoryFailure", [] {
			Run run;
			run.unit("mandatory", 1);
			const std::string group = "RunnerFixtureWithLongGroupName";
			const std::string name = "DeliberatelyFailingTestWithLongCaseName";
			const std::string message = "Expected <failure> & a complete diagnostic that exceeds the old console width";
			contains(run.output, group + "/" + name + ": " + message);
			contains(run.output, "mandatory failures: 1");
			contains(run.output, "passed: 1");
			auto test = run.suite.find_child_by_attribute("testcase", "name", name.c_str());
			auto failure = test.child("failure");
			require(run.suite.attribute("failures").as_int() == 1 && group == test.attribute("classname").value() &&
				std::string(failure.attribute("type").value()) == "MandatoryFailure" &&
				message == failure.attribute("message").value() && message == failure.child_value() &&
				run.suite.find_child_by_attribute("testcase", "name", "LaterTest"), "Incomplete failure report");
		});
		check(report, "OptionalFailure", [] {
			Run run;
			run.unit("optional", 0);
			contains(run.output, "mandatory failures: 0, optional failures: 1");
			require(std::string(run.suite.child("testcase").child("failure").attribute("type").value()) ==
				"OptionalFailure", "Missing optional failure");
		});
		check(report, "SetupError", [] {
			Run run;
			run.unit("setup", 1);
			contains(run.output, "attempted: 0");
			require(std::string(run.suite.child("testcase").child_value("error")) == "Fixture setup failed" &&
				run.suite.attribute("skipped").as_int() == 2, "Incorrect setup or skipped results");
		});
		check(report, "EmptySuite", [] {
			Run run;
			run.unit("empty", 1);
			contains(run.output, "No tests registered");
			require(run.suite.attribute("errors").as_int() == 1, "Missing empty suite error");
		});
		check(report, "MandatoryWithoutReport", [] { Run().unit("mandatory", 1, {}, false); });
		check(report, "UnwritableReport", [] {
			Run run;
			run.unit("optional", consoleError, {"--junit", "."}, false);
			contains(run.output, "Could not write JUnit report");
		});
		check(report, "Watchdog", [] {
			CTestDirectory directory;
			auto child = runProcess(executablePath(), {"--hang"}, directory.path(), 200ms);
			require(child.timedOut, "Watchdog failed to stop a blocked child");
		});
	}

	struct Simulation : Run {
		pugi::xml_document definition;
		pugi::xml_node root, test, initialTarget, controls;

		explicit Simulation(const char* file)
		{
			require(definition.load_file(file), "Could not read simulation definition");
			root = definition.child("testdefinition");
			test = root.child("test");
			initialTarget = root.child("statemachine").child("state").child("outstate");
			controls = root.find_child_by_attribute("statemachine", "name", "pong").child("parametergroup");
			require(test && initialTarget && controls, "Expected signal load definition");
		}

		void parameter(const char* name, const char* value)
		{
			require(controls.find_child_by_attribute("parameter", "name", name).attribute("default").set_value(value),
				"Missing parameter " + std::string(name));
		}

		void removePing()
		{
			test.remove_child(test.find_child_by_attribute("instance", "name", "ping"));
			test.remove_child(test.find_child_by_attribute("expect", "instance", "ping"));
		}

		void run(int expected, Arguments args = {}, bool report = true)
		{
			require(definition.save_file((directory.path() / "signal case.xml").c_str()), "Cannot stage signal case");
			args.insert(args.end(), {"--testdefinition", "signal case.xml"});
			execute("amc_test", args, expected, report);
			require(!std::filesystem::exists(directory.path() / "output.db"), "Database escaped worker directory");
		}

		void reject(const std::string& type, const std::string& diagnostic, const char* timeout = "5000")
		{
			run(1, {"--timeout-ms", timeout});
			auto reason = suite.child("testcase").child(type == "Timeout" || type == "InstanceFailure" ? "failure" : "error");
			require(type == reason.attribute("type").value(), "Expected " + type + ": " + output);
			contains(reason.child_value(), diagnostic);
		}

		void noStart()
		{
			require(output.find("starting instance thread") == std::string::npos, "Started invalid definition");
		}
	};

	void systemChecks(CTestReport& report, const char* file)
	{
		check(report, "DuplicateOverride", [=] {
			Simulation s(file);
			auto item = s.test.append_child("override");
			item.append_attribute("path") = "pong.test.fault";
			item.append_attribute("value") = "fail";
			s.test.append_copy(item);
			s.reject("SetupError", "duplicate parameter override");
			s.noStart();
		});
		check(report, "DuplicateRestart", [=] {
			Simulation s(file);
			s.test.append_child("restart");
			s.test.append_child("restart");
			s.reject("SetupError", "Only one restart");
			s.noStart();
		});
		check(report, "FailedRestart", [=] {
			Simulation s(file);
			s.removePing();
			s.parameter("fault", "fail");
			s.test.child("expect").attribute("state") = "fatalerror";
			auto item = s.test.append_child("restart").append_child("override");
			item.append_attribute("path") = "pong.invalid.fault";
			item.append_attribute("value") = "fail";
			s.reject("ExecutionError", "GROUP");
			contains(s.output, "Restarting with the same database");
			s.stopped("pong");
		});
		check(report, "EmptyDefinition", [=] {
			Simulation s(file);
			s.root.remove_child(s.test);
			s.reject("SetupError", "contains no tests");
			s.noStart();
		});
		check(report, "MissingPlugin", [=] {
			Simulation s(file);
			s.root.child("libraries").child("library").attribute("dll") = "%githash%_test_missing";
			s.reject("ExecutionError", "Missing test library:");
			s.noStart();
		});
		check(report, "InvalidReference", [=] {
			Simulation s(file);
			s.initialTarget.attribute("target") = "unknown";
			s.reject("ExecutionError", "INVALIDOUTSTATETARGET");
			s.noStart();
		});
		check(report, "PartialStartup", [=] {
			Simulation s(file);
			s.test.find_child_by_attribute("instance", "name", "pong").attribute("name") = "unknown";
			s.test.remove_child(s.test.find_child_by_attribute("expect", "instance", "pong"));
			s.reject("ExecutionError", "MACHINEINSTANCENOTFOUND");
			s.stopped("ping");
		});
		check(report, "FailedInstance", [=] {
			Simulation s(file);
			s.initialTarget.attribute("target") = "success";
			s.reject("InstanceFailure", "failed instance ping");
			s.stopped("ping");
			s.stopped("pong");
		});
		check(report, "Stall", [=] {
			Simulation s(file);
			s.removePing();
			s.reject("Timeout", "timed out after 250 ms", "250");
			s.stopped("pong");
		});
		for (auto fault : {"drop", "duplicate"}) {
			check(report, fault, [=] {
				Simulation s(file);
				s.parameter("fault", fault);
				s.reject("InstanceFailure", "failed instance ping");
				const auto received = std::string(fault) == "drop" ? "2" : "0";
				contains(s.suite.child("testcase").child_value("system-out"),
					std::string("signal_pong expected counter 1, received ") + received);
				s.stopped("ping");
				s.stopped("pong");
			});
		}
		check(report, "UnknownFault", [=] {
			Simulation s(file);
			s.removePing();
			s.parameter("fault", "invalid");
			s.test.append_child("restart");
			s.reject("InstanceFailure", "failed instance pong");
			require(s.output.find("Restarting with the same database") == std::string::npos, "Restart masked a failed worker");
			contains(s.suite.child("testcase").child_value("system-out"), "Unknown fault: invalid");
		});
		check(report, "InvalidExpectation", [=] {
			Simulation s(file);
			s.test.child("expect").attribute("state") = "run";
			s.reject("SetupError", "Expected a declared terminal state");
			s.noStart();
		});
		check(report, "ExpectedFailure", [=] {
			Simulation s(file);
			s.removePing();
			s.parameter("fault", "fail");
			s.parameter("delayms", "20");
			s.test.child("expect").attribute("state") = "fatalerror";
			s.root.append_copy(s.test).attribute("name") = "Other";
			s.run(0, {"--test", "SignalDelivery", "--group", "signal case", "--repeat", "2", "--timeout-ms", "5000"});
			require(s.suite.attribute("filtered").as_bool() && s.suite.attribute("tests").as_int() == 2 &&
				s.suite.find_child_by_attribute("testcase", "name", "SignalDelivery #1") &&
				s.suite.find_child_by_attribute("testcase", "name", "SignalDelivery #2"), "Incorrect repeat or selection");
		});
		check(report, "ListWithoutPlugin", [=] {
			Simulation s(file);
			s.root.child("libraries").child("library").attribute("dll") = "missing";
			s.run(0, {"--list"}, false);
			contains(s.output, "signal case/SignalDelivery");
			s.noStart();
		});
		check(report, "UnknownTest", [=] {
			Simulation s(file);
			s.run(1, {"--test", "Unknown"});
			contains(s.suite.child("testcase").child_value("error"), "No tests matched");
		});
		check(report, "InvalidTimeout", [=] {
			Simulation s(file);
			s.test.attribute("timeout") = "0";
			s.reject("SetupError", "Out of range test timeout");
			s.noStart();
		});
	}
}

int main(int argc, char** argv)
{
	try {
		if (argc == 2 && std::string(argv[1]) == "--hang") {
			std::this_thread::sleep_for(5s);
			return 0;
		}
		std::string junit;
		if (argc >= 4 && std::string(argv[argc - 2]) == "--junit") {
			junit = argv[argc - 1];
			argc -= 2;
			require(!junit.empty(), "Missing JUnit path");
		}
		CTestReport report("amc_runner_tests", false);
		if (argc == 2 && std::string(argv[1]) == "--unit")
			unitChecks(report);
		else if (argc == 3 && std::string(argv[1]) == "--system")
			systemChecks(report, argv[2]);
		else
			throw std::runtime_error("Usage: amc_runner_tests (--unit | --system SIGNAL_XML) [--junit FILE]");
		report.save(junit);
		std::cout << "Checks passed: " << report.result.m_nPassed << ", failed: " << report.result.m_nMandatoryFailed << std::endl;
		return report.result.successful() ? 0 : 1;
	}
	catch (const std::exception& e) {
		std::cerr << e.what() << std::endl;
		return 2;
	}
}
