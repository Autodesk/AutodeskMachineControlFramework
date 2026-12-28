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

#include "amc_test_process.hpp"

#include <cstdint>
#include <fstream>
#include <iterator>
#include <system_error>
#include <thread>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace AMCTest {
	namespace fs = std::filesystem;

#ifdef _WIN32
	fs::path executablePath()
	{
		std::wstring name(32768, L'\0');
		const auto length = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
		if (!length || length == name.size())
			throw std::runtime_error("Cannot locate test executable");
		return name.substr(0, length);
	}

	namespace {
		struct Handle {
			HANDLE value;
			explicit Handle(HANDLE handle) : value(handle) {}
			Handle(const Handle&) = delete;
			Handle& operator=(const Handle&) = delete;
			~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
		};

		// Follow the CRT rules for backslashes preceding a quote or the end of an argument.
		std::wstring quote(const std::wstring& argument)
		{
			std::wstring result = L"\"";
			size_t slashes = 0;
			for (auto ch : argument) {
				if (ch == L'\\') {
					++slashes;
					continue;
				}
				result.append(ch == L'"' ? 2 * slashes + 1 : slashes, L'\\');
				slashes = 0;
				result += ch;
			}
			result.append(2 * slashes, L'\\');
			return result + L'"';
		}
	}

	static void launch(sProcessResult& result, const fs::path& executable, const std::vector<std::string>& arguments,
		const fs::path& directory, const fs::path& log, std::chrono::milliseconds timeout)
	{
		auto command = quote(executable.wstring());
		for (const auto& argument : arguments)
			command += L" " + quote(fs::path(argument).wstring());

		SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
		Handle output(CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
		Handle input(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr));
		Handle job(CreateJobObjectW(nullptr, nullptr));
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
		limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		if (output.value == INVALID_HANDLE_VALUE || input.value == INVALID_HANDLE_VALUE || !job.value ||
			!SetInformationJobObject(job.value, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
			throw std::system_error(GetLastError(), std::system_category(), "Cannot prepare test process");

		STARTUPINFOW startup{};
		startup.cb = sizeof(startup);
		startup.dwFlags = STARTF_USESTDHANDLES;
		startup.hStdInput = input.value;
		startup.hStdOutput = startup.hStdError = output.value;
		PROCESS_INFORMATION info{};
		if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED | CREATE_NO_WINDOW,
			nullptr, directory.c_str(), &startup, &info))
			throw std::system_error(GetLastError(), std::system_category(), "Cannot launch test");
		Handle process(info.hProcess), thread(info.hThread);
		if (!AssignProcessToJobObject(job.value, process.value) || ResumeThread(thread.value) == DWORD(-1)) {
			const auto code = GetLastError();
			TerminateProcess(process.value, 1);
			throw std::system_error(code, std::system_category(), "Cannot supervise test process");
		}

		auto status = WaitForSingleObject(process.value, static_cast<DWORD>(timeout.count()));
		if (status == WAIT_TIMEOUT) {
			result.timedOut = true;
			TerminateJobObject(job.value, 1);
			status = WaitForSingleObject(process.value, 5000);
		}
		DWORD code = 0;
		if (status != WAIT_OBJECT_0 || !GetExitCodeProcess(process.value, &code))
			throw std::runtime_error("Cannot collect test exit status");
		result.exitCode = static_cast<int>(code);
	}
#else
	fs::path executablePath()
	{
		return fs::read_symlink("/proc/self/exe");
	}

	static void launch(sProcessResult& result, const fs::path& executable, const std::vector<std::string>& arguments,
		const fs::path& directory, const fs::path& log, std::chrono::milliseconds timeout)
	{
		std::vector<char*> argv{const_cast<char*>(executable.c_str())};
		for (const auto& argument : arguments)
			argv.push_back(const_cast<char*>(argument.c_str()));
		argv.push_back(nullptr);

		const auto deadline = std::chrono::steady_clock::now() + timeout;
		const auto pid = fork();
		if (pid < 0)
			throw std::system_error(errno, std::generic_category(), "Cannot fork test");
		if (pid == 0) {
			const int out = open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
			const int in = open("/dev/null", O_RDONLY);
			if (out < 0 || in < 0 || setpgid(0, 0) || chdir(directory.c_str()) ||
				dup2(in, STDIN_FILENO) < 0 || dup2(out, STDOUT_FILENO) < 0 || dup2(out, STDERR_FILENO) < 0)
				_exit(126);
			if (out > STDERR_FILENO) close(out);
			if (in > STDERR_FILENO) close(in);
			execv(executable.c_str(), argv.data());
			_exit(127);
		}

		int status = 0;
		for (;;) {
			auto waited = waitpid(pid, &status, WNOHANG);
			if (waited == pid)
				break;
			if (waited < 0 && errno != EINTR)
				throw std::system_error(errno, std::generic_category(), "Cannot wait for test");
			if (std::chrono::steady_clock::now() >= deadline) {
				result.timedOut = true;
				kill(-pid, SIGKILL);
				kill(pid, SIGKILL); // Also covers a child stalled before setpgid.
				while (waitpid(pid, &status, 0) < 0)
					if (errno != EINTR)
						throw std::system_error(errno, std::generic_category(), "Cannot reap test");
				break;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
		result.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
	}
#endif

	sProcessResult runProcess(const fs::path& executable, const std::vector<std::string>& arguments,
		const fs::path& workingDirectory, std::chrono::milliseconds timeout)
	{
		if (timeout.count() <= 0 || timeout.count() >= UINT32_MAX)
			throw std::invalid_argument("Invalid process timeout");
		const auto directory = fs::absolute(workingDirectory);
		const auto log = directory / "process.log";
		sProcessResult result;
		launch(result, fs::absolute(executable), arguments, directory, log, timeout);

		// A file avoids blocking a worker on a full pipe. Retain the last MiB for diagnostics.
		std::ifstream stream(log, std::ios::binary | std::ios::ate);
		if (stream) {
			constexpr std::streamoff limit = 1024 * 1024;
			std::streamoff size = stream.tellg();
			stream.seekg(size > limit ? size - limit : 0);
			result.output.assign(std::istreambuf_iterator<char>(stream), {});
		}
		return result;
	}
}
