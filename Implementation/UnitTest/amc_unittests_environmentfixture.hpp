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

#include "amc_unittests_apifixture.hpp"
#include "amc_parameterhandler.hpp"
#include "amc_parametergroup.hpp"
#include "amc_resourcepackage.hpp"
#include "amc_statemachinedata.hpp"
#include "libmcenv_driverenvironment.hpp"
#include "libmcenv_interfaceexception.hpp"
#include "libmcenv_stateenvironment.hpp"
#include "libmcenv_uienvironment.hpp"

#include <cmath>

namespace AMCUnitTest {

	// SDK factories return an owning interface pointer to the plugin.
	template<class T>
	inline std::unique_ptr<T> own(T* instance)
	{
		if (!instance)
			throw std::runtime_error("SDK factory returned an empty handle");
		return std::unique_ptr<T>(instance);
	}

	struct CEnvironmentFixture : CConfiguredAPI {
		using CConfiguredAPI::CConfiguredAPI;

		AMCCommon::PChrono clock = system()->getGlobalChronoInstance();
		AMC::PParameterHandler parameters = std::make_shared<AMC::CParameterHandler>("main", clock,
			system()->stateMachineData()->getFrontendChangeCounter());
		LibMCEnv::Impl::CStateEnvironment state{system(), parameters, "main", clock->getStartTimeStampInMicrosecondsSince1970(), "idle"};

		std::unique_ptr<LibMCEnv::Impl::IBuild> build(uint32_t layerCount = 1)
		{
			auto data = toolpath(layerCount);
			auto id = textField(finish(upload(data, "build"), data, "build"), "contextuuid");
			if (!state.HasBuildJob(id))
				throw std::runtime_error("Uploaded job missing from state environment");
			auto job = own(state.GetBuildJob(id));
			if (job->GetStorageSHA256() != Utils::calculateSHA256FromData(data.data(), data.size()))
				throw std::runtime_error("SDK checksum differs from uploaded 3MF");
			return job;
		}
	};

	class CEnvironmentChecks : public CBehaviorTests {
	protected:
		template<class F>
		void expectSDKError(LibMCEnvResult code, F action)
		{
			try {
				action();
			}
			catch (ELibMCEnvInterfaceException& error) {
				assertTrue(error.getErrorCode() == code, "Expected SDK error " + std::to_string(code) + ", got " + error.what());
				return;
			}
			assertTrue(false, "Expected SDK error " + std::to_string(code));
		}

		std::unique_ptr<LibMCEnv::Impl::CDriverEnvironment> makeDriver(CEnvironmentFixture& f,
			AMC::PResourcePackage driver = AMC::CResourcePackage::makeEmpty("driver"),
			AMC::PResourcePackage machine = AMC::CResourcePackage::makeEmpty("machine"))
		{
			auto group = f.parameters->addGroup("drive", "Drive");
			group->setJournal(nullptr, "main");
			auto system = f.system();
			return std::make_unique<LibMCEnv::Impl::CDriverEnvironment>(group,
				driver, machine,
				system->getToolpathHandlerInstance(), system->getMeshHandlerInstance(), f.database.path().string(),
				system->getLoggerInstance(), f.model, f.clock, "drive", system->getStateJournalInstance(),
				system->getTelemetryHandlerInstance(), system->getStreamRegistryInstance());
		}
	};
}
