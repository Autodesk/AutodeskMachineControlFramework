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

#include "amc_unittests_systemfixture.hpp"
#include "amc_statemachineinstance.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_statesignalhandler.hpp"

#include <functional>

namespace AMCUnitTest {

	// Exercise the real plugin call and state environment without loading a machine plugin.
	// Each state handle borrows its script from the fixture until the machine is destroyed.
	class CStateMachineFixture {
	private:
		using Environment = LibMCEnv::Impl::IStateEnvironment;
		using Script = std::function<void(Environment&)>;

		static LibMCPluginResult execute(LibMCPlugin_State state, LibMCEnv_StateEnvironment environment)
		{
			auto base = static_cast<LibMCEnv::Impl::IBase*>(environment);
			(*static_cast<Script*>(state))(dynamic_cast<Environment&>(*base));
			return LIBMCPLUGIN_SUCCESS;
		}

		static LibMCPluginResult version(LibMCPlugin_uint32* major, LibMCPlugin_uint32* minor, LibMCPlugin_uint32* micro)
		{
			*major = LIBMCPLUGIN_VERSION_MAJOR;
			*minor = LIBMCPLUGIN_VERSION_MINOR;
			*micro = LIBMCPLUGIN_VERSION_MICRO;
			return LIBMCPLUGIN_SUCCESS;
		}

		static LibMCPluginResult release(LibMCPlugin_Base) { return LIBMCPLUGIN_SUCCESS; }

		static LibMCPluginResult lookup(const char* name, void** address)
		{
			const std::string symbol(name);
			if (symbol == "libmcplugin_state_execute")
				*address = reinterpret_cast<void*>(&execute);
			else if (symbol == "libmcplugin_getversion")
				*address = reinterpret_cast<void*>(&version);
			else if (symbol == "libmcplugin_releaseinstance" || symbol == "libmcplugin_acquireinstance")
				*address = reinterpret_cast<void*>(&release);
			else if (symbol == "libmcplugin_statefactory_createstate")
				*address = reinterpret_cast<void*>(+[](LibMCPlugin_StateFactory, const char*, LibMCPlugin_State*) -> LibMCPluginResult { return LIBMCPLUGIN_ERROR_INVALIDPARAM; });
			else if (symbol == "libmcplugin_createstatefactory")
				*address = reinterpret_cast<void*>(+[](const char*, LibMCPlugin_StateFactory*) -> LibMCPluginResult { return LIBMCPLUGIN_ERROR_INVALIDPARAM; });
			else if (symbol == "libmcplugin_getlasterror")
				*address = reinterpret_cast<void*>(+[](LibMCPlugin_Base, LibMCPlugin_uint32, LibMCPlugin_uint32*, char*, bool*) -> LibMCPluginResult { return LIBMCPLUGIN_ERROR_INVALIDPARAM; });
			else if (symbol == "libmcplugin_injectcomponent")
				*address = reinterpret_cast<void*>(+[](const char*, void*) -> LibMCPluginResult { return LIBMCPLUGIN_ERROR_INVALIDPARAM; });
			else
				return LIBMCPLUGIN_ERROR_COULDNOTFINDLIBRARYEXPORT;
			return LIBMCPLUGIN_SUCCESS;
		}

		LibMCPlugin::PWrapper plugin = LibMCPlugin::CWrapper::loadLibraryFromSymbolLookupMethod(reinterpret_cast<void*>(&lookup));
		Script script;

	public:
		AMC::CStateMachineInstance machine;

		CStateMachineFixture(CSystemFixture& fixture, const std::string& name)
			: machine(name, name, fixture.environment, fixture.system, fixture.journal)
		{
			auto idle = machine.addState("idle", 1);
			auto run = machine.addState("run", 1);
			machine.addState("failed", 1);
			idle->addOutState(run);
			run->addOutState(run);
			for (auto state : {idle, run})
				state->setPluginState(std::make_shared<LibMCPlugin::CState>(plugin.get(), &script));
		}

		void initialize()
		{
			machine.setInitState("idle");
			machine.setFailedState("failed");
		}

		void step(Script callback)
		{
			script = std::move(callback);
			machine.executeStep();
		}

		void start(Script callback)
		{
			script = std::move(callback);
			machine.startThread();
		}
	};
}
