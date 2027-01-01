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

#include <map>
#include <set>

using namespace LibMCPlugin::Impl;
using AMCTest::require;
using Environment = LibMCEnv::PStateEnvironment;
using Phase = LibMCEnv::eSignalPhase;

__NODRIVERIMPORT

namespace {
	using Trigger = LibMCEnv::PSignalTrigger;
	using Handler = LibMCEnv::PSignalHandler;
	constexpr uint32_t replyTimeout = 5000;

	// Define the expected final controller checkpoint independently of the state transitions.
	const std::map<std::string, int64_t> expectedLayers = {
		{"normal", 3}, {"timeout", 3}, {"recover", 3}, {"abort", 1}, {"pause", 1}, {"resume", 3},
		{"duplicate", 3}, {"gap", 3}, {"queue", 3}, {"clear", 3}, {"expire", 3}, {"delayed", 3},
		{"cancel", 1}, {"interlock", 1}, {"resetfailure", 1}, {"exhausted", 1},
		{"unconfirmed", 3}, {"interrupt", 1}, {"reconcile", 3}, {"ahead", 2},
		{"recipe", 3}, {"recipeSkip", 3}, {"recipePause", 3}, {"recipeFault", 1},
		{"recipeRetry", 3}, {"recipeEdit", 3}, {"recipeStop", 1}, {"recipeResume", 3}
	};
	const std::set<std::string> stationModes = {
		"normal", "resume", "committed", "disconnect", "resetfailure", "repeated", "interlock",
		"unconfirmed", "hold", "gated"
	};

	// Each worker has its own data. Only signals cross the controller/station boundary.
	class CSimulatedDrive {
	public:
		int64_t completed = 0;
		bool connected = false;
		bool interlocked = false;
		unsigned disconnects = 0;

		std::string deposit(int64_t layer, const std::string& fault)
		{
			if (interlocked)
				return "interlocked";
			require(connected, "Layer submitted to a disconnected drive");
			if (layer != completed + 1)
				return layer <= completed ? "duplicate" : "gap";

			if (layer == 2) {
				if (fault == "interlock") {
					interlocked = true;
					connected = false;
					return "trip";
				}
				if (fault == "repeated" || ((fault == "disconnect" || fault == "resetfailure") && !disconnects)) {
					++disconnects;
					connected = false;
					return "disconnect";
				}
			}

			completed = layer;
			return "";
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

	Trigger prepare(Environment env, const std::string& action, int64_t layer)
	{
		auto signal = env->PrepareSignal("station", "command");
		signal->SetString("action", action);
		signal->SetInteger("layer", layer);
		return signal;
	}

	void expectReply(Trigger signal, const std::string& action, int64_t expected, const std::string& fault = "")
	{
		require(signal->WaitForHandling(replyTimeout), "No reply to " + action);
		const auto actualFault = signal->GetStringResult("fault");
		require(signal->GetSignalPhase() == (fault.empty() ? Phase::Handled : Phase::Failed) && actualFault == fault,
			action + " expected " + (fault.empty() ? "success" : fault) + ", received " +
			(actualFault.empty() ? "no fault" : actualFault));
		const auto actual = signal->GetIntegerResult("completed");
		require(actual == expected, action + " expected layer " + std::to_string(expected) + ", received " + std::to_string(actual));
	}

	void command(Environment env, const std::string& action, int64_t layer, int64_t expected, const std::string& fault = "")
	{
		auto signal = prepare(env, action, layer);
		signal->Trigger();
		expectReply(signal, action, expected, fault);
	}

	// A separate channel lets the controller release the station even with a full motion queue.
	void releaseStation(Environment env, const std::string& action)
	{
		auto release = env->PrepareSignal("station", "release");
		release->SetString("action", action);
		release->Trigger();
		require(release->WaitForHandling(replyTimeout) && release->GetSignalPhase() == Phase::Handled,
			"Station did not confirm " + action);
	}

	std::string waitForRelease(Environment env)
	{
		Handler release;
		AMCTest::requireSignal(env, "release", replyTimeout, release);
		const auto action = release->GetString("action");
		release->SignalHandled();
		return action;
	}

	class CMachineState : public CState<CMachineData> {
		std::string m_State;

		void checkpoint(Environment env, int64_t layer)
		{
			auto& data = *m_pPluginData;
			require(layer == data.completed + 1, "Controller skipped or repeated a layer");
			env->SetIntegerParameter("job", "completed", layer);
			data.completed = layer;
		}

		void queueLayers(Environment env)
		{
			const auto& mode = m_pPluginData->mode;
			auto first = prepare(env, "deposit", 1);
			require(first->GetTotalSignalQueueSlots() == 2 && first->GetAvailableSignalQueueSlots() == 2,
				"Unexpected initial command capacity");
			if (mode == "expire") {
				require(first->TryTriggerWithTimeout(20), "Cannot queue short-lived deposit");
				AMCTest::delay(env, 100);
				auto replacement = prepare(env, "deposit", 1);
				replacement->Trigger();
				releaseStation(env, "continue");
				expectReply(replacement, "replacement deposit", 1);
				require(first->GetSignalPhase() == Phase::TimedOut, "Expired motion was not discarded");
				checkpoint(env, 1);
				return;
			}

			first->Trigger();
			auto second = prepare(env, "deposit", 2);
			second->Trigger();
			auto third = prepare(env, "deposit", 3);
			require(!third->CanTrigger() && third->GetAvailableSignalQueueSlots() == 0 && !third->TryTrigger(),
				"Overloaded queue accepted a third deposit");
			require(third->GetSignalPhase() == Phase::InPreparation, "Rejected command was consumed");
			if (mode == "clear") {
				releaseStation(env, "clear");
				require(first->WaitForHandling(replyTimeout) && first->GetSignalPhase() == Phase::Cleared &&
					second->WaitForHandling(replyTimeout) && second->GetSignalPhase() == Phase::Cleared,
					"Cancelled commands were not cleared");
				command(env, "status", 0, 0);
				return;
			}

			releaseStation(env, "continue");
			expectReply(first, "queued layer 1", 1);
			checkpoint(env, 1);
			expectReply(second, "queued layer 2", 2);
			checkpoint(env, 2);
			require(third->GetAvailableSignalQueueSlots() == 2 && third->CanTrigger() && third->TryTrigger(),
				"Failed to retry the rejected command after draining the queue");
			expectReply(third, "retried layer 3", 3);
			checkpoint(env, 3);
		}

		using RunStatus = LibMCEnv::eOperationSequenceExecutionStatus;

		// Advance the cursor over committed work without sending motion to the station.
		void restoreCursor(const LibMCEnv::POperationSequenceExecution& run)
		{
			for (int64_t layer = 1; layer <= m_pPluginData->completed; ++layer) {
				auto previous = run->DispatchNextOperation();
				require(previous && previous->GetIntegerValue("layer") == layer, "Checkpoint does not match recipe");
			}
		}

		void startRecipe(Environment env)
		{
			const auto& mode = m_pPluginData->mode;
			auto sdk = env->GetOperationSequenceHandler();
			auto type = sdk->RegisterOperationType("coat", "deposit");
			type->AddIntegerParameter("layer", "Layer", 1, 1, 3)->SetRequired(true);
			sdk->ValidateDispatcherTransitions("dispatch");
			if (mode == "recipeResume") {
				require(sdk->HasSequence("job") && sdk->GetSequence("job")->GetRevision() == 1, "Missing stored recipe");
			}
			else {
				auto recipe = sdk->CreateSequence("job");
				for (int layer = 1; layer <= 3; ++layer) {
					if (layer == 2 && mode == "recipeSkip") {
						auto disabled = recipe->AddOperation("coat");
						disabled->SetRawValue("layer", "1");
						disabled->SetEnabled(false);
					}
					recipe->AddOperation("coat")->SetRawValue("layer", std::to_string(layer));
				}
				require(sdk->PublishSequence(recipe, "", false)->GetRevision() == 1, "Unexpected initial revision");
			}
			auto run = env->StartOperationSequence("cycle", "job", "", "dispatch");
			restoreCursor(run);
			env->SetNextState("dispatch");
		}

		void dispatch(Environment env)
		{
			auto run = env->FindOperationSequenceExecution("cycle", true);
			auto step = run->DispatchNextOperation();
			if (!step) {
				require(run->GetStatus() == RunStatus::Completed && m_pPluginData->completed == 3, "Incomplete recipe");
				env->SetNextState("shutdown");
				return;
			}
			require(step->GetRevision() == 1 && step->GetTargetState() == "deposit", "Dispatch changed target or revision");
			env->SetNextState(step->GetTargetState());
		}

		void executeDeposit(Environment env)
		{
			auto& data = *m_pPluginData;
			auto step = env->GetDispatchedOperation();
			auto run = env->FindOperationSequenceExecution("cycle", true);
			const auto layer = step->GetIntegerValue("layer");
			require(layer == data.completed + 1 && step->GetRevision() == 1, "Duplicate or out-of-order motion");
			if (layer == 2 && (data.mode == "recipeFault" || data.mode == "recipeRetry") && !data.recovered) {
				command(env, "deposit", layer, 1, "disconnect");
				step->MarkFailed("disconnect");
				require(run->GetStatus() == RunStatus::Failed, "Execution did not enter failed state");
				if (data.mode == "recipeFault") {
					env->SetNextState("shutdown");
					return;
				}
				command(env, "reset", 1, 1);
				data.recovered = true;
				run->Restart();
				restoreCursor(run);
				env->SetNextState("dispatch");
				return;
			}
			command(env, "deposit", layer, layer);
			checkpoint(env, layer);
			if (layer == 1 && data.mode == "recipeEdit") {
				auto edit = run->GetSequence()->CreateWorkingCopy();
				edit->GetOperation(1)->SetRawValue("layer", "3");
				auto next = env->GetOperationSequenceHandler()->PublishSequence(edit, "", false);
				require(next->GetRevision() == 2 && run->GetSequence()->GetRevision() == 1, "Execution followed a new revision");
			}
			if (layer == 1 && data.mode == "recipeStop")
				env->SetNextState("shutdown");
			else if (layer == 1 && data.mode == "recipePause")
				env->SetNextState("paused");
			else
				env->SetNextState(step->GetReturnState());
		}

		void start(Environment env)
		{
			auto& data = *m_pPluginData;
			data.mode = env->GetStringParameter("job", "mode");
			data.completed = env->GetIntegerParameter("job", "completed");
			const auto& mode = data.mode;
			require(data.controller ? expectedLayers.count(mode) != 0 : stationModes.count(mode) != 0, "Unknown mode: " + mode);
			env->LogMessage("Scenario " + mode + " starting at layer " + std::to_string(data.completed));
			const int64_t initial = mode == "resume" || mode == "reconcile" || mode == "recipeResume" ? 1 :
				(mode == "committed" || mode == "ahead" ? 2 : 0);
			require(data.completed == initial, "Unexpected checkpoint at startup");
			if (!data.controller) {
				data.drive.completed = data.completed;
				env->SetNextState("listen");
				return;
			}

			if (mode == "timeout") {
				auto probe = env->PrepareSignal("controller", "probe");
				probe->Trigger();
				AMCTest::delay(env, 100);
				require(!env->GetUnhandledSignal("probe"), "Expired probe reached its destination");
				require(probe->GetSignalPhase() == Phase::TimedOut, "Missing timeout transition");
			}
			if (mode == "ahead") {
				command(env, "connect", 2, 1, "mismatch");
				env->SetNextState("shutdown");
				return;
			}
			if (mode == "reconcile") {
				command(env, "status", 1, 2);
				checkpoint(env, 2);
			}
			command(env, "connect", data.completed, data.completed);
			if (mode == "queue" || mode == "clear" || mode == "expire")
				queueLayers(env);
			if (mode.find("recipe") == 0) {
				startRecipe(env);
				return;
			}
			env->SetNextState(data.completed == 3 ? "shutdown" : "build");
		}

		void heldDeposit(Environment env, bool cancel)
		{
			auto motion = prepare(env, "deposit", 2);
			motion->Trigger();
			Handler claimed;
			AMCTest::requireSignal(env, "claimed", replyTimeout, claimed);
			require(claimed->GetUUID("command") == motion->GetSignalUUID(), "Station claimed the wrong command");
			claimed->SignalHandled();
			require(!motion->WaitForHandling(10) && motion->GetSignalPhase() == Phase::InProcess,
				"A local wait timeout changed the in-flight command");
			releaseStation(env, cancel ? "cancel" : "finish");
			expectReply(motion, "held layer", cancel ? 1 : 2, cancel ? "cancelled" : "");
		}

		void build(Environment env)
		{
			auto& data = *m_pPluginData;
			const auto layer = data.completed + 1;
			const auto& mode = data.mode;
			if (layer == 2 && (mode == "recover" || mode == "abort" || mode == "resetfailure" || mode == "exhausted") &&
				(!data.recovered || mode == "exhausted")) {
				command(env, "deposit", layer, 1, "disconnect");
				env->SetNextState(mode == "abort" || data.recovered ? "shutdown" : "recover");
				return;
			}
			if (layer == 2 && mode == "interlock") {
				command(env, "deposit", layer, 1, "trip");
				command(env, "reset", 1, 1, "interlocked");
				command(env, "deposit", layer, 1, "interlocked");
				env->SetNextState("shutdown");
				return;
			}
			if (layer == 2 && (mode == "unconfirmed" || mode == "interrupt")) {
				// The command failed after motion. Never retry until the station reports its position.
				command(env, "deposit", layer, -1, "unconfirmed");
				if (mode == "interrupt") {
					env->SetNextState("shutdown");
					return;
				}
				command(env, "status", 1, 2);
			}
			else if (layer == 2 && (mode == "delayed" || mode == "cancel")) {
				heldDeposit(env, mode == "cancel");
				if (mode == "cancel") {
					env->SetNextState("shutdown");
					return;
				}
			}
			else {
				if (layer == 2 && mode == "duplicate")
					command(env, "deposit", 1, 1, "duplicate");
				if (layer == 2 && mode == "gap")
					command(env, "deposit", 3, 1, "gap");
				command(env, "deposit", layer, layer);
			}
			checkpoint(env, layer);
			env->SetNextState(layer == 3 || mode == "pause" ? "shutdown" : "build");
		}

		std::string deposit(Environment env, Handler request, int64_t layer)
		{
			auto& data = *m_pPluginData;
			if (data.mode == "hold" && layer == 2) {
				auto claimed = env->PrepareSignal("controller", "claimed");
				claimed->SetUUID("command", request->GetSignalUUID());
				claimed->Trigger();
				const auto decision = waitForRelease(env);
				require(claimed->WaitForHandling(replyTimeout) && claimed->GetSignalPhase() == Phase::Handled,
					"Controller did not confirm the command identity");
				if (decision == "cancel")
					return "cancelled";
				require(decision == "finish", "Invalid in-flight decision");
			}
			auto fault = data.drive.deposit(layer, data.mode);
			if (!fault.empty())
				return fault;
			env->SetIntegerParameter("job", "completed", data.drive.completed);
			if (data.mode == "unconfirmed" && layer == 2)
				return "unconfirmed";
			return "";
		}

		void listen(Environment env)
		{
			auto& data = *m_pPluginData;
			auto& drive = data.drive;
			auto request = env->ClaimSignalFromQueue("command");
			if (!request) {
				env->SetNextState("listen");
				return;
			}
			const auto action = request->GetString("action");
			const auto layer = request->GetInteger("layer");
			std::string fault;
			if (action == "connect") {
				require(!drive.connected && !drive.disconnects, "Invalid startup");
				if (layer != drive.completed)
					fault = "mismatch";
				else
					drive.connected = true;
			}
			else if (action == "reset") {
				require(!drive.connected && layer == drive.completed, "Invalid recovery");
				if (drive.interlocked)
					fault = "interlocked";
				else {
					require(drive.disconnects == 1, "Reset without a recoverable disconnect");
					if (data.mode == "resetfailure")
						fault = "resetfailure";
					else
						drive.connected = true;
				}
			}
			else if (action == "deposit")
				fault = deposit(env, request, layer);
			else if (action == "stop") {
				require(env->SignalQueueIsEmpty("command"), "Motion still queued at shutdown");
				if (layer != drive.completed)
					require((data.mode == "unconfirmed" && layer == 1 && drive.completed == 2) ||
						(data.mode == "resume" && layer == 2 && drive.completed == 1 && !drive.connected),
						"Unexpected checkpoint mismatch at shutdown");
				if (data.mode == "disconnect" || data.mode == "resetfailure")
					require(drive.disconnects == 1, "Expected disconnect was not exercised");
				if (data.mode == "repeated")
					require(drive.disconnects == 2 && !drive.connected, "Incorrect retry count");
				if (data.mode == "interlock")
					require(drive.interlocked && !drive.connected, "Reset bypassed the interlock");
				drive.connected = false;
			}
			else
				require(action == "status", "Unexpected station command");

			require(env->GetIntegerParameter("job", "completed") == drive.completed, "Station checkpoint diverged");
			request->SetIntegerResult("completed", fault == "unconfirmed" ? -1 : drive.completed);
			request->SetStringResult("fault", fault);
			if (fault.empty())
				request->SignalHandled();
			else
				request->SignalFailed(fault);

			if (action == "connect" && data.mode == "gated") {
				const auto decision = waitForRelease(env);
				if (decision == "clear") {
					require(env->QueueHasSignal("command"), "No pending motion to cancel");
					env->ClearUnhandledSignalsOfType("command");
					require(env->SignalQueueIsEmpty("command"), "Cancellation left pending motion");
				}
				else
					require(decision == "continue", "Invalid queue decision");
			}
			env->SetNextState(action == "stop" ? "shutdown" : "listen");
		}

		void shutdown(Environment env)
		{
			auto& data = *m_pPluginData;
			if (data.controller) {
				const auto& mode = data.mode;
				const auto expected = expectedLayers.at(mode);
				require(data.completed == expected && env->GetIntegerParameter("job", "completed") == expected,
					"Wrong controller checkpoint at shutdown");
				require(data.recovered == (mode == "recover" || mode == "exhausted" || mode == "recipeRetry"), "Unexpected recovery outcome");
				const auto position = mode == "interrupt" ? 2 : (mode == "ahead" ? 1 : expected);
				command(env, "stop", data.completed, position);
			}
			else
				require(!data.drive.connected, "Drive left enabled");
			env->SetNextState("success");
		}

	public:
		CMachineState(const std::string& name, PPluginData data) : CState<CMachineData>(name, name, data), m_State(name) {}

		void Execute(Environment env) override
		{
			auto& data = *m_pPluginData;
			if (m_State == "startup")
				start(env);
			else if (m_State == "dispatch")
				dispatch(env);
			else if (m_State == "deposit")
				executeDeposit(env);
			else if (m_State == "paused") {
				auto run = env->FindOperationSequenceExecution("cycle", true);
				require(run->GetStatus() == RunStatus::Running && run->GetNextOperationIndex() == 1, "Lost pause position");
				command(env, "status", 1, 1);
				env->SetNextState("dispatch");
			}
			else if (m_State == "build")
				build(env);
			else if (m_State == "listen")
				listen(env);
			else if (m_State == "recover") {
				if (data.mode == "resetfailure") {
					command(env, "reset", data.completed, data.completed, "resetfailure");
					env->SetNextState("shutdown");
				}
				else {
					command(env, "reset", data.completed, data.completed);
					data.recovered = true;
					env->SetNextState("build");
				}
			}
			else if (m_State == "shutdown")
				shutdown(env);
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
	for (auto state : {"startup", "dispatch", "deposit", "paused", "build", "listen", "recover", "shutdown", "success", "fatalerror"})
		if (name == state)
			return new CMachineState(name, m_pPluginData);
	throw ELibMCPluginInterfaceException(LIBMCPLUGIN_ERROR_INVALIDSTATENAME);
}
