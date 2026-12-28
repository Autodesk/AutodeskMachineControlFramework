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

#include "amc_unittests.hpp"
#include "amc_unittests_libmcdata.hpp"
#include "amc_statejournal.hpp"
#include "amc_systemstate.hpp"
#include "libmcenv_dynamic.hpp"
#include "libmcenv_interfaces.hpp"
#include "libmc_interfaceexception.hpp"

#include <filesystem>

namespace AMCUnitTest {

	class CTemporaryDatabase {
	private:
		const std::string m_Path = "amcf_test_" + AMCCommon::CUtils::createUUID();
		LibMCData::PWrapper m_Wrapper = loadLibMCDataInProcess();

	public:
		CTemporaryDatabase()
		{
			if (!std::filesystem::create_directory(m_Path))
				throw std::runtime_error("Cannot create test directory " + m_Path);
		}

		CTemporaryDatabase(const CTemporaryDatabase&) = delete;
		CTemporaryDatabase& operator=(const CTemporaryDatabase&) = delete;

		~CTemporaryDatabase()
		{
			std::error_code error;
			std::filesystem::remove_all(m_Path, error);
		}

		LibMCData::PDataModel open()
		{
			auto model = m_Wrapper->CreateDataModelInstance();
			model->InitialiseDatabase(m_Path, LibMCData::eDataBaseType::SqLite, m_Path + "/test.db");
			return model;
		}
	};

	class CRecordingLogger : public AMC::CLogger {
	public:
		using CLogger::CLogger;
		std::vector<std::string> critical;
		std::vector<std::string> warnings;

		void logMessageEx(const std::string& message, const std::string&, AMC::eLogLevel level, const std::string&) override
		{
			if (level == AMC::eLogLevel::CriticalError)
				critical.push_back(message);
			if (level == AMC::eLogLevel::Warning)
				warnings.push_back(message);
		}

		void retrieveLogMessages(std::vector<AMC::CLoggerEntry>&, uint32_t, uint32_t, AMC::eLogLevel) override {}
	};

	// Destroy the library handles before their wrappers and the temporary directory.
	struct CSystemFixture {
		CTemporaryDatabase database;
		LibMCData::PDataModel model = database.open();
		AMCCommon::PChrono clock;
		std::shared_ptr<CRecordingLogger> logger = std::make_shared<CRecordingLogger>(clock);
		LibMCEnv::PWrapper environment = LibMCEnv::CWrapper::loadLibraryFromSymbolLookupMethod(
			reinterpret_cast<void*>(&LibMCEnv::Impl::LibMCEnv_GetProcAddress));
		AMC::PStateJournal journal = std::make_shared<AMC::CStateJournal>(
			std::make_shared<AMC::CStateJournalStream>(model->CreateJournalSession(), logger, false), clock);
		AMC::PSystemState system = std::make_shared<AMC::CSystemState>(logger, model, environment, journal, "", clock);

		explicit CSystemFixture(AMCCommon::PChrono source = std::make_shared<AMCCommon::CChrono>())
			: clock(source)
		{
		}
	};

	class CBehaviorTests : public CUnitTestGroup {
	public:
		void initializeTests() override {}

	protected:
		template<class F>
		void expectError(LibMCResult expected, F action)
		{
			try {
				action();
			}
			catch (ELibMCInterfaceException& error) {
				assertTrue(error.getErrorCode() == expected, "Expected " + std::to_string(expected) + ", got " + error.what());
				return;
			}
			assertTrue(false, "Expected error " + std::to_string(expected));
		}
	};
}
