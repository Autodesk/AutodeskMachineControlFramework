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

#include "amc_unittests_systemfixture.hpp"

#include "amc_statemachineinstance.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_statesignalhandler.hpp"

#include <chrono>
#include <future>

namespace AMCUnitTest {

	// Exercise the real plugin call and state environment without loading a machine plugin.
	// Each state handle borrows its script from the fixture until the machine is destroyed.
	class CStateMachineFixture : public CSystemFixture {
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
		AMC::CStateMachineInstance machine{"controller", "Controller", environment, system, journal};

		CStateMachineFixture()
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

	class CControlTests : public CBehaviorTests {
	public:
		std::string getTestGroupName() override { return "StateControl"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("DeclaredTransition", "Publish the transition and pass the previous state to each step", mandatory, [this]() {
				CStateMachineFixture f;
				f.initialize();
				std::vector<std::string> previous;
				auto next = [&](auto& env) {
					previous.push_back(env.GetPreviousState());
					env.SetNextState("run");
				};
				f.step(next);
				assertTrue(f.system->stateMachineData()->getInstanceStateName("controller") == "run");
				f.step(next);
				f.step(next);
				assertTrue(previous == std::vector<std::string>({"idle", "idle", "run"}));
				assertTrue(f.machine.getCurrentStateName() == "run");
				assertTrue(f.logger->critical.empty());
			});

			registerTest("WorkerLifecycle", "Observe a transition on the worker and clear state when joined", mandatory, [this]() {
				CStateMachineFixture f;
				f.initialize();
				std::promise<std::string> entered;
				auto previous = entered.get_future();
				f.start([&, reported = false](auto& env) mutable {
					if (!reported && env.GetMachineState("controller") == "run") {
						entered.set_value(env.GetPreviousState());
						reported = true;
					}
					env.SetNextState("run");
				});
				auto status = previous.wait_for(std::chrono::seconds(5));
				f.machine.terminateThread();
				assertTrue(status == std::future_status::ready, "Worker never entered run");
				assertTrue(previous.get() == "idle");
				assertTrue(f.system->stateMachineData()->getInstanceStateName("controller").empty());
				assertTrue(f.logger->critical.empty());
			});

			registerTest("SelfLoopLifetime", "A transition back to the same state does not own it", mandatory, [this]() {
				std::weak_ptr<AMC::CStateMachineState> state;
				{
					CStateMachineFixture f;
					state = f.machine.findState("run", true);
					assertTrue(state.lock()->getOutstateName(0) == "run");
				}
				assertTrue(state.expired());
			});

			registerTest("MissingStates", "Reject missing setup before executing a callback", mandatory, [this]() {
				CStateMachineFixture f;
				expectError(LIBMC_ERROR_NOCURRENTSTATE, [&]() { f.step({}); });
				f.machine.setInitState("idle");
				expectError(LIBMC_ERROR_NOFAILEDSTATE, [&]() { f.step({}); });
				assertTrue(f.machine.getCurrentStateName() == "idle");
				assertTrue(f.logger->critical.empty());
			});

			registerTest("EmptyTransition", "No next state enters the failure state", mandatory, [this]() {
				checkFailure([](auto&) {}, std::to_string(LIBMC_ERROR_NOOUTSTATEGIVEN));
			});
			registerTest("UndeclaredTransition", "Reject an existing state outside the declared edges", mandatory, [this]() {
				checkFailure([](auto& env) { env.SetNextState("idle"); }, std::to_string(LIBMC_ERROR_INVALIDOUTSTATEGIVEN));
			});
			registerTest("InterruptedStep", "A callback failure discards its proposed transition", mandatory, [this]() {
				checkFailure([](auto& env) {
					env.SetNextState("run");
					throw std::runtime_error("interrupted callback");
				}, "interrupted callback");
			});
			registerTest("SignalDelivery", "Claim and complete a queued UUID exactly once", mandatory, [this]() { signalDelivery(); });
			registerTest("SignalUUIDFields", "Round trip UUID arguments and results through the state environment", mandatory,
				[this]() { signalUUIDFields(false); });
			registerTest("SignalUUIDFailure", "Preserve the correlation UUID and unset fields on a failed reply", mandatory,
				[this]() { signalUUIDFields(true); });
			registerTest("SignalTimeout", "Release queue capacity after a reaction timeout", mandatory, [this]() {
				CSystemFixture f;
				auto handler = f.system->stateSignalHandler();
				auto queue = handler->registerInstance("controller");
				queue->addSignalDefinition("start", {}, {}, 100, 1000, 1, nullptr);
				auto id = AMCCommon::CUtils::createUUID();
				assertTrue(queue->addNewInQueueSignal("start", id, "{}", 100, f.clock->getElapsedMicroseconds()));
				handler->checkForReactionTimeouts(f.clock->getElapsedMicroseconds() + 100001);
				assertTrue(handler->getSignalPhase(id) == AMC::eAMCSignalPhase::TimedOut);
				assertTrue(queue->queueIsEmpty("start"));
				assertTrue(queue->canTrigger("start"));
				std::string claimed, data;
				assertFalse(queue->claimSignalMessage("start", false, 0, 0, claimed, data, true));
			});
		}

	private:
		template<class F>
		void checkFailure(F callback, const std::string& reason)
		{
			CStateMachineFixture f;
			f.initialize();
			f.step(callback);
			assertTrue(f.machine.currentStateIsFailureState(), "Expected failed state, got " + f.machine.getCurrentStateName());
			assertTrue(f.system->stateMachineData()->getInstanceStateName("controller") == "failed");
			assertTrue(f.logger->critical.size() == 1);
			assertTrue(f.logger->critical.front().find(reason) != std::string::npos, f.logger->critical.front());
		}

		void signalUUIDFields(bool fail)
		{
			CStateMachineFixture f;
			f.initialize();
			auto queue = f.system->stateSignalHandler()->registerInstance("controller");
			queue->addSignalDefinition("motion", {{"job", "uuid", true}, {"parent", "uuid", false}},
				{{"command", "uuid", true}, {"attachment", "uuid", false}}, 60000, 1000, 1, nullptr);
			const auto job = AMCCommon::CUtils::createUUID();
			const auto empty = AMCCommon::CUtils::createEmptyUUID();
			f.step([&](auto& env) {
				auto release = &LibMCEnv::Impl::IBase::ReleaseBaseClassInterface;
				std::unique_ptr<LibMCEnv::Impl::ISignalTrigger, decltype(release)> trigger(env.PrepareSignal("controller", "motion"), release);
				trigger->SetUUID("job", job);
				trigger->Trigger();
				std::unique_ptr<LibMCEnv::Impl::ISignalHandler, decltype(release)> request(env.ClaimSignalFromQueue("motion"), release);
				assertTrue(request != nullptr);
				assertTrue(request->GetUUID("job") == job && request->GetUUID("parent") == empty);
				request->SetUUIDResult("command", request->GetSignalUUID());
				if (fail)
					request->SignalFailed("drive stopped");
				else
					request->SignalHandled();
				assertTrue(trigger->WaitForHandling(0));
				assertTrue(trigger->GetSignalPhase() == (fail ? LibMCEnv::eSignalPhase::Failed : LibMCEnv::eSignalPhase::Handled));
				assertTrue(trigger->GetUUIDResult("command") == trigger->GetSignalUUID());
				assertTrue(trigger->GetUUIDResult("attachment") == empty);
				env.SetNextState("run");
			});
			if (!f.logger->critical.empty())
				assertTrue(false, f.logger->critical.front());
			assertTrue(f.machine.getCurrentStateName() == "run");
		}

		void signalDelivery()
		{
			CStateMachineFixture f;
			f.initialize();
			auto handler = f.system->stateSignalHandler();
			auto queue = handler->registerInstance("controller");
			queue->addSignalDefinition("start", {}, {}, 60000, 1000, 1, nullptr);
			auto id = AMCCommon::CUtils::createUUID();
			auto enqueue = [&](const std::string& uuid) {
				return queue->addNewInQueueSignal("start", uuid, "{}", 60000, f.clock->getElapsedMicroseconds());
			};
			assertTrue(enqueue(id));
			assertTrue(handler->getSignalPhase(id) == AMC::eAMCSignalPhase::InQueue);
			assertFalse(enqueue(AMCCommon::CUtils::createUUID()));
			expectError(LIBMC_ERROR_SIGNALALREADYTRIGGERED, [&]() { enqueue(id); });

			f.step([&](auto& env) {
				LibMCEnv::Impl::ISignalHandler* raw = nullptr;
				if (!env.WaitForSignal("start", 0, raw) || !raw)
					throw std::runtime_error("Missing queued signal");
				// WaitForSignal returns one owned reference.
				auto release = &LibMCEnv::Impl::IBase::ReleaseBaseClassInterface;
				std::unique_ptr<LibMCEnv::Impl::ISignalHandler, decltype(release)> signal(raw, release);
				assertTrue(signal->GetSignalUUID() == id);
				signal->SignalInProcess();
				assertTrue(handler->getSignalPhase(id) == AMC::eAMCSignalPhase::InProcess, "Claim did not enter InProcess");
				std::string claimed, data;
				assertFalse(queue->claimSignalMessage("start", false, 0, 0, claimed, data, true), "Second claim succeeded");
				signal->SignalHandled();
				env.SetNextState("run");
			});
			if (!f.logger->critical.empty())
				assertTrue(false, f.logger->critical.front());
			assertTrue(f.machine.getCurrentStateName() == "run");
			assertTrue(handler->getSignalPhase(id) == AMC::eAMCSignalPhase::Handled);
			assertTrue(queue->getAvailableSignalQueueEntryCount("start") == 1);
		}
	};
}

void AMCUnitTest::CUnitTests::registerControlTests()
{
	registerTestGroup(std::make_shared<CControlTests>());
}
