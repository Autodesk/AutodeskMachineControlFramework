/*++

Copyright (C) 2020 Autodesk Inc.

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

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS 'AS IS' AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL AUTODESK INC. BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.


Abstract: This is a stub class definition of CWorkingFileProcess

*/

#include "amc_processcontroller.hpp"
#include "libmc_interfaceexception.hpp"

// Include custom headers here.
#include "Common/common_utils.hpp"

#define AMC_PROCESSCONTROLLER_MAXVARIABLECOUNT 1024
#define AMC_PROCESSCONTROLLER_PIPEREADBUFFER 4096

#include <vector>
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <thread>
#include <cerrno>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#else
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#endif

using namespace AMC;


namespace {
#ifdef _WIN32
	using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;

	struct CPipe {
		Handle reader{ nullptr, CloseHandle };
		Handle writer{ nullptr, CloseHandle };

		CPipe()
		{
			SECURITY_ATTRIBUTES security = { sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };
			HANDLE readHandle, writeHandle;
			if (!CreatePipe(&readHandle, &writeHandle, &security, 0))
				throw ELibMCInterfaceException(LIBMC_ERROR_COULDNOTCREATEPROCESSPIPE);
			reader.reset(readHandle);
			writer.reset(writeHandle);
			if (!SetHandleInformation(reader.get(), HANDLE_FLAG_INHERIT, 0))
				throw ELibMCInterfaceException(LIBMC_ERROR_COULDNOTCREATEPROCESSPIPE);
		}

		size_t available()
		{
			DWORD pending = 0;
			if (!PeekNamedPipe(reader.get(), nullptr, 0, nullptr, &pending, nullptr)) {
				if (GetLastError() == ERROR_BROKEN_PIPE)
					return 0;
				throw ELibMCInterfaceException(LIBMC_ERROR_COULDNOTREADPROCESSPIPE);
			}
			return pending;
		}

		size_t read(char* buffer, size_t capacity)
		{
			DWORD count = 0;
			if (!ReadFile(reader.get(), buffer, DWORD(capacity), &count, nullptr))
				throw ELibMCInterfaceException(LIBMC_ERROR_COULDNOTREADPROCESSPIPE);
			return count;
		}
	};

	class CChildProcess {
		Handle m_Process{ nullptr, CloseHandle };
	public:
		CPipe output, error;

		CChildProcess(const std::string& path, const std::string& directory, const std::string& arguments,
			const std::map<std::string, std::string>& variables)
		{
			auto executable = AMCCommon::CUtils::UTF8toUTF16(path);
			auto cwd = AMCCommon::CUtils::UTF8toUTF16(directory);
			auto command = L"\"" + executable + L"\" " + AMCCommon::CUtils::UTF8toUTF16(arguments);
			std::wstring environment;
			for (const auto& entry : variables)
				environment += AMCCommon::CUtils::UTF8toUTF16(entry.first + "=" + entry.second) + L'\0';
			environment += L'\0';

			// Limit inheritance to this child's standard handles, including during concurrent launches.
			SECURITY_ATTRIBUTES security = { sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };
			Handle input(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
				OPEN_EXISTING, 0, nullptr), CloseHandle);
			if (input.get() == INVALID_HANDLE_VALUE)
				throw ELibMCInterfaceException(LIBMC_ERROR_CREATEPROCESSFAILED);
			HANDLE handles[] = { input.get(), output.writer.get(), error.writer.get() };
			SIZE_T bytes = 0;
			InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
			std::vector<unsigned char> storage(bytes);
			auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
			if (!InitializeProcThreadAttributeList(list, 1, 0, &bytes))
				throw ELibMCInterfaceException(LIBMC_ERROR_CREATEPROCESSFAILED);
			std::unique_ptr<_PROC_THREAD_ATTRIBUTE_LIST, decltype(&DeleteProcThreadAttributeList)>
				attributes(list, DeleteProcThreadAttributeList);
			if (!UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles,
				sizeof(handles), nullptr, nullptr))
				throw ELibMCInterfaceException(LIBMC_ERROR_CREATEPROCESSFAILED);

			STARTUPINFOEXW startup = {};
			startup.lpAttributeList = list;
			startup.StartupInfo.cb = sizeof(startup);
			startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
			startup.StartupInfo.hStdInput = input.get();
			startup.StartupInfo.hStdOutput = output.writer.get();
			startup.StartupInfo.hStdError = error.writer.get();
			PROCESS_INFORMATION process = {};
			if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE,
				CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
				environment.data(), cwd.c_str(), &startup.StartupInfo, &process))
				throw ELibMCInterfaceException(LIBMC_ERROR_CREATEPROCESSFAILED, std::to_string(GetLastError()));

			m_Process.reset(process.hProcess);
			CloseHandle(process.hThread);
			output.writer.reset();
			error.writer.reset();
		}

		bool finished(int32_t& exitCode)
		{
			auto result = WaitForSingleObject(m_Process.get(), 0);
			if (result == WAIT_TIMEOUT)
				return false;
			DWORD code;
			if (result != WAIT_OBJECT_0 || !GetExitCodeProcess(m_Process.get(), &code))
				throw ELibMCInterfaceException(LIBMC_ERROR_CREATEPROCESSFAILED);
			exitCode = static_cast<int32_t>(code);
			m_Process.reset();
			return true;
		}

		void stop() noexcept
		{
			if (m_Process) {
				TerminateProcess(m_Process.get(), 1);
				WaitForSingleObject(m_Process.get(), INFINITE);
				m_Process.reset();
			}
		}

		~CChildProcess() { stop(); }
	};
#else
	struct CPipe {
		int reader, writer;

		CPipe()
		{
			int ends[2];
			if (pipe2(ends, O_CLOEXEC) != 0)
				throw ELibMCInterfaceException(LIBMC_ERROR_COULDNOTCREATEPROCESSPIPE);
			reader = ends[0];
			writer = ends[1];
		}

		CPipe(const CPipe&) = delete;
		CPipe& operator=(const CPipe&) = delete;

		void closeWriter()
		{
			close(writer);
			writer = -1;
		}

		~CPipe()
		{
			close(reader);
			if (writer >= 0)
				closeWriter();
		}

		size_t available()
		{
			int count = 0;
			if (ioctl(reader, FIONREAD, &count) < 0)
				throw ELibMCInterfaceException(LIBMC_ERROR_COULDNOTREADPROCESSPIPE);
			return size_t(count);
		}

		size_t read(char* buffer, size_t capacity)
		{
			ssize_t count;
			do {
				count = ::read(reader, buffer, capacity);
			} while (count < 0 && errno == EINTR);
			if (count < 0)
				throw ELibMCInterfaceException(LIBMC_ERROR_COULDNOTREADPROCESSPIPE);
			return size_t(count);
		}
	};

	class CChildProcess {
		pid_t m_PID = -1;

		pid_t wait(int& status, int flags) noexcept
		{
			pid_t result;
			do {
				result = waitpid(m_PID, &status, flags);
			} while (result < 0 && errno == EINTR);
			if (result != 0)
				m_PID = -1;
			return result;
		}
	public:
		CPipe output, error;

		CChildProcess(const std::string& path, const std::string& directory, const std::string& arguments,
			const std::map<std::string, std::string>& variables)
		{
			std::vector<std::string> tokens{ path }, environment;
			std::istringstream input(arguments);
			std::string token;
			while (input >> std::quoted(token))
				tokens.push_back(token);
			for (const auto& entry : variables)
				environment.push_back(entry.first + "=" + entry.second);

			std::vector<char*> argv, envp;
			for (auto& arg : tokens)
				argv.push_back(arg.data());
			argv.push_back(nullptr);
			for (auto& entry : environment)
				envp.push_back(entry.data());
			envp.push_back(nullptr);

			// A successful exec closes the startup pipe. A failed exec is distinct from exit 127.
			CPipe startup;
			m_PID = fork();
			if (m_PID < 0)
				throw ELibMCInterfaceException(LIBMC_ERROR_CREATEPROCESSFAILED, "fork");
			if (m_PID == 0) {
				// No allocations, locks or logging between fork and exec.
				if (dup2(output.writer, STDOUT_FILENO) >= 0 && dup2(error.writer, STDERR_FILENO) >= 0 &&
					chdir(directory.c_str()) == 0)
					execve(path.c_str(), argv.data(), envp.data());
				const int failure = errno;
				while (write(startup.writer, &failure, sizeof(failure)) < 0 && errno == EINTR) {}
				_exit(127);
			}
			startup.closeWriter();
			output.closeWriter();
			error.closeWriter();
			int failure = 0;
			ssize_t count;
			do {
				count = ::read(startup.reader, &failure, sizeof(failure));
			} while (count < 0 && errno == EINTR);
			if (count != 0) {
				stop();
				throw ELibMCInterfaceException(LIBMC_ERROR_CREATEPROCESSFAILED, std::to_string(failure));
			}
		}

		bool finished(int32_t& exitCode)
		{
			int status = 0;
			auto result = wait(status, WNOHANG);
			if (result < 0)
				throw ELibMCInterfaceException(LIBMC_ERROR_CREATEPROCESSFAILED, "waitpid");
			if (!result)
				return false;
			exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
			return true;
		}

		void stop() noexcept
		{
			if (m_PID <= 0)
				return;
			int status = 0;
			kill(m_PID, SIGTERM);
			for (int i = 0; i < 20; ++i) {
				if (wait(status, WNOHANG) != 0)
					return;
				std::this_thread::sleep_for(std::chrono::milliseconds(5));
			}
			kill(m_PID, SIGKILL);
			wait(status, 0);
		}

		~CChildProcess() { stop(); }
	};
#endif

	// Keep incomplete lines across reads, independently for each stream.
	class CProcessOutput {
		CProcessController& m_Controller;
		void (CProcessController::*m_Emit)(const std::string&);
		std::string m_Line;
	public:
		CProcessOutput(CProcessController& controller, void (CProcessController::*emit)(const std::string&))
			: m_Controller(controller), m_Emit(emit) {}

		void flush()
		{
			if (!m_Line.empty()) {
				(m_Controller.*m_Emit)(m_Line);
				m_Line.clear();
			}
		}

		size_t consume(CPipe& pipe, size_t pending)
		{
			char data[AMC_PROCESSCONTROLLER_PIPEREADBUFFER];
			if (!pending)
				return 0;
			size_t count = pipe.read(data, std::min(pending, sizeof(data)));
			for (size_t i = 0; i < count; ++i) {
				if (data[i] == '\r' || data[i] == '\n')
					flush();
				else
					m_Line += data[i];
			}
			return count;
		}

		void drain(CPipe& pipe)
		{
			size_t pending = pipe.available();
			while (pending) {
				size_t count = consume(pipe, pending);
				if (!count)
					break;
				pending -= count;
			}
			flush();
		}
	};

	std::string directoryPath(WProcessDirectory directory)
	{
		auto instance = directory.lock();
		if (!instance)
			throw ELibMCInterfaceException(LIBMC_ERROR_WORKINGDIRECTORYCEASEDTOEXIST);
		if (!instance->isActive())
			throw ELibMCInterfaceException(LIBMC_ERROR_WORKINGDIRECTORYHASBEENCLEANED);
		auto path = instance->getWorkingDirectory();
		if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(path))
			throw ELibMCInterfaceException(LIBMC_ERROR_WORKINGDIRECTORYNOTFOUND, path);
		return path;
	}
}

CProcessController::CProcessController(const std::string& sAbsoluteExecutableName, WProcessDirectory pExecutableDirectory,
	AMCCommon::PChrono pGlobalChrono, AMC::PLogger pLogger)
	: m_sAbsoluteExecutableName(sAbsoluteExecutableName), m_pExecutableDirectory(pExecutableDirectory),
	m_pWorkingDirectory(pExecutableDirectory), m_sProcessSubsystemName("process"),
	m_Status(eProcessControllerStatus::ProcessNotStarted), m_bVerboseLogging(false),
	m_bTerminateThread(false), m_nExitCode(0), m_pLogger(pLogger)
{
	if (!pGlobalChrono || !pLogger)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
}

CProcessController::~CProcessController()
{
	terminateProcess();
}

eProcessControllerStatus CProcessController::getStatus()
{
	return m_Status;
}

uint64_t CProcessController::getRunTimeInMilliseconds()
{
	return getRunTimeInMicroseconds() / 1000ULL;
}

uint64_t CProcessController::getRunTimeInMicroseconds()
{
	std::lock_guard<std::mutex> lock(m_TimeMutex);
	if (m_Status == eProcessControllerStatus::ProcessNotStarted)
		return 0;
	auto end = m_Status == eProcessControllerStatus::ProcessStarted ? std::chrono::steady_clock::now() : m_EndTime;
	return std::chrono::duration_cast<std::chrono::microseconds>(end - m_StartTime).count();
}

void CProcessController::setWorkingDirectory(WProcessDirectory pDirectory)
{
	std::lock_guard<std::mutex> lock(m_ControlMutex);
	if (m_Status != eProcessControllerStatus::ProcessNotStarted)
		throw ELibMCInterfaceException(LIBMC_ERROR_PROCESSHASALREADYBEENSTARTED);
	directoryPath(pDirectory);
	m_pWorkingDirectory = pDirectory;
}

void CProcessController::addEnvironmentVariable(const std::string & sVariableName, const std::string & sValue)
{
	std::lock_guard<std::mutex> lock(m_ControlMutex);
	if (m_EnvironmentVariables.size () >= AMC_PROCESSCONTROLLER_MAXVARIABLECOUNT)
		throw ELibMCInterfaceException(LIBMC_ERROR_REACHEDENVIRONMENTVARIABLELIMIT, sVariableName);

	if (m_Status != eProcessControllerStatus::ProcessNotStarted)
		throw ELibMCInterfaceException(LIBMC_ERROR_ENVIRONMENTVARIABLECHANGEAFTERSTART, sVariableName);

	if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sVariableName))
		throw ELibMCInterfaceException (LIBMC_ERROR_INVALIDENVIRONMENTVARIABLENAME, sVariableName);

	auto iIter = m_EnvironmentVariables.find(sVariableName);
	if (iIter != m_EnvironmentVariables.end())
		throw ELibMCInterfaceException(LIBMC_ERROR_ENVIRONMENTVARIABLEALREADYEXISTS, sVariableName);

	m_EnvironmentVariables.insert(std::make_pair (sVariableName, sValue));
	m_EnvironmentVariableKeys.push_back(sVariableName);
}

bool CProcessController::environmentVariableExists(const std::string & sVariableName)
{
	std::lock_guard<std::mutex> lock(m_ControlMutex);
	auto iIter = m_EnvironmentVariables.find(sVariableName);
	return (iIter != m_EnvironmentVariables.end());
}

void CProcessController::removeEnvironmentVariable(const std::string & sVariableName)
{
	std::lock_guard<std::mutex> lock(m_ControlMutex);
    if (m_Status != eProcessControllerStatus::ProcessNotStarted)
        throw ELibMCInterfaceException(LIBMC_ERROR_ENVIRONMENTVARIABLECHANGEAFTERSTART, sVariableName);

	m_EnvironmentVariables.erase(sVariableName);

	m_EnvironmentVariableKeys.erase (std::remove(m_EnvironmentVariableKeys.begin(), m_EnvironmentVariableKeys.end(), sVariableName), m_EnvironmentVariableKeys.end());

}

uint32_t CProcessController::getEnvironmentVariableCount()
{
	std::lock_guard<std::mutex> lock(m_ControlMutex);
	return (uint32_t)m_EnvironmentVariableKeys.size();
}

void CProcessController::getEnvironmentVariableByIndex(const uint32_t nVariableIndex, std::string & sVariableName, std::string & sValue)
{
	std::lock_guard<std::mutex> lock(m_ControlMutex);
	if ((size_t)nVariableIndex >= m_EnvironmentVariableKeys.size())
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDENVIRONMENTVARIABLEINDEX, std::to_string (nVariableIndex) + "/" + std::to_string (m_EnvironmentVariableKeys.size()));

	sVariableName = m_EnvironmentVariableKeys.at(nVariableIndex);
	auto iIter = m_EnvironmentVariables.find(sVariableName);

	if (iIter == m_EnvironmentVariables.end ())
		throw ELibMCInterfaceException(LIBMC_ERROR_ENVIRONMENTVARIABLENOTFOUND, sVariableName);

	sValue = iIter->second;


}

void CProcessController::clearEnvironmentVariables()
{
	std::lock_guard<std::mutex> lock(m_ControlMutex);
    if (m_Status != eProcessControllerStatus::ProcessNotStarted)
        throw ELibMCInterfaceException(LIBMC_ERROR_ENVIRONMENTVARIABLECHANGEAFTERSTART);

	m_EnvironmentVariableKeys.clear();
	m_EnvironmentVariables.clear();
}


void CProcessController::startProcess(const std::string& sArgumentString, uint32_t nTimeOutInMs)
{
	std::lock_guard<std::mutex> lock(m_ControlMutex);
	if (m_Status != eProcessControllerStatus::ProcessNotStarted)
		throw ELibMCInterfaceException(LIBMC_ERROR_PROCESSHASALREADYBEENSTARTED);

	directoryPath(m_pExecutableDirectory);
	auto directory = directoryPath(m_pWorkingDirectory);
	if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(m_sAbsoluteExecutableName))
		throw ELibMCInterfaceException(LIBMC_ERROR_PROCESSEXECUTABLENOTFOUND, m_sAbsoluteExecutableName);

	std::lock_guard<std::mutex> timeLock(m_TimeMutex);
	m_StartTime = std::chrono::steady_clock::now();
	m_Status = eProcessControllerStatus::ProcessStarted;
	try {
		m_Thread = std::thread(&CProcessController::runProcess, this, directory, sArgumentString, nTimeOutInMs);
	}
	catch (...) {
		m_Status = eProcessControllerStatus::ProcessNotStarted;
		throw;
	}
}

void CProcessController::terminateProcess()
{
	std::lock_guard<std::mutex> lock(m_ControlMutex);
	if (m_Thread.joinable()) {
		m_bTerminateThread = true;
		m_Thread.join();
	}
}

void CProcessController::runProcess(std::string directory, std::string arguments, uint32_t timeout)
{
	auto status = eProcessControllerStatus::ProcessTerminated;
	int32_t exitCode = -1;
	try {
		CChildProcess child(m_sAbsoluteExecutableName, directory, arguments, m_EnvironmentVariables);
		CProcessOutput output(*this, &CProcessController::printToStdOut);
		CProcessOutput error(*this, &CProcessController::printToStdErr);

		// Read one block per stream per iteration so neither can starve the other or the deadline.
		while (true) {
			if (child.finished(exitCode)) {
				status = eProcessControllerStatus::ProcessFinished;
				break;
			}
			if (m_bTerminateThread || (timeout && getRunTimeInMilliseconds() >= timeout)) {
				if (!m_bTerminateThread)
					status = eProcessControllerStatus::ProcessTimedOut;
				child.stop();
				break;
			}
			auto readOutput = output.consume(child.output, child.output.available());
			auto readError = error.consume(child.error, child.error.available());
			if (!readOutput && !readError)
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
		}

		// Drain pending bytes without waiting for EOF from any descendant holding a pipe.
		output.drain(child.output);
		error.drain(child.error);
		if (status == eProcessControllerStatus::ProcessTimedOut)
			m_pLogger->logMessage("Process timed out after " + std::to_string(timeout) + " milliseconds.",
				m_sProcessSubsystemName, eLogLevel::FatalError);
	}
	catch (...) {
		// No exception may escape the worker, including a failure of the logger itself.
		try {
			m_pLogger->logMessage("Failed to start or monitor process " + m_sAbsoluteExecutableName,
				m_sProcessSubsystemName, eLogLevel::CriticalError);
		}
		catch (...) {}
	}

	std::lock_guard<std::mutex> lock(m_TimeMutex);
	m_EndTime = std::chrono::steady_clock::now();
	m_nExitCode = exitCode;
	m_Status = status;
}

int32_t CProcessController::getExitCode()
{
    return m_nExitCode;
}


void CProcessController::printToStdOut(const std::string& sLine)
{
	{
		std::lock_guard<std::mutex> lock(m_OutputMutex);
		m_StdOutBuffer.push_back(sLine);
	}
    if (m_bVerboseLogging)
        m_pLogger->logMessage(sLine, m_sProcessSubsystemName, AMC::eLogLevel::Message);
}

void CProcessController::printToStdErr(const std::string& sLine)
{
	{
		std::lock_guard<std::mutex> lock(m_OutputMutex);
		m_StdErrBuffer.push_back(sLine);
	}
    if (m_bVerboseLogging)
        m_pLogger->logMessage(sLine, m_sProcessSubsystemName, AMC::eLogLevel::Warning);
}

void CProcessController::clearOutputBuffers()
{
	std::lock_guard<std::mutex> lock(m_OutputMutex);
	m_StdOutBuffer.clear();
	m_StdErrBuffer.clear();
}

void CProcessController::setVerboseLogging(bool bVerboseLogging)
{
    m_bVerboseLogging = bVerboseLogging;
}

