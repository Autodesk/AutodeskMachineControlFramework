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

#include "amc_unittests_environmentfixture.hpp"

#include "amc_processcontroller.hpp"
#include "libmcenv_workingdirectory.hpp"
#include <fstream>
#include <thread>

namespace AMCUnitTest {
	namespace {
		using Status = LibMCEnv::eWorkingFileProcessStatus;
		using CoreStatus = AMC::eProcessControllerStatus;
		using Process = LibMCEnv::Impl::IWorkingFileProcess;
		using Level = AMC::eLogLevel;

		struct CProcessLogger : CRecordingLogger {
			using CRecordingLogger::CRecordingLogger;
			std::vector<std::string> messages, fatal;
			std::vector<std::string> subsystems;

			void logMessageEx(const std::string& message, const std::string& subsystem, Level level, const std::string& time) override
			{
				subsystems.push_back(subsystem);
				if (level == Level::Message)
					messages.push_back(message);
				if (level == Level::FatalError)
					fatal.push_back(message);
				CRecordingLogger::logMessageEx(message, subsystem, level, time);
			}
		};

		template<class Predicate>
		void awaitProcess(Predicate done, const std::string& description)
		{
			auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
			while (!done()) {
				if (std::chrono::steady_clock::now() >= deadline)
					throw std::runtime_error("Process test deadline exceeded waiting for " + description);
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
			}
		}

		void waitForExit(Process& process)
		{
			awaitProcess([&]() { return process.GetStatus() != Status::ProcessStarted; }, "SDK exit");
		}

		void waitForExit(AMC::CProcessController& process)
		{
			awaitProcess([&]() { return process.getStatus() != CoreStatus::ProcessStarted; }, "controller exit");
		}

		void run(Process& process, const std::string& args, uint32_t timeout = 0)
		{
			process.StartProcess(args, timeout);
			waitForExit(process);
			if (process.GetStatus() != Status::ProcessFinished)
				throw std::runtime_error("Unexpected child status for " + args);
		}

		Bytes readResult(LibMCEnv::Impl::IWorkingFile& file)
		{
			Bytes bytes(file.GetSize());
			if (!bytes.empty())
				file.ReadContent(bytes.size(), nullptr, bytes.data());
			return bytes;
		}

		struct CProcessFixture {
			AMCTest::CTestDirectory temp{"."};
			AMCCommon::PChrono clock = std::make_shared<AMCCommon::CChrono>();
			std::shared_ptr<CProcessLogger> logger = std::make_shared<CProcessLogger>(clock);
			AMC::PProcessDirectoryStructure structure = std::make_shared<AMC::CProcessDirectoryStructure>(
				std::filesystem::absolute(temp.path()).string(), clock, logger);
			AMC::PProcessDirectory root = structure->getRootDirectory();
			LibMCEnv::Impl::CWorkingDirectory dir{structure, root, nullptr, nullptr, clock, logger};
			std::unique_ptr<LibMCEnv::Impl::IWorkingFile> exe = own(dir.AddManagedFile("process helper.exe"));
			std::filesystem::path path = root->getWorkingDirectory();

			CProcessFixture()
			{
				std::filesystem::copy_file(AMC_PROCESS_FIXTURE, exe->GetAbsoluteFileName());
			}

			void ready()
			{
				own(dir.AddManagedFile("ready"));
				awaitProcess([&]() { return std::filesystem::exists(path / "ready"); }, "ready marker");
			}

			void release()
			{
				own(dir.StoreCustomString("release", "go"));
			}

			std::string report(const std::string& args = "report")
			{
				run(*own(exe->ExecuteFile()), args);
				auto file = own(dir.AddManagedFile("result.bin"));
				auto data = readResult(*file);
				return std::string(data.begin(), data.end());
			}
		};

		Bytes streamData(LibMCEnv::Impl::IStreamReader& reader)
		{
			Bytes bytes(reader.GetSize());
			reader.ReadAllData(bytes.size(), nullptr, bytes.data());
			return bytes;
		}

		Bytes measurements(CEnvironmentFixture& environment, bool csv)
		{
			auto table = own(environment.state.CreateDataTable());
			table->AddColumn("y", "Reading", LibMCEnv::eDataTableColumnType::Int32Column);
			const int32_t values[] = {3, 8, -1};
			table->SetInt32ColumnValues("y", 3, values);
			auto writer = own(environment.state.CreateTemporaryStream("measurements.bin", "application/octet-stream"));
			if (csv)
				table->WriteCSVToStream(writer.get(), nullptr);
			else {
				auto options = own(table->CreateWriteOptions());
				table->WriteDataToStream(writer.get(), options.get());
			}
			return streamData(*own(writer->GetStreamReader()));
		}

		Bytes processData(CProcessFixture& f, const Bytes& data, const std::string& command)
		{
			own(f.dir.StoreCustomData("input.bin", data.size(), data.data()));
			auto result = own(f.dir.AddManagedFile("result.bin"));
			run(*own(f.exe->ExecuteFile()), command);
			if (!result->FileExists())
				throw std::runtime_error("Missing external processor output");
			return readResult(*result);
		}

		std::string saveResult(CEnvironmentFixture& environment, const Bytes& data)
		{
			auto writer = own(environment.state.CreateTemporaryStream("result.bin", "application/octet-stream"));
			writer->WriteData(data.size(), data.data());
			writer->Finish();
			return writer->GetUUID();
		}
	}

	class CProcessConfigurationTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ProcessConfiguration"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("EmptyEnvironment", "New processes have no configured variables", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				assertTrue(process->GetEnvironmentVariableCount() == 0 && !process->EnvironmentVariableExists("missing"));
			});
			registerTest("VariableValue", "Read the configured name and value by index", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "one");
				std::string key, value;
				process->GetEnvironmentVariableByIndex(0, key, value);
				assertTrue(key == "AMC_PROCESS_TEST" && value == "one");
			});
			registerTest("InsertionOrder", "Preserve insertion order independently of lexical ordering", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "one");
				process->AddEnvironmentVariable("AAA", "second");
				std::string key, value;
				process->GetEnvironmentVariableByIndex(1, key, value);
				assertTrue(key == "AAA" && value == "second");
			});
			registerTest("DuplicateName", "Reject duplicate variables without changing the existing value", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "one");
				expectError(LIBMC_ERROR_ENVIRONMENTVARIABLEALREADYEXISTS, [&]() { process->AddEnvironmentVariable("AMC_PROCESS_TEST", "other"); });
				std::string key, value;
				process->GetEnvironmentVariableByIndex(0, key, value);
				assertTrue(value == "one" && process->GetEnvironmentVariableCount() == 1);
			});
			registerTest("InvalidNames", "Reject empty and malformed variable names atomically", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				for (auto name : {"", "a=b", "a b", "a/b"})
					expectError(LIBMC_ERROR_INVALIDENVIRONMENTVARIABLENAME, [&]() { process->AddEnvironmentVariable(name, "x"); });
				assertTrue(process->GetEnvironmentVariableCount() == 0);
			});
			registerTest("IndexBounds", "Reject one past the end without changing output parameters", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "one");
				std::string key = "a", value = "b";
				expectError(LIBMC_ERROR_INVALIDENVIRONMENTVARIABLEINDEX, [&]() { process->GetEnvironmentVariableByIndex(1, key, value); });
				assertTrue(key == "a" && value == "b");
			});
			registerTest("RemoveExisting", "Compact indices when removing the first entry", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "one");
				process->AddEnvironmentVariable("NEXT", "2");
				process->RemoveEnvironmentVariable("AMC_PROCESS_TEST");
				std::string key, value;
				process->GetEnvironmentVariableByIndex(0, key, value);
				assertTrue(key == "NEXT" && !process->EnvironmentVariableExists("AMC_PROCESS_TEST"));
			});
			registerTest("RemoveMissing", "Keep remaining variables on removal of an unknown key", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "one");
				process->RemoveEnvironmentVariable("UNKNOWN");
				assertTrue(process->GetEnvironmentVariableCount() == 1 && process->EnvironmentVariableExists("AMC_PROCESS_TEST"));
			});
			registerTest("ClearAndReuse", "Reuse keys after clearing all values", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "one");
				process->ClearEnvironmentVariables();
				assertTrue(process->GetEnvironmentVariableCount() == 0);
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "again");
				assertTrue(process->EnvironmentVariableExists("AMC_PROCESS_TEST"));
			});
			registerTest("VariableLimit", "Reject overflow and allow reuse of a free slot", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				for (int i = 0; i < 1024; ++i)
					process->AddEnvironmentVariable("V" + std::to_string(i), "value");
				expectError(LIBMC_ERROR_REACHEDENVIRONMENTVARIABLELIMIT, [&]() { process->AddEnvironmentVariable("more", "x"); });
				process->RemoveEnvironmentVariable("V0");
				process->AddEnvironmentVariable("more", "x");
				assertTrue(process->GetEnvironmentVariableCount() == 1024);
			});
			registerTest("NullDirectory", "Reject null SDK directories", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { process->SetWorkingDirectory(nullptr); });
			});
			registerTest("NullLogger", "Require a logger at construction", mandatory, [this]() {
				CProcessFixture f;
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { AMC::CProcessController("", f.root, f.clock, nullptr); });
			});
			registerTest("NullClock", "Require a clock at construction", mandatory, [this]() {
				CProcessFixture f;
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { AMC::CProcessController("", f.root, nullptr, f.logger); });
			});
			registerTest("EmptyValue", "Allow a configured empty value", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->AddEnvironmentVariable("EMPTY", "");
				std::string key, value = "before";
				process->GetEnvironmentVariableByIndex(0, key, value);
				assertTrue(key == "EMPTY" && value.empty());
			});
			registerTest("NoLateAddition", "Reject a new variable while the child runs", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				expectError(LIBMC_ERROR_ENVIRONMENTVARIABLECHANGEAFTERSTART, [&]() { process->AddEnvironmentVariable("NEW", "value"); });
				assertTrue(!process->EnvironmentVariableExists("NEW"));
			});
			registerTest("NoLateRemoval", "Keep the variable list intact after launch", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "one");
				run(*process, "success");
				expectError(LIBMC_ERROR_ENVIRONMENTVARIABLECHANGEAFTERSTART, [&]() { process->RemoveEnvironmentVariable("AMC_PROCESS_TEST"); });
				assertTrue(process->EnvironmentVariableExists("AMC_PROCESS_TEST"));
			});
			registerTest("NoLateClear", "Keep the configuration after a rejected clear", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "one");
				run(*process, "success");
				expectError(LIBMC_ERROR_ENVIRONMENTVARIABLECHANGEAFTERSTART, [&]() { process->ClearEnvironmentVariables(); });
				assertTrue(process->GetEnvironmentVariableCount() == 1);
			});
			registerTest("NoLateDirectory", "Reject a working directory change after launch", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				expectError(LIBMC_ERROR_PROCESSHASALREADYBEENSTARTED, [&]() { process->SetWorkingDirectory(&f.dir); });
				assertTrue(process->GetStatus() == Status::ProcessStarted);
			});
		}
	};

	class CProcessLifecycleTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ProcessLifecycle"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("Exit127", "Distinguish a real exit code of 127 from a failed launch", mandatory, [this]() {
				CProcessFixture f;
				AMC::CProcessController core(f.exe->GetAbsoluteFileName(), f.root, f.clock, f.logger);
				core.startProcess("exit127", 0);
				waitForExit(core);
				assertTrue(core.getStatus() == CoreStatus::ProcessFinished && core.getExitCode() == 127);
			});
			registerTest("InitialStatus", "Create a process without starting the executable", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				assertTrue(process->GetStatus() == Status::ProcessNotStarted && !std::filesystem::exists(f.path / "result.bin"));
			});
			registerTest("ZeroRuntime", "Exclude setup time from both runtime APIs", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				std::this_thread::sleep_for(std::chrono::milliseconds(5));
				assertTrue(process->GetRunTimeInMilliseconds() == 0 && own(process->GetRunTime())->ToMicroseconds() == 0);
			});
			registerTest("RunningStatus", "Observe started status after child readiness", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				assertTrue(process->GetStatus() == Status::ProcessStarted);
				f.release();
				waitForExit(*process);
				assertTrue(process->GetStatus() == Status::ProcessFinished);
			});
			registerTest("RuntimeAdvances", "Measure a live child with the SDK clock", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				auto first = own(process->GetRunTime())->ToMicroseconds();
				awaitProcess([&]() { return process->GetRunTimeInMilliseconds() > first / 1000; }, "runtime tick");
				assertTrue(own(process->GetRunTime())->ToMicroseconds() > first);
			});
			registerTest("FrozenRuntime", "Freeze both runtime representations at completion", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "success");
				auto elapsed = own(process->GetRunTime())->ToMicroseconds();
				std::this_thread::sleep_for(std::chrono::milliseconds(4));
				assertTrue(elapsed > 0 && elapsed == own(process->GetRunTime())->ToMicroseconds());
				assertTrue(elapsed / 1000 == process->GetRunTimeInMilliseconds());
			});
			registerTest("EmptyArguments", "Start a helper whose executable path contains spaces", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "");
				assertTrue(process->GetStatus() == Status::ProcessFinished);
			});
			registerTest("SuccessCode", "Publish exit zero with the completed status", mandatory, [this]() {
				CProcessFixture f;
				AMC::CProcessController core(f.exe->GetAbsoluteFileName(), f.root, f.clock, f.logger);
				core.startProcess("success", 0);
				waitForExit(core);
				assertTrue(core.getStatus() == CoreStatus::ProcessFinished && core.getExitCode() == 0);
			});
			registerTest("FailureCode", "Preserve a normal nonzero exit code", mandatory, [this]() {
				CProcessFixture f;
				AMC::CProcessController core(f.exe->GetAbsoluteFileName(), f.root, f.clock, f.logger);
				core.startProcess("failure", 0);
				waitForExit(core);
				assertTrue(core.getStatus() == CoreStatus::ProcessFinished && core.getExitCode() == 7);
			});
			registerTest("NonzeroStatus", "Distinguish a program failure from a launch failure", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "failure");
				assertTrue(process->GetStatus() == Status::ProcessFinished && f.logger->critical.empty());
			});
			registerTest("DuplicateStart", "A second SDK start leaves a live child alone", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				process->StartProcess("report", 1);
				f.release();
				waitForExit(*process);
				assertTrue(process->GetStatus() == Status::ProcessFinished && !std::filesystem::exists(f.path / "result.bin"));
			});
			registerTest("CompletedRestart", "A completed SDK handle does not execute a second command", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "success");
				process->StartProcess("report", 0);
				assertTrue(process->GetStatus() == Status::ProcessFinished && !std::filesystem::exists(f.path / "result.bin"));
			});
			registerTest("CoreSingleUse", "The core rejects attempts to restart an existing worker", mandatory, [this]() {
				CProcessFixture f;
				AMC::CProcessController core(f.exe->GetAbsoluteFileName(), f.root, f.clock, f.logger);
				core.startProcess("failure", 0);
				waitForExit(core);
				expectError(LIBMC_ERROR_PROCESSHASALREADYBEENSTARTED, [&]() { core.startProcess("success", 0); });
				assertTrue(core.getExitCode() == 7);
			});
			registerTest("MissingExecutable", "Validate the executable before changing state", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				std::filesystem::remove(f.exe->GetAbsoluteFileName());
				expectError(LIBMC_ERROR_PROCESSEXECUTABLENOTFOUND, [&]() { process->StartProcess("", 0); });
				assertTrue(process->GetStatus() == Status::ProcessNotStarted);
			});
			registerTest("RetryPreflight", "Retry the same handle after restoring the executable", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				std::filesystem::remove(f.exe->GetAbsoluteFileName());
				expectError(LIBMC_ERROR_PROCESSEXECUTABLENOTFOUND, [&]() { process->StartProcess("", 0); });
				std::filesystem::copy_file(AMC_PROCESS_FIXTURE, f.exe->GetAbsoluteFileName());
				run(*process, "success");
				assertTrue(process->GetStatus() == Status::ProcessFinished);
			});
			registerTest("InvalidExecutable", "Report a failed OS launch without aborting the runner", mandatory, [this]() {
				CProcessFixture f;
				auto bad = own(f.dir.StoreCustomString("invalid.exe", "invalid"));
				auto process = own(bad->ExecuteFile());
				process->StartProcess("", 0);
				waitForExit(*process);
				assertTrue(process->GetStatus() == Status::ProcessTerminated && f.logger->critical.size() == 1);
			});
			registerTest("RecoverAfterBadImage", "Launch another child after an invalid executable", mandatory, [this]() {
				CProcessFixture f;
				auto bad = own(f.dir.StoreCustomString("invalid.exe", "invalid"));
				auto process = own(bad->ExecuteFile());
				process->StartProcess("", 0);
				waitForExit(*process);
				assertTrue(process->GetStatus() == Status::ProcessTerminated);
				assertTrue(f.report() == "<unset>");
			});
			registerTest("SeparateHandles", "Allow independent runs from the same executable", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				auto second = own(f.exe->ExecuteFile());
				run(*second, "success");
				assertTrue(process->GetStatus() == Status::ProcessStarted && second->GetStatus() == Status::ProcessFinished);
			});
			registerTest("QuotedArguments", "Preserve quoted spaces and empty positional arguments", mandatory, [this]() {
				CProcessFixture f;
				assertTrue(f.report("report one \"two words\" \"\"") == "[one][two words][]<unset>");
			});
			registerTest("LiteralArguments", "Deliver punctuation as arguments without a command shell", mandatory, [this]() {
				CProcessFixture f;
				assertTrue(f.report("report $name a=b x;y") == "[$name][a=b][x;y]<unset>");
			});
			registerTest("ChildEnvironment", "Pass a value containing whitespace and equals to the child", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto result = own(f.dir.AddManagedFile("result.bin"));
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "one = two");
				run(*process, "report");
				auto bytes = readResult(*result);
				assertTrue(std::string(bytes.begin(), bytes.end()) == "one = two");
			});
			registerTest("RemovedEnvironment", "Leave a removed environment key out of the child", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->AddEnvironmentVariable("AMC_PROCESS_TEST", "one");
				auto result = own(f.dir.AddManagedFile("result.bin"));
				process->RemoveEnvironmentVariable("AMC_PROCESS_TEST");
				run(*process, "report");
				auto bytes = readResult(*result);
				assertTrue(std::string(bytes.begin(), bytes.end()) == "<unset>");
			});
		}
	};

	class CProcessTerminationTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ProcessTermination"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ForceStop", "Stop a child that ignores graceful termination on Linux", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("ignore", 0);
				f.ready();
				process->TerminateProcess();
				assertTrue(process->GetStatus() == Status::ProcessTerminated && f.dir.CleanUp());
			});
			registerTest("BeforeStart", "Stopping an idle handle leaves it ready for use", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->TerminateProcess();
				assertTrue(process->GetStatus() == Status::ProcessNotStarted && process->GetRunTimeInMilliseconds() == 0);
			});
			registerTest("StartAfterIdleStop", "An early stop does not cancel a later launch", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->TerminateProcess();
				run(*process, "report");
				assertTrue(std::filesystem::exists(f.path / "result.bin"));
			});
			registerTest("ManualStop", "Wait for termination of a ready child", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				process->TerminateProcess();
				assertTrue(process->GetStatus() == Status::ProcessTerminated && f.logger->fatal.empty());
			});
			registerTest("ImmediateStop", "Handle cancellation before the child signals readiness", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				process->TerminateProcess();
				assertTrue(process->GetStatus() == Status::ProcessTerminated);
			});
			registerTest("RepeatedStop", "Join a manually stopped worker only once", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				process->TerminateProcess();
				process->TerminateProcess();
				assertTrue(process->GetStatus() == Status::ProcessTerminated);
			});
			registerTest("AfterSuccess", "Preserve successful completion on late termination", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "success");
				process->TerminateProcess();
				assertTrue(process->GetStatus() == Status::ProcessFinished);
			});
			registerTest("AfterFailure", "Preserve nonzero exit information after joining", mandatory, [this]() {
				CProcessFixture f;
				AMC::CProcessController core(f.exe->GetAbsoluteFileName(), f.root, f.clock, f.logger);
				core.startProcess("failure", 0);
				waitForExit(core);
				core.terminateProcess();
				assertTrue(core.getExitCode() == 7 && core.getStatus() == CoreStatus::ProcessFinished);
			});
			registerTest("StopExitCode", "Use the cancellation sentinel instead of success", mandatory, [this]() {
				CProcessFixture f;
				AMC::CProcessController core(f.exe->GetAbsoluteFileName(), f.root, f.clock, f.logger);
				core.startProcess("wait", 0);
				f.ready();
				core.terminateProcess();
				assertTrue(core.getExitCode() == -1 && core.getStatus() == CoreStatus::ProcessTerminated);
			});
			registerTest("Timeout", "Enforce a finite deadline for a blocked process", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 100);
				waitForExit(*process);
				assertTrue(process->GetStatus() == Status::ProcessTimedOut && process->GetRunTimeInMilliseconds() >= 100);
			});
			registerTest("TimeoutLog", "Report exactly one deadline violation with the configured interval", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 100);
				waitForExit(*process);
				assertTrue(f.logger->fatal.size() == 1 && f.logger->fatal[0].find("100 milliseconds") != std::string::npos);
			});
			registerTest("TimeoutExitCode", "A timeout cannot publish a successful exit code", mandatory, [this]() {
				CProcessFixture f;
				AMC::CProcessController core(f.exe->GetAbsoluteFileName(), f.root, f.clock, f.logger);
				core.startProcess("wait", 100);
				waitForExit(core);
				assertTrue(core.getStatus() == CoreStatus::ProcessTimedOut && core.getExitCode() == -1);
			});
			registerTest("StopAfterTimeout", "Retain the timeout reason across explicit cleanup", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 100);
				waitForExit(*process);
				process->TerminateProcess();
				assertTrue(process->GetStatus() == Status::ProcessTimedOut);
			});
			registerTest("NoTimeout", "Allow a waiting child to complete on an explicit release", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				f.release();
				waitForExit(*process);
				assertTrue(std::filesystem::exists(f.path / "done") && process->GetStatus() == Status::ProcessFinished);
			});
			registerTest("FinishBeforeDeadline", "Complete a child normally within a long deadline", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "success", 10000);
				assertTrue(f.logger->fatal.empty());
			});
			registerTest("CancelBeforeDeadline", "Keep manual cancellation distinct from timeout", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 10000);
				f.ready();
				process->TerminateProcess();
				assertTrue(process->GetStatus() == Status::ProcessTerminated && f.logger->fatal.empty());
			});
			registerTest("FrozenStopTime", "Freeze runtime after explicit cancellation", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				process->TerminateProcess();
				auto elapsed = own(process->GetRunTime())->ToMicroseconds();
				std::this_thread::sleep_for(std::chrono::milliseconds(4));
				assertTrue(elapsed == own(process->GetRunTime())->ToMicroseconds());
			});
			registerTest("DestroyRunning", "Destroy a live process before cleaning its executable directory", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				process.reset();
				assertTrue(f.dir.CleanUp() && !f.exe->FileExists());
			});
			registerTest("DestroyFinished", "Release a completed worker without an explicit stop", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "success");
				process.reset();
				assertTrue(f.dir.CleanUp() && !f.exe->FileExists());
			});
			registerTest("RecoverAfterTimeout", "Run another command in the same directory after timeout", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 100);
				waitForExit(*process);
				assertTrue(process->GetStatus() == Status::ProcessTimedOut && f.report() == "<unset>");
			});
			registerTest("RecoverAfterStop", "Release process resources for a new run after cancellation", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				process->TerminateProcess();
				assertTrue(process->GetStatus() == Status::ProcessTerminated && f.report() == "<unset>");
			});
			registerTest("IndependentStop", "Stopping one process does not terminate another", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				CProcessFixture other;
				auto second = own(other.exe->ExecuteFile());
				second->StartProcess("wait", 0);
				other.ready();
				process->TerminateProcess();
				assertTrue(second->GetStatus() == Status::ProcessStarted);
				other.release();
				waitForExit(*second);
				assertTrue(second->GetStatus() == Status::ProcessFinished);
			});
		}
	};

	class CProcessOutputTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ProcessOutput"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("SilentDefault", "Do not log output unless requested", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "output");
				assertTrue(f.logger->messages.empty() && f.logger->warnings.empty());
			});
			registerTest("DisableVerbose", "Allow verbose logging to be turned off before start", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->SetVerboseLogging(true);
				process->SetVerboseLogging(false);
				run(*process, "output");
				assertTrue(f.logger->subsystems.empty());
			});
			registerTest("NoOutput", "Do not synthesize lines on empty pipes", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->SetVerboseLogging(true);
				run(*process, "success");
				assertTrue(f.logger->subsystems.empty());
			});
			registerTest("StdoutOrder", "Preserve stdout order across CRLF and blank separators", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->SetVerboseLogging(true);
				run(*process, "output");
				assertTrue(f.logger->messages == std::vector<std::string>({"alpha", "beta", "omega"}));
			});
			registerTest("StderrSeverity", "Keep stderr on the warning channel", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->SetVerboseLogging(true);
				run(*process, "output");
				assertTrue(f.logger->warnings == std::vector<std::string>({"warning", "last"}));
			});
			registerTest("Subsystem", "Route every captured line to the process subsystem", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->SetVerboseLogging(true);
				run(*process, "output");
				assertTrue(f.logger->subsystems == std::vector<std::string>(5, "process"));
			});
			registerTest("UnterminatedLines", "Flush both trailing fragments before reporting completion", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->SetVerboseLogging(true);
				run(*process, "output");
				assertTrue(!f.logger->messages.empty() && f.logger->messages.back() == "omega");
				assertTrue(!f.logger->warnings.empty() && f.logger->warnings.back() == "last");
			});
			registerTest("SplitWrites", "Reassemble fragments independently across two writes", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->SetVerboseLogging(true);
				process->StartProcess("split", 0);
				f.ready();
				f.release();
				waitForExit(*process);
				assertTrue(f.logger->messages == std::vector<std::string>{"first part"});
				assertTrue(f.logger->warnings == std::vector<std::string>{"second part"});
			});
			registerTest("CancelFlush", "Drain both pipes after explicit termination", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->SetVerboseLogging(true);
				process->StartProcess("split", 0);
				f.ready();
				process->TerminateProcess();
				assertTrue(f.logger->messages == std::vector<std::string>{"first"} && f.logger->warnings == std::vector<std::string>{"second"});
			});
			registerTest("LargeStdout", "Reassemble a stdout line larger than the pipe capacity", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->SetVerboseLogging(true);
				run(*process, "large", 10000);
				assertTrue(f.logger->messages == std::vector<std::string>({std::string(262144, 'z'), "end"}));
			});
			registerTest("LargeStderr", "Reassemble a long stderr line without truncation", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->SetVerboseLogging(true);
				run(*process, "large", 10000);
				assertTrue(f.logger->warnings == std::vector<std::string>({std::string(262144, 'z'), "complete"}));
			});
			registerTest("SilentDrain", "Drain both large streams even with logging disabled", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "large", 10000);
				assertTrue(f.logger->subsystems.empty());
			});
			registerTest("ClearBuffers", "Clear captured output without changing logging configuration", mandatory, [this]() {
				CProcessFixture f;
				AMC::CProcessController core(f.exe->GetAbsoluteFileName(), f.root, f.clock, f.logger);
				core.setVerboseLogging(true);
				core.printToStdOut("before");
				core.clearOutputBuffers();
				core.printToStdErr("after");
				assertTrue(f.logger->messages == std::vector<std::string>{"before"} && f.logger->warnings == std::vector<std::string>{"after"});
			});
			registerTest("LiveLogging", "Enable logging while a child is active", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				process->SetVerboseLogging(true);
				f.release();
				waitForExit(*process);
				assertTrue(f.logger->messages == std::vector<std::string>{"released"});
			});
			registerTest("LoggingIsolation", "Keep verbosity local to a single execution", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->SetVerboseLogging(true);
				run(*process, "output");
				auto messages = f.logger->subsystems;
				run(*own(f.exe->ExecuteFile()), "output");
				assertTrue(messages.size() == 5 && messages == f.logger->subsystems);
			});
		}
	};

	class CProcessDirectoryIntegrationTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ProcessDirectoryIntegration"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("DefaultDirectory", "Create output beside the executable by default", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto result = own(f.dir.AddManagedFile("result.bin"));
				run(*process, "report");
				assertTrue(result->FileExists() && result->IsManaged());
			});
			registerTest("SelectedDirectory", "Create output in the selected directory only", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto sub = own(f.dir.CreateSubDirectory("job"));
				process->SetWorkingDirectory(sub.get());
				run(*process, "report");
				assertTrue(own(sub->AddManagedFile("result.bin"))->FileExists() && !std::filesystem::exists(f.path / "result.bin"));
			});
			registerTest("OverrideDirectory", "Use the last directory configured before launch", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto sub = own(f.dir.CreateSubDirectory("job"));
				process->SetWorkingDirectory(sub.get());
				process->SetWorkingDirectory(&f.dir);
				run(*process, "report");
				assertTrue(std::filesystem::exists(f.path / "result.bin") && !sub->HasUnmanagedFiles());
			});
			registerTest("RelativeInput", "Resolve input relative to the selected working directory", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto sub = own(f.dir.CreateSubDirectory("job"));
				process->SetWorkingDirectory(sub.get());
				own(f.dir.StoreCustomString("input.bin", "root"));
				own(sub->StoreCustomString("input.bin", "job"));
				run(*process, "copy");
				assertTrue(readResult(*own(sub->AddManagedFile("result.bin"))) == Bytes({'j','o','b'}));
			});
			registerTest("SpaceInPath", "Pass a working directory containing spaces intact", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto sub = own(f.dir.CreateSubDirectory("job data"));
				process->SetWorkingDirectory(sub.get());
				run(*process, "report");
				assertTrue(sub->HasUnmanagedFiles());
			});
			registerTest("LostDirectory", "Reject a working directory whose owner was released", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				{
					CProcessFixture other;
					process->SetWorkingDirectory(&other.dir);
				}
				expectError(LIBMC_ERROR_WORKINGDIRECTORYCEASEDTOEXIST, [&]() { process->StartProcess("report", 0); });
				assertTrue(process->GetStatus() == Status::ProcessNotStarted);
			});
			registerTest("CleanedDirectory", "Reject a directory cleaned after configuration", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto sub = own(f.dir.CreateSubDirectory("job"));
				process->SetWorkingDirectory(sub.get());
				sub->CleanUp();
				expectError(LIBMC_ERROR_WORKINGDIRECTORYHASBEENCLEANED, [&]() { process->StartProcess("success", 0); });
			});
			registerTest("MissingDirectory", "Detect a working directory removed outside the SDK", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto sub = own(f.dir.CreateSubDirectory("job"));
				process->SetWorkingDirectory(sub.get());
				std::filesystem::remove(sub->GetAbsoluteFilePath());
				expectError(LIBMC_ERROR_WORKINGDIRECTORYNOTFOUND, [&]() { process->StartProcess("report", 0); });
			});
			registerTest("CleanedExecutable", "Reject a cleaned executable directory before launch", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				f.dir.CleanUp();
				expectError(LIBMC_ERROR_WORKINGDIRECTORYHASBEENCLEANED, [&]() { process->StartProcess("success", 0); });
			});
			registerTest("UnmanagedOutput", "Detect a newly created external file", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "report");
				assertTrue(f.dir.HasUnmanagedFiles() && own(f.dir.RetrieveUnmanagedFiles())->Count() == 1);
			});
			registerTest("AdoptOutput", "Adopt external output into managed cleanup", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "report");
				auto files = own(f.dir.RetrieveUnmanagedFiles());
				assertTrue(files->MoveNext());
				auto result = own(files->GetCurrentFile());
				assertTrue(!result->IsManaged());
				result->MakeManaged();
				assertTrue(result->IsManaged() && !f.dir.HasUnmanagedFiles() && f.dir.CleanUp() && !result->FileExists());
			});
			registerTest("ManagedOutput", "Respect an output reservation made before launch", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto result = own(f.dir.AddManagedFile("result.bin"));
				own(f.dir.StoreCustomString("input.bin", "data"));
				run(*process, "copy");
				assertTrue(!f.dir.HasUnmanagedFiles() && own(f.dir.RetrieveManagedFiles())->Count() == 3);
			});
			registerTest("FileSnapshot", "Preserve the listing created before the child ran", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto before = own(f.dir.RetrieveAllFiles());
				run(*process, "report");
				assertTrue(before->Count() == 1 && own(f.dir.RetrieveAllFiles())->Count() == 2);
			});
			registerTest("DirectoryIsolation", "Allow distinct tasks with identical relative filenames", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				CProcessFixture other;
				process->SetWorkingDirectory(&other.dir);
				run(*process, "report");
				assertTrue(other.dir.HasUnmanagedFiles() && !f.dir.HasUnmanagedFiles());
			});
			registerTest("MissingInput", "Report missing input without creating a result", mandatory, [this]() {
				CProcessFixture f;
				AMC::CProcessController core(f.exe->GetAbsoluteFileName(), f.root, f.clock, f.logger);
				core.startProcess("copy", 0);
				waitForExit(core);
				assertTrue(core.getExitCode() == 10 && !std::filesystem::exists(f.path / "result.bin"));
			});
			registerTest("ManagedCleanup", "Remove the executable, input and output after a run", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto result = own(f.dir.AddManagedFile("result.bin"));
				own(f.dir.StoreCustomString("input.bin", "data"));
				run(*process, "copy");
				assertTrue(result->FileExists() && f.dir.CleanUp());
				assertTrue(!result->FileExists() && !f.exe->FileExists() && !std::filesystem::exists(f.path));
			});
		}
	};

	class CExternalProcessingTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ExternalProcessing"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("CopyBinary", "Round-trip zero and non-ASCII bytes through a child", mandatory, [this]() {
				CProcessFixture f;
				const Bytes data = {0, 3, 255, 0, 129};
				assertTrue(processData(f, data, "copy") == data);
			});
			registerTest("CopyEmpty", "Produce an existing empty file from an empty input", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto result = own(f.dir.AddManagedFile("result.bin"));
				own(f.dir.StoreCustomString("input.bin", ""));
				run(*process, "copy");
				assertTrue(result->FileExists() && result->GetSize() == 0);
			});
			registerTest("CopyLarge", "Round-trip a payload across file buffer boundaries", mandatory, [this]() {
				CProcessFixture f;
				Bytes data(1048583);
				for (size_t i = 0; i < data.size(); ++i)
					data[i] = static_cast<uint8_t>(i + i / 1024);
				assertTrue(processData(f, data, "copy") == data);
			});
			registerTest("ReplaceOutput", "Truncate old output when processing a shorter input", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				auto result = own(f.dir.StoreCustomString("result.bin", "old content"));
				own(f.dir.StoreCustomString("input.bin", "x"));
				run(*process, "copy");
				assertTrue(readResult(*result) == Bytes{'x'});
			});
			registerTest("CSVProcessing", "Export a dataset and compute the sum in the helper", mandatory, [this]() {
				CProcessFixture f;
				CEnvironmentFixture environment;
				auto data = measurements(environment, true);
				assertTrue(processData(f, data, "sum") == Bytes({'1','0','\n'}));
			});
			registerTest("RejectMalformedCSV", "Reject a malformed data row without publishing partial output", mandatory, [this]() {
				CProcessFixture f;
				AMC::CProcessController core(f.exe->GetAbsoluteFileName(), f.root, f.clock, f.logger);
				own(f.dir.StoreCustomString("input.bin", "Reading\n1\nbad\n"));
				core.startProcess("sum", 0);
				waitForExit(core);
				assertTrue(core.getExitCode() == 14 && !std::filesystem::exists(f.path / "result.bin"));
			});
			registerTest("PersistResult", "Save child output as a stream independent of the working directory", mandatory, [this]() {
				CProcessFixture f;
				CEnvironmentFixture environment;
				auto bytes = processData(f, measurements(environment, true), "sum");
				auto id = saveResult(environment, bytes);
				assertTrue(f.dir.CleanUp());
				assertTrue(streamData(*own(environment.state.LoadStream(id, true))) == Bytes({'1','0','\n'}));
			});
			registerTest("ReopenDataset", "Reopen the processed binary dataset after destroying both fixtures", mandatory, [this]() {
				CTemporaryDatabase database;
				std::string id;
				{
					CEnvironmentFixture environment(database);
					CProcessFixture f;
					auto bytes = processData(f, measurements(environment, false), "copy");
					id = saveResult(environment, bytes);
				}
				CEnvironmentFixture next(database);
				auto reader = own(next.state.LoadStream(id, true));
				auto table = own(next.state.CreateDataTable());
				table->LoadFromStream(reader.get());
				assertTrue(table->GetRowCount() == 3 && table->GetColumnIdentifier(0) == "y");
				int32_t values[3] = {};
				uint64_t needed = 0;
				table->GetInt32ColumnValues("y", 3, &needed, values);
				assertTrue(needed == 3 && values[0] == 3 && values[1] == 8 && values[2] == -1);
			});
			registerTest("RecoveryAfterFailure", "Process data after a nonzero child exit", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				run(*process, "failure");
				assertTrue(processData(f, Bytes{42}, "copy") == Bytes{42});
			});
			registerTest("RecoveryAfterTimeout", "Process a dataset after an earlier child timed out", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 100);
				waitForExit(*process);
				assertTrue(process->GetStatus() == Status::ProcessTimedOut);
				CEnvironmentFixture environment;
				assertTrue(processData(f, measurements(environment, true), "sum") == Bytes({'1','0','\n'}));
			});
			registerTest("RecoveryAfterCancellation", "Process fresh data after a manual termination", mandatory, [this]() {
				CProcessFixture f;
				auto process = own(f.exe->ExecuteFile());
				process->StartProcess("wait", 0);
				f.ready();
				process->TerminateProcess();
				assertTrue(process->GetStatus() == Status::ProcessTerminated);
				assertTrue(processData(f, Bytes{0, 1}, "copy") == Bytes({0, 1}));
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerProcessTests()
{
	registerTestGroup(std::make_shared<CProcessConfigurationTests>());
	registerTestGroup(std::make_shared<CProcessLifecycleTests>());
	registerTestGroup(std::make_shared<CProcessTerminationTests>());
	registerTestGroup(std::make_shared<CProcessOutputTests>());
	registerTestGroup(std::make_shared<CProcessDirectoryIntegrationTests>());
	registerTestGroup(std::make_shared<CExternalProcessingTests>());
}
