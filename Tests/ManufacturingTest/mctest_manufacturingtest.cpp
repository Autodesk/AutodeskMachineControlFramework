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

#include "libmcplugin_impl.hpp"
#include "amc_test_support.hpp"

using namespace LibMCPlugin::Impl;
using AMCTest::require;
using Environment = LibMCEnv::PStateEnvironment;
using Phase = LibMCEnv::eSignalPhase;

__NODRIVERIMPORT

namespace {
	// All state belongs to one instance. The two workers communicate only by signals.
	class CSimulatedDrive {
	public:
		int64_t completed = 0;
		bool connected = false;
		bool disconnectedOnce = false;

		bool deposit(int64_t layer, bool injectDisconnect)
		{
			require(connected, "Layer submitted to a disconnected drive");
			require(layer == completed + 1, "Skipped or repeated layer");
			if (injectDisconnect && layer == 2 && !disconnectedOnce) {
				disconnectedOnce = true;
				connected = false;
				return false;
			}
			completed = layer;
			return true;
		}
	};

	class CMachineData : public CPluginData {
	public:
		bool controller;
		std::string mode;
		int64_t completed = 0;
		bool recovered = false;
		CSimulatedDrive drive;

		explicit CMachineData(const std::string& instance) : controller(instance == "controller")
		{
			require(controller || instance == "station", "Unknown manufacturing instance");
		}
	};

	class CMachineState : public CState<CMachineData> {
		std::string m_State;

		bool command(Environment env, const std::string& action, int64_t layer, int64_t expected)
		{
			auto signal = env->PrepareSignal("station", "command");
			signal->SetString("action", action);
			signal->SetInteger("layer", layer);
			signal->Trigger();
			require(signal->WaitForHandling(5000), "No reply to " + action);
			if (signal->GetSignalPhase() == Phase::Failed) {
				require(action == "deposit" && layer == 2 && signal->GetIntegerResult("completed") == 1,
					"Unexpected drive failure or partial layer");
				return false;
			}
			require(signal->GetSignalPhase() == Phase::Handled, "Unexpected signal phase for " + action);
			require(signal->GetIntegerResult("completed") == expected, "Wrong layer acknowledged for " + action);
			return true;
		}

		void start(Environment env)
		{
			auto& data = *m_pPluginData;
			data.mode = env->GetStringParameter("job", "mode");
			data.completed = env->GetIntegerParameter("job", "completed");
			require(data.completed == (data.mode == "resume" ? 1 : 0), "Unexpected checkpoint at startup");
			if (data.controller) {
				if (data.mode == "timeout") {
					// No handler consumes this probe. A late claim must discard it.
					auto probe = env->PrepareSignal("controller", "probe");
					probe->Trigger();
					AMCTest::delay(env, 100);
					require(!env->GetUnhandledSignal("probe"), "Expired probe reached its destination");
					require(probe->GetSignalPhase() == Phase::TimedOut, "Missing timeout transition");
				}
				command(env, "connect", data.completed, data.completed);
				env->SetNextState("build");
			}
			else {
				data.drive.completed = data.completed;
				env->SetNextState("listen");
			}
		}

		void build(Environment env)
		{
			auto& data = *m_pPluginData;
			const auto layer = data.completed + 1;
			if (!command(env, "deposit", layer, layer)) {
				require(!data.recovered && (data.mode == "recover" || data.mode == "abort"), "Unexpected disconnect");
				env->SetNextState(data.mode == "recover" ? "recover" : "shutdown");
				return;
			}
			data.completed = layer;
			env->SetIntegerParameter("job", "completed", layer);
			env->SetNextState(layer == 3 || data.mode == "pause" ? "shutdown" : "build");
		}

		void listen(Environment env)
		{
			auto& data = *m_pPluginData;
			auto& drive = data.drive;
			auto request = env->GetUnhandledSignal("command");
			if (!request) {
				env->SetNextState("listen");
				return;
			}
			const auto action = request->GetString("action");
			const auto layer = request->GetInteger("layer");
			if (action == "connect") {
				require(!drive.connected && !drive.disconnectedOnce && layer == drive.completed, "Invalid startup");
				drive.connected = true;
			}
			else if (action == "reset") {
				require(!drive.connected && drive.disconnectedOnce && layer == drive.completed, "Invalid recovery");
				drive.connected = true;
			}
			else if (action == "deposit") {
				if (!drive.deposit(layer, data.mode == "disconnect")) {
					request->SetIntegerResult("completed", drive.completed);
					request->SignalFailed("Drive disconnected before motion");
					env->SetNextState("listen");
					return;
				}
				env->SetIntegerParameter("job", "completed", drive.completed);
			}
			else {
				require(action == "stop" && layer == drive.completed, "Unsafe shutdown");
				require(drive.disconnectedOnce == (data.mode == "disconnect"), "Expected fault was not exercised");
				drive.connected = false;
			}
			request->SetIntegerResult("completed", drive.completed);
			request->SignalHandled();
			env->SetNextState(action == "stop" ? "shutdown" : "listen");
		}

	public:
		CMachineState(const std::string& name, PPluginData data) : CState<CMachineData>(name, name, data), m_State(name) {}

		void Execute(Environment env) override
		{
			auto& data = *m_pPluginData;
			if (m_State == "startup")
				start(env);
			else if (m_State == "build")
				build(env);
			else if (m_State == "listen")
				listen(env);
			else if (m_State == "recover") {
				command(env, "reset", data.completed, data.completed);
				data.recovered = true;
				env->SetNextState("build");
			}
			else if (m_State == "shutdown") {
				if (data.controller) {
					const int64_t expected = (data.mode == "abort" || data.mode == "pause") ? 1 : 3;
					require(data.completed == expected && data.recovered == (data.mode == "recover"), "Wrong build outcome");
					command(env, "stop", data.completed, expected);
				}
				else
					require(!data.drive.connected, "Drive left enabled");
				env->SetNextState("success");
			}
			else
				env->SetNextState(m_State);
		}
	};
}

CStateFactory::CStateFactory(const std::string& instance)
{
	m_pPluginData = std::make_shared<CMachineData>(instance);
}

IState* CStateFactory::CreateState(const std::string& name)
{
	for (auto state : {"startup", "build", "listen", "recover", "shutdown", "success", "fatalerror"})
		if (name == state)
			return new CMachineState(name, m_pPluginData);
	throw ELibMCPluginInterfaceException(LIBMCPLUGIN_ERROR_INVALIDSTATENAME);
}
