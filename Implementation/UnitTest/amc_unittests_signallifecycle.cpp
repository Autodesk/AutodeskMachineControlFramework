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
#include "amc_unittests_manualclock.hpp"
#include "amc_unittests_scriptedmachine.hpp"
#include "amc_statesignal.hpp"
#include "libmcenv_signalhandler.hpp"
#include "libmcenv_signaltrigger.hpp"

namespace AMCUnitTest {
	namespace {
		using Phase = AMC::eAMCSignalPhase;
		using SDKPhase = LibMCEnv::eSignalPhase;
		using Trigger = LibMCEnv::Impl::CSignalTrigger;
		using Handler = LibMCEnv::Impl::CSignalHandler;

		struct CSignalFixture : CSystemFixture {
			std::shared_ptr<CManualClock> timer;
			AMC::PStateSignalHandler registry = system->getStateSignalHandlerInstance();
			AMC::PStateSignalInstance motor = registry->registerInstance("motor");
			AMC::PParameterGroup stats = std::make_shared<AMC::CParameterGroup>("stats", "Signal statistics", clock);
			AMC::PStateSignalSlot slot;

			explicit CSignalFixture(std::shared_ptr<CManualClock> source = std::make_shared<CManualClock>())
				: CSystemFixture(source), timer(source)
			{
				const std::vector<AMC::CStateSignalParameter> fields = {
					{"label", "string", false}, {"distance", "double", false}, {"steps", "int", false},
					{"ready", "bool", false}, {"job", "uuid", false}
				};
				slot = motor->addSignalDefinition("move", fields, fields, 100, 50, 3, stats);
				motor->addSignalDefinition("stop", {}, {}, 100, 50, 1, nullptr);
			}

			uint64_t now() { return timer->getElapsedMicroseconds(); }
			void advance(uint64_t us) { timer->advanceMicroseconds(us); }
			void expire() { registry->checkForReactionTimeouts(now()); }
			void archive() { registry->autoArchiveMessages(now()); }

			int64_t count(const std::string& name)
			{
				return stats->getIntParameterValueByName(name + "_move");
			}

			AMC::PStateSignalMessage add(uint32_t timeout = 100, const std::string& data = "{}")
			{
				auto msg = slot->addNewInQueueSignalInternal(Utils::createUUID(), data, timeout, now());
				if (!msg)
					throw std::runtime_error("Signal queue unexpectedly full");
				return msg;
			}

			auto claim(bool consume = true)
			{
				return slot->claimMessageFromQueueInternal(true, now(), now(), consume);
			}

			void finish(const AMC::PStateSignalMessage& msg, const std::string& result = "{}")
			{
				registry->changeSignalPhaseToHandled(msg->getUUID(), result, now());
			}

			void fail(const AMC::PStateSignalMessage& msg)
			{
				registry->changeSignalPhaseToFailed(msg->getUUID(), "{}", "jammed", now());
			}

			bool live(const AMC::PStateSignalMessage& msg)
			{
				return registry->findSignalSlotOfMessage(msg->getUUID()) == slot;
			}

			auto prepare(const std::string& name = "move")
			{
				return std::make_unique<Trigger>(registry, "motor", name, clock);
			}

			auto send()
			{
				auto trigger = prepare();
				trigger->Trigger();
				return trigger;
			}

			auto receiver(Trigger& trigger)
			{
				auto id = trigger.GetSignalUUID();
				return std::make_unique<Handler>(registry, id, clock);
			}
		};

		struct CArchive : AMC::CStateSignalArchiveWriter {
			struct Entry {
				std::string machine, signal, uuid, input, result, error;
				Phase phase;
			};
			std::vector<Entry> entries;

			void writeSignalMessageToArchive(const std::string& machine, const std::string& signal,
				const AMC::CStateSignalMessage* msg) override
			{
				entries.push_back({machine, signal, msg->getUUID(), msg->getParameterDataJSON(),
					msg->getResultDataJSON(), msg->getErrorMessage(), msg->getPhase()});
			}
		};

		// Run both real plugin callbacks on the same thread, in a controlled order.
		struct CMachinePair : CSignalFixture {
			CStateMachineFixture sender{*this, "controller"};
			CStateMachineFixture station{*this, "motor"};

			CMachinePair()
			{
				registry->registerInstance("controller")->addSignalDefinition("ack", {}, {}, 100, 50, 1, nullptr);
				sender.initialize();
				station.initialize();
			}

			template<class F>
			void step(CStateMachineFixture& target, F action)
			{
				// Each scripted state has a one millisecond repeat delay.
				advance(1000);
				target.step([&](auto& env) {
					action(env);
					env.SetNextState("run");
				});
				if (!logger->critical.empty())
					throw std::runtime_error(logger->critical.front());
				if (target.machine.getCurrentStateName() != "run")
					throw std::runtime_error("Signal callback failed");
			}

			auto dispatch(int64_t steps = 42)
			{
				std::unique_ptr<LibMCEnv::Impl::ISignalTrigger> trigger;
				step(sender, [&](auto& env) {
					trigger = own(env.PrepareSignal("motor", "move"));
					trigger->SetInteger("steps", steps);
					trigger->Trigger();
				});
				return trigger;
			}
		};
	}

	class CSignalLifecycleTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "SignalLifecycle"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("DirectTimestamp", "Record the completion time even when a queued message is handled without a claim", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.advance(2300);
				f.finish(msg);
				assertTrue(msg->getTerminalTimestamp() == f.now());
			});
			registerTest("Creation", "Use the global elapsed clock for creation and start without a terminal timestamp", mandatory, [this]() {
				CSignalFixture f;
				f.advance(900);
				auto msg = f.add();
				assertTrue(msg->getCreationTimestamp() == f.now() && msg->getTerminalTimestamp() == 0);
			});
			registerTest("Lookup", "Resolve the receiving instance, signal name and original parameters", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(100, R"({"steps":12})");
				std::string instance, name, data;
				assertTrue(f.registry->findSignalPropertiesByUUID(msg->getUUID(), instance, name, data));
				assertTrue(instance == "motor" && name == "move" && data == R"({"steps":12})");
			});
			registerTest("UnknownProperties", "A missing message has no parameter binding", mandatory, [this]() {
				CSignalFixture f;
				std::string machine, signal, data;
				assertFalse(f.registry->findSignalPropertiesByUUID(Utils::createUUID(), machine, signal, data));
			});
			registerTest("Definitions", "Resolve definitions on the correct machine and tolerate an optional missing slot", mandatory, [this]() {
				CSignalFixture f;
				assertTrue(f.motor->getInstanceName() == "motor" && f.motor->getSignalSlotOrNull("move") == f.slot);
				assertTrue(!f.motor->getSignalSlotOrNull("absent"));
			});
			registerTest("DuplicateDefinition", "Reject redefinition without replacing an active slot", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				expectError(LIBMC_ERROR_DUPLICATESIGNAL, [&]() { f.motor->addSignalDefinition("move", {}, {}, 1, 1, 1, nullptr); });
				assertTrue(f.live(msg) && f.claim() == msg);
			});
			registerTest("EmptyDefinition", "Reject an unnamed signal", mandatory, [this]() {
				CSignalFixture f;
				expectError(LIBMC_ERROR_INVALIDSIGNALNAME, [&]() { f.motor->addSignalDefinition("", {}, {}, 1, 1, 1, nullptr); });
			});
			registerTest("DuplicateMachine", "Reject duplicate machine registration without losing its signals", mandatory, [this]() {
				CSignalFixture f;
				expectError(LIBMC_ERROR_DUPLICATESIGNALINSTANCENAME, [&]() { f.registry->registerInstance("motor"); });
				assertTrue(f.registry->getInstance("motor") == f.motor);
			});
			registerTest("UnknownMachine", "Lookups cannot create machines", mandatory, [this]() {
				CSignalFixture f;
				expectError(LIBMC_ERROR_SIGNALINSTANCENOTFOUND, [&]() { f.registry->getInstance("missing"); });
			});
			registerTest("UnknownSlot", "Require a declared queue for triggering", mandatory, [this]() {
				CSignalFixture f;
				expectError(LIBMC_ERROR_COULDNOTFINDSIGNAL, [&]() { f.motor->canTrigger("missing"); });
			});
			registerTest("InProcess", "Mark a selected message busy by ID and leave its neighbors queued", mandatory, [this]() {
				CSignalFixture f;
				auto first = f.add();
				auto second = f.add();
				f.registry->changeSignalPhaseToInProcess(second->getUUID(), f.now());
				assertTrue(second->getPhase() == Phase::InProcess && f.claim() == first && !f.claim());
			});
			registerTest("DoubleClaim", "Do not claim an in-process message twice", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.claim();
				assertFalse(f.slot->changeSignalPhaseToInProcessInternal(msg->getUUID(), f.now()));
				assertTrue(msg->getPhase() == Phase::InProcess);
			});
			registerTest("HandledImmutable", "Preserve the first successful result and completion time", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.claim();
				f.finish(msg, "first");
				auto stamp = msg->getTerminalTimestamp();
				f.advance(250);
				f.finish(msg, "second");
				f.fail(msg);
				assertTrue(msg->getResultDataJSON() == "first" && msg->getTerminalTimestamp() == stamp);
				assertTrue(f.count("handled") == 1 && f.count("failed") == 0 && msg->getErrorMessage().empty());
			});
			registerTest("FailedImmutable", "A late success cannot replace an error", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.claim();
				f.fail(msg);
				f.finish(msg, "late");
				assertTrue(msg->getPhase() == Phase::Failed && msg->getErrorMessage() == "jammed");
				assertTrue(msg->getResultDataJSON() == "{}" && f.count("failed") == 1 && !f.count("handled"));
			});
			registerTest("ClearedImmutable", "Clearing prevents later processing or acknowledgement", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.slot->clearQueueInternal();
				f.registry->changeSignalPhaseToInProcess(msg->getUUID(), f.now());
				f.finish(msg);
				f.fail(msg);
				assertTrue(msg->getPhase() == Phase::Cleared && msg->getResultDataJSON().empty());
			});
			registerTest("DirectFailure", "Record failure details and release the pending slot", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.advance(23);
				f.fail(msg);
				assertTrue(msg->getErrorMessage() == "jammed" && msg->getTerminalTimestamp() == f.now());
				assertTrue(f.count("failed") == 1 && f.slot->queueIsEmpty());
			});
			registerTest("FinalizeActive", "Remove a claimed signal without producing an archive record", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.claim();
				assertTrue(f.registry->finalizeSignal(msg->getUUID()) && !f.live(msg));
				assertFalse(f.registry->finalizeSignal(msg->getUUID()));
				assertTrue(f.count("archived") == 0);
			});
			registerTest("FinalizeTerminal", "Finalization removes completed results from UUID lookup", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.finish(msg);
				assertTrue(f.registry->finalizeSignal(msg->getUUID()));
				expectError(LIBMC_ERROR_SIGNALNOTFOUND, [&]() { f.registry->getResultDataJSON(msg->getUUID()); });
			});
			registerTest("UnknownTransitions", "Reject all transitions for a missing UUID", mandatory, [this]() {
				CSignalFixture f;
				auto id = Utils::createUUID();
				expectError(LIBMC_ERROR_SIGNALNOTFOUND, [&]() { f.registry->changeSignalPhaseToInProcess(id, f.now()); });
				expectError(LIBMC_ERROR_SIGNALNOTFOUND, [&]() { f.registry->changeSignalPhaseToHandled(id, "{}", f.now()); });
				expectError(LIBMC_ERROR_SIGNALNOTFOUND, [&]() { f.registry->changeSignalPhaseToFailed(id, "{}", "error", f.now()); });
			});
			registerTest("UnknownPhase", "A missing UUID has no live phase", mandatory, [this]() {
				CSignalFixture f;
				expectError(LIBMC_ERROR_SIGNALNOTFOUND, [&]() { f.registry->getSignalPhase(Utils::createUUID()); });
			});
			registerTest("TelemetryIntervals", "Publish separate maxima for queue, processing and acknowledgement", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.advance(17);
				f.claim();
				f.advance(23);
				f.finish(msg);
				f.advance(50000);
				f.archive();
				assertTrue(f.count("reactiontime") == 17 && f.count("finishtime") == 23 && f.count("acknowledgetime") == 50000);
			});
		}
	};

	class CSignalQueueTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "SignalQueue"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("WrongSlotErase", "A failed erase must not unregister another queue's message", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				assertFalse(f.motor->getSignalSlot("stop")->eraseMessage(msg->getUUID()));
				assertTrue(f.live(msg));
			});
			registerTest("Order", "Repeated peeks preserve FIFO order and capacity", mandatory, [this]() {
				CSignalFixture f;
				auto first = f.add();
				auto second = f.add();
				assertTrue(f.claim(false) == first && f.claim(false) == first);
				assertTrue(f.motor->getAvailableSignalQueueEntryCount("move") == 1);
				assertTrue(f.claim() == first && f.claim() == second && !f.claim());
			});
			registerTest("MiddleErase", "Finalizing the middle of a queue preserves both neighbors", mandatory, [this]() {
				CSignalFixture f;
				auto first = f.add();
				auto middle = f.add();
				auto last = f.add();
				assertTrue(f.registry->finalizeSignal(middle->getUUID()));
				assertTrue(!f.live(middle) && f.claim() == first && f.claim() == last);
			});
			registerTest("CompleteByID", "Direct completion removes only the addressed queued message", mandatory, [this]() {
				CSignalFixture f;
				auto a = f.add();
				auto b = f.add();
				auto c = f.add();
				f.finish(b);
				assertTrue(f.claim() == a && f.claim() == c && !f.claim());
			});
			registerTest("FailByID", "Direct failure in a full queue immediately permits a replacement", mandatory, [this]() {
				CSignalFixture f;
				auto a = f.add();
				auto b = f.add();
				auto c = f.add();
				f.fail(a);
				auto replacement = f.add();
				assertTrue(f.claim() == b && f.claim() == c && f.claim() == replacement);
			});
			registerTest("OverflowPreservesOwner", "A full queue must not register the rejected UUID or inflate statistics", mandatory, [this]() {
				CSignalFixture f;
				f.add();
				f.add();
				f.add();
				auto id = Utils::createUUID();
				assertFalse(f.motor->addNewInQueueSignal("move", id, "{}", 100, f.now()));
				assertTrue(!f.registry->findSignalSlotOfMessage(id) && f.count("triggered") == 3);
			});
			registerTest("ReleasedOnClaim", "Processing does not consume queue capacity", mandatory, [this]() {
				CSignalFixture f;
				auto a = f.add();
				f.add();
				f.add();
				assertFalse(f.motor->canTrigger("move"));
				assertTrue(f.claim() == a && f.motor->canTrigger("move"));
				f.add();
				assertTrue(f.slot->queueIsFull() && a->getPhase() == Phase::InProcess);
			});
			registerTest("DuplicatePending", "Refuse to replace an existing message or its arguments", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(50, "left");
				assertTrue(!f.slot->addNewInQueueSignalInternal(msg->getUUID(), "right", 5, f.now()));
				assertTrue(f.claim() == msg && msg->getParameterDataJSON() == "left" && f.count("triggered") == 1);
			});
			registerTest("CrossSlotUUID", "A registry collision cannot enqueue into a second slot", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				expectError(LIBMC_ERROR_SIGNALALREADYTRIGGERED, [&]() {
					f.motor->addNewInQueueSignal("stop", msg->getUUID(), "{}", 100, f.now());
				});
				assertTrue(f.live(msg) && f.motor->queueIsEmpty("stop"));
			});
			registerTest("RegistrationConflict", "A conflicting registration inside the slot preserves the first owner", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				auto other = f.motor->getSignalSlot("stop");
				expectError(LIBMC_ERROR_SIGNALALREADYTRIGGERED, [&]() {
					other->addNewInQueueSignalInternal(msg->getUUID(), "{}", 100, f.now());
				});
				assertTrue(f.live(msg) && other->queueIsEmpty() && f.claim() == msg);
			});
			registerTest("ReuseAfterFinalization", "An explicitly finalized ID may be registered again", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				auto id = msg->getUUID();
				f.registry->finalizeSignal(id);
				assertTrue(f.motor->addNewInQueueSignal("stop", id, "{}", 100, f.now()));
				assertTrue(f.registry->findSignalSlotOfMessage(id) == f.motor->getSignalSlot("stop"));
			});
			registerTest("ClearPendingOnly", "Clearing a queue leaves accepted work in process", mandatory, [this]() {
				CSignalFixture f;
				auto busy = f.add();
				f.claim();
				auto pending = f.add();
				assertTrue(f.slot->clearQueueInternal() == 1 && !f.slot->clearQueueInternal());
				assertTrue(busy->getPhase() == Phase::InProcess && pending->getPhase() == Phase::Cleared);
			});
			registerTest("ClearByType", "Draining one signal type preserves other pending work", mandatory, [this]() {
				CSignalFixture f;
				f.add();
				auto stop = f.prepare("stop");
				stop->Trigger();
				f.motor->clearUnhandledSignalsOfType("move", f.now());
				assertTrue(f.slot->queueIsEmpty() && stop->GetSignalPhase() == SDKPhase::InQueue);
			});
			registerTest("ClearMachine", "Clear multiple queues without touching the same name on another instance", mandatory, [this]() {
				CSignalFixture f;
				auto peer = f.registry->registerInstance("peer");
				peer->addSignalDefinition("move", {}, {}, 100, 50, 1, nullptr);
				auto msg = f.add();
				auto stop = f.prepare("stop");
				stop->Trigger();
				peer->addNewInQueueSignal("move", Utils::createUUID(), "{}", 100, f.now());
				f.motor->clearUnhandledSignals(f.now());
				assertTrue(!peer->queueIsEmpty("move") && msg->getPhase() == Phase::Cleared && stop->HasBeenHandled());
			});
			registerTest("ClaimPayload", "Return the UUID and the matching parameter snapshot together", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(100, "payload");
				std::string id, data;
				assertTrue(f.motor->claimSignalMessage("move", true, f.now(), f.now(), id, data, true));
				assertTrue(msg->getUUID() == id && data == "payload" && msg->getPhase() == Phase::InProcess);
			});
			registerTest("IndependentLimits", "Each queue has its own capacity and trigger eligibility", mandatory, [this]() {
				CSignalFixture f;
				auto stop = f.prepare("stop");
				stop->Trigger();
				assertTrue(f.motor->getTotalSignalQueueSize("stop") == 1 && !f.motor->canTrigger("stop"));
				assertTrue(f.motor->getAvailableSignalQueueEntryCount("move") == 3 && f.motor->canTrigger("move"));
			});
		}
	};

	class CSignalTimeoutTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "SignalTimeout"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("Deadline", "Time out at exactly the configured reaction deadline", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(10);
				f.advance(10000);
				f.expire();
				assertTrue(msg->getPhase() == Phase::TimedOut && msg->getTerminalTimestamp() == f.now());
			});
			registerTest("BeforeDeadline", "One microsecond before expiry the message can still be claimed", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(1);
				f.advance(999);
				f.expire();
				assertTrue(f.claim() == msg && !f.count("timeout"));
			});
			registerTest("SingleCount", "Repeated scans count one timeout and release the slot once", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(1);
				f.advance(1001);
				f.expire();
				f.expire();
				assertTrue(f.count("timeout") == 1 && f.live(msg) && f.motor->getAvailableSignalQueueEntryCount("move") == 3);
			});
			registerTest("MixedDeadlines", "Expire only the middle request without disturbing FIFO order", mandatory, [this]() {
				CSignalFixture f;
				auto a = f.add(50);
				auto b = f.add(1);
				auto c = f.add(10);
				f.advance(2000);
				f.expire();
				assertTrue(b->getPhase() == Phase::TimedOut && f.claim() == a && f.claim() == c);
			});
			registerTest("RelativeStart", "Compute each deadline relative to its own enqueue time", mandatory, [this]() {
				CSignalFixture f;
				auto a = f.add(10);
				f.advance(9999);
				auto b = f.add(10);
				f.advance(1);
				f.expire();
				assertTrue(a->getPhase() == Phase::TimedOut && b->getPhase() == Phase::InQueue);
			});
			registerTest("SkipExpiredHead", "A claim skips an expired message before the periodic scan", mandatory, [this]() {
				CSignalFixture f;
				auto a = f.add(1);
				auto b = f.add();
				f.advance(1000);
				assertTrue(f.claim() == b && a->getPhase() == Phase::TimedOut);
			});
			registerTest("PeekExpires", "A peek removes expired entries without consuming a live one", mandatory, [this]() {
				CSignalFixture f;
				f.add(1);
				auto b = f.add();
				f.advance(1000);
				assertTrue(f.claim(false) == b && b->getPhase() == Phase::InQueue && f.count("timeout") == 1);
			});
			registerTest("ActiveWork", "A reaction deadline does not limit processing duration", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(1);
				f.claim();
				f.advance(200000);
				f.expire();
				f.finish(msg);
				assertTrue(msg->getPhase() == Phase::Handled && !f.count("timeout"));
			});
			registerTest("NoLateSuccess", "A timeout cannot be overwritten by a late result", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(1);
				f.advance(1000);
				f.expire();
				f.finish(msg, "late");
				assertTrue(msg->getPhase() == Phase::TimedOut && msg->getResultDataJSON().empty() && !f.count("handled"));
			});
			registerTest("NoLateFailure", "A timeout cannot be converted to a failure", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(1);
				f.advance(1000);
				f.expire();
				f.fail(msg);
				assertTrue(msg->getPhase() == Phase::TimedOut && msg->getErrorMessage().empty() && !f.count("failed"));
			});
			registerTest("LateClaim", "A previously peeked signal cannot enter processing after its deadline", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(1);
				f.advance(1000);
				f.registry->changeSignalPhaseToInProcess(msg->getUUID(), f.now());
				assertTrue(msg->getPhase() == Phase::TimedOut && f.slot->queueIsEmpty());
			});
			registerTest("LateResult", "Enforce the deadline on a direct reply between timeout scans", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(2);
				f.advance(2001);
				f.finish(msg);
				assertTrue(msg->getPhase() == Phase::TimedOut && f.count("timeout") == 1);
			});
			registerTest("LateFailure", "Enforce the deadline when a queued message is failed without a claim", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(2);
				f.advance(2000);
				f.fail(msg);
				assertTrue(msg->getPhase() == Phase::TimedOut && !f.count("failed"));
			});
			registerTest("LongUptime", "A one hour deadline remains precise past 32-bit uptime", mandatory, [this]() {
				CSignalFixture f;
				f.advance(5000000000ULL);
				auto msg = f.add(3600000);
				f.advance(3599999999ULL);
				f.expire();
				assertTrue(msg->getPhase() == Phase::InQueue);
				f.advance(1);
				f.expire();
				assertTrue(msg->getPhase() == Phase::TimedOut);
			});
			registerTest("MissingTimeout", "A removed signal has no reaction timeout", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.registry->finalizeSignal(msg->getUUID());
				expectError(LIBMC_ERROR_SIGNALNOTFOUND, [&]() { f.registry->getReactionTimeout(msg->getUUID()); });
			});
			registerTest("TimeoutRecovery", "A new signal can fill and complete in a slot vacated by timeout", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.prepare("stop");
				trigger->TryTriggerWithTimeout(1);
				f.advance(1000);
				f.expire();
				auto retry = f.prepare("stop");
				retry->Trigger();
				f.receiver(*retry)->SignalHandled();
				assertTrue(retry->HasBeenHandled() && trigger->GetSignalPhase() == SDKPhase::TimedOut);
			});
		}
	};

	class CSignalArchiveTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "SignalArchive"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("CountOnce", "Count an automatically archived signal exactly once", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.claim();
				f.finish(msg);
				f.advance(50000);
				f.archive();
				assertTrue(f.count("archived") == 1 && !f.live(msg));
			});
			registerTest("NotBeforeRetention", "A handled signal remains readable until its retention interval ends", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.claim();
				f.advance(80000);
				f.finish(msg, "result");
				f.advance(49999);
				f.archive();
				assertTrue(f.live(msg) && f.registry->getResultDataJSON(msg->getUUID()) == "result");
				f.advance(1);
				f.archive();
				assertFalse(f.live(msg));
			});
			registerTest("ClearRetention", "Retention for a cleared message starts at clear time", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.advance(60000);
				f.slot->clearQueueInternal();
				f.archive();
				assertTrue(f.live(msg) && msg->getTerminalTimestamp() == f.now());
				f.advance(50000);
				f.archive();
				assertTrue(msg->getPhase() == Phase::Archived);
			});
			registerTest("TimeoutRetention", "A timeout stays observable for a full retention window", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(100);
				f.advance(100000);
				f.expire();
				f.archive();
				assertTrue(f.live(msg) && msg->getPhase() == Phase::TimedOut);
				f.advance(50000);
				f.archive();
				assertFalse(f.live(msg));
			});
			registerTest("DirectRetention", "Direct completion starts retention at reply time", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.advance(75000);
				f.finish(msg);
				f.archive();
				assertTrue(f.live(msg));
				f.advance(50000);
				f.archive();
				assertTrue(msg->getPhase() == Phase::Archived);
			});
			registerTest("FailureRetention", "Preserve a failed signal until its own deadline", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.advance(1000);
				f.fail(msg);
				f.advance(49999);
				f.archive();
				assertTrue(f.live(msg));
				f.advance(1);
				f.archive();
				assertTrue(!f.live(msg) && msg->getErrorMessage() == "jammed");
			});
			registerTest("KeepActive", "Never archive pending or in-process commands", mandatory, [this]() {
				CSignalFixture f;
				auto busy = f.add();
				f.claim();
				auto pending = f.add();
				f.advance(60000);
				f.archive();
				assertTrue(f.live(busy) && f.live(pending) && !f.count("archived"));
			});
			registerTest("ManualEligibility", "Reject explicit archival until the message reaches a terminal phase", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				assertFalse(f.slot->changeSignalPhaseToArchivedInternal(msg->getUUID(), f.now(), true));
				f.claim();
				assertFalse(f.slot->changeSignalPhaseToArchivedInternal(msg->getUUID(), f.now(), true));
				assertTrue(f.live(msg) && msg->getPhase() == Phase::InProcess);
			});
			registerTest("ManualOnce", "An explicit archive detaches the UUID and cannot be repeated", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				f.finish(msg);
				assertTrue(f.slot->changeSignalPhaseToArchivedInternal(msg->getUUID(), f.now(), true));
				assertFalse(f.slot->changeSignalPhaseToArchivedInternal(msg->getUUID(), f.now(), false));
				assertTrue(!f.live(msg) && f.count("archived") == 1);
			});
			registerTest("RequiredMissing", "Report a missing message for strict manual archival", mandatory, [this]() {
				CSignalFixture f;
				expectError(LIBMC_ERROR_SIGNALNOTFOUND, [&]() {
					f.slot->changeSignalPhaseToArchivedInternal(Utils::createUUID(), f.now(), true);
				});
			});
			registerTest("Staggered", "Only messages whose retention window has closed are archived", mandatory, [this]() {
				CSignalFixture f;
				auto a = f.add();
				auto b = f.add();
				f.finish(a);
				f.advance(40000);
				f.finish(b);
				f.advance(10000);
				f.archive();
				assertTrue(!f.live(a) && f.live(b));
				f.advance(40000);
				f.archive();
				assertTrue(!f.live(b) && f.count("archived") == 2);
			});
			registerTest("WriterPayload", "Forward the original parameters and completed result with routing metadata", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add(100, "input");
				f.finish(msg, "output");
				f.advance(50000);
				f.archive();
				CArchive writer;
				f.registry->writeMessagesToArchive(&writer);
				assertTrue(writer.entries.size() == 1);
				const auto& entry = writer.entries.front();
				assertTrue(entry.machine == "motor" && entry.signal == "move" && entry.uuid == msg->getUUID());
				assertTrue(entry.input == "input" && entry.result == "output" && entry.phase == Phase::Archived);
			});
			registerTest("WriterError", "Retain the failure message in the writer callback", mandatory, [this]() {
				CSignalFixture f;
				f.fail(f.add());
				f.advance(50000);
				f.archive();
				CArchive writer;
				f.registry->writeMessagesToArchive(&writer);
				assertTrue(writer.entries.size() == 1 && writer.entries.front().error == "jammed");
			});
			registerTest("DrainOnce", "Multiple sweeps and writer calls deliver every terminal signal once", mandatory, [this]() {
				CSignalFixture f;
				f.finish(f.add());
				f.fail(f.add());
				f.add();
				f.slot->clearQueueInternal();
				f.add(1);
				f.advance(1000);
				f.expire();
				f.advance(50000);
				CArchive writer;
				for (int i = 0; i < 2; ++i) {
					f.archive();
					f.registry->writeMessagesToArchive(&writer);
				}
				assertTrue(writer.entries.size() == 4 && f.count("archived") == 4);
			});
			registerTest("NullWriter", "A null writer explicitly discards pending archive entries", mandatory, [this]() {
				CSignalFixture f;
				f.finish(f.add());
				f.advance(50000);
				f.archive();
				f.registry->writeMessagesToArchive(nullptr);
				CArchive writer;
				f.registry->writeMessagesToArchive(&writer);
				assertTrue(writer.entries.empty());
			});
			registerTest("ReleaseOwnership", "Release the last owned message after the archive queue drains", mandatory, [this]() {
				CSignalFixture f;
				auto msg = f.add();
				std::weak_ptr<AMC::CStateSignalMessage> weak = msg;
				f.finish(msg);
				msg.reset();
				f.advance(50000);
				f.archive();
				assertFalse(weak.expired());
				f.registry->writeMessagesToArchive(nullptr);
				assertTrue(weak.expired());
			});
		}
	};

	class CSignalTriggerSDKTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "SignalTriggerSDK"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("RepeatTry", "Trying a submitted trigger returns false without another enqueue", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.send();
				assertFalse(trigger->TryTrigger());
				assertTrue(f.count("triggered") == 1);
			});
			registerTest("RepeatTimedTry", "An already submitted trigger cannot change its deadline on retry", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.send();
				assertFalse(trigger->TryTriggerWithTimeout(200));
				assertTrue(trigger->GetReactionTimeOut() == 100);
			});
			registerTest("Identity", "Expose the signal and receiving machine before submission", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.prepare();
				assertTrue(trigger->GetName() == "move" && trigger->GetStateMachine() == "motor");
				assertTrue(Utils::stringIsUUIDString(trigger->GetSignalUUID()));
			});
			registerTest("Preparation", "Preparation reserves no capacity and creates no registry entry", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.prepare();
				assertTrue(trigger->GetSignalPhase() == SDKPhase::InPreparation && trigger->CanTrigger());
				assertTrue(!f.registry->findSignalSlotOfMessage(trigger->GetSignalUUID()) && trigger->GetAvailableSignalQueueSlots() == 3);
			});
			registerTest("DefaultTimeout", "Carry the declared reaction timeout into the registry", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.prepare();
				assertTrue(trigger->GetReactionTimeOut() == 100);
				trigger->Trigger();
				assertTrue(f.registry->getReactionTimeout(trigger->GetSignalUUID()) == 100);
			});
			registerTest("MinimumTimeout", "Allow the one millisecond minimum", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.prepare();
				assertTrue(trigger->TryTriggerWithTimeout(1) && trigger->GetReactionTimeOut() == 1);
			});
			registerTest("MaximumTimeout", "Allow the one hour maximum", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.prepare();
				trigger->SetReactionTimeOut(3600000);
				trigger->Trigger();
				assertTrue(trigger->GetReactionTimeOut() == 3600000);
			});
			registerTest("ZeroTimeout", "Reject zero without modifying the prepared command", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.prepare();
				expectSDKError(LIBMCENV_ERROR_INVALIDREACTIONTIMEOUT, [&]() { trigger->SetReactionTimeOut(0); });
				assertTrue(trigger->GetReactionTimeOut() == 100 && trigger->CanTrigger());
			});
			registerTest("ExcessTimeout", "Reject a timeout above one hour without enqueueing", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.prepare();
				expectSDKError(LIBMCENV_ERROR_INVALIDREACTIONTIMEOUT, [&]() { trigger->TryTriggerWithTimeout(3600001); });
				assertTrue(f.slot->queueIsEmpty() && trigger->GetSignalPhase() == SDKPhase::InPreparation);
			});
			registerTest("FrozenTimeout", "A submitted message cannot be retimed", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.send();
				expectSDKError(LIBMCENV_ERROR_COULDNOTSETREACTIONTIMEOUT, [&]() { trigger->SetReactionTimeOut(1); });
				assertTrue(trigger->GetReactionTimeOut() == 100);
			});
			registerTest("StrictRetrigger", "The throwing API rejects a repeated submission with the SDK error", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.send();
				expectSDKError(LIBMCENV_ERROR_COULDNOTTRIGGERSIGNAL, [&]() { trigger->Trigger(); });
				assertFalse(trigger->CanTrigger());
			});
			registerTest("RetryFull", "Retry the same prepared command after capacity becomes available", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.prepare("stop");
				auto next = f.prepare("stop");
				trigger->Trigger();
				assertTrue(!next->CanTrigger() && !next->TryTrigger() && next->GetSignalPhase() == SDKPhase::InPreparation);
				f.receiver(*trigger)->SignalHandled();
				assertTrue(next->CanTrigger() && next->TryTrigger() && next->GetSignalPhase() == SDKPhase::InQueue);
			});
			registerTest("StrictFull", "A rejected strict trigger remains available to retry", mandatory, [this]() {
				CSignalFixture f;
				auto first = f.prepare("stop");
				first->Trigger();
				auto retry = f.prepare("stop");
				expectSDKError(LIBMCENV_ERROR_COULDNOTTRIGGERSIGNAL, [&]() { retry->Trigger(); });
				assertTrue(retry->GetSignalPhase() == SDKPhase::InPreparation);
			});
			registerTest("QueueMetrics", "Expose live free slots independently of total capacity", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.send();
				f.send();
				assertTrue(trigger->GetTotalSignalQueueSlots() == 3 && trigger->GetAvailableSignalQueueSlots() == 1);
				f.claim();
				assertTrue(trigger->GetAvailableSignalQueueSlots() == 2);
			});
			registerTest("PollBeforeSend", "An untriggered command cannot wait for a result", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.prepare();
				expectSDKError(LIBMCENV_ERROR_SIGNALHASNOTBEENTRIGGERED, [&]() { trigger->HasBeenHandled(); });
			});
			registerTest("PollPending", "A zero wait preserves a queued message and its deadline", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.send();
				assertFalse(trigger->WaitForHandling(0));
				assertTrue(trigger->GetSignalPhase() == SDKPhase::InQueue && trigger->GetReactionTimeOut() == 100);
			});
			registerTest("PollProcessing", "Being claimed is distinct from being handled", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.send();
				f.claim();
				assertTrue(trigger->GetSignalPhase() == SDKPhase::InProcess && !trigger->HasBeenHandled());
			});
			registerTest("PollCleared", "A cleared command completes the wait with Cleared status", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.send();
				f.slot->clearQueueInternal();
				assertTrue(trigger->WaitForHandling(0) && trigger->GetSignalPhase() == SDKPhase::Cleared);
			});
			registerTest("PollTimeout", "Reaction timeout is a terminal outcome for a waiting sender", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.send();
				f.advance(100000);
				f.expire();
				assertTrue(trigger->HasBeenHandled() && trigger->GetSignalPhase() == SDKPhase::TimedOut);
			});
			registerTest("ArchiveRetry", "A stale SDK handle cannot enqueue its UUID again after archive cleanup", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.send();
				f.receiver(*trigger)->SignalHandled();
				f.advance(50000);
				f.archive();
				assertTrue(!trigger->TryTrigger() && f.slot->queueIsEmpty() && f.count("triggered") == 1);
			});
			registerTest("IndependentHandles", "Two separately prepared commands keep their own timeout and ID", mandatory, [this]() {
				CSignalFixture f;
				auto a = f.prepare();
				auto b = f.prepare();
				a->TryTriggerWithTimeout(12);
				b->Trigger();
				assertTrue(a->GetSignalUUID() != b->GetSignalUUID() && a->GetReactionTimeOut() == 12 && b->GetReactionTimeOut() == 100);
			});
			registerTest("MissingDependencies", "Require the registry and global clock when preparing a trigger", mandatory, [this]() {
				CSignalFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { Trigger trigger(nullptr, "motor", "move", f.clock); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { Trigger trigger(f.registry, "motor", "move", nullptr); });
			});
		}
	};

	class CSignalHandlerSDKTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "SignalHandlerSDK"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("TypedResponse", "Send and return independent text values", mandatory, [this]() {
				CSignalFixture f;
				auto trigger = f.prepare();
				trigger->SetString("label", "request");
				trigger->Trigger();
				auto handler = f.receiver(*trigger);
				assertTrue(handler->GetString("label") == "request");
				handler->SetStringResult("label", "response");
				handler->SignalHandled();
				assertTrue(trigger->HasBeenHandled() && trigger->GetStringResult("label") == "response");
			});
			registerTest("ReceiverIdentity", "Mirror the signal identity at the receiver", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.send();
				auto h = f.receiver(*t);
				assertTrue(h->GetName() == t->GetName() && h->GetStateMachine() == "motor" && h->GetSignalUUID() == t->GetSignalUUID());
			});
			registerTest("EscapedText", "Preserve quotes, newlines and backslashes during serialization", mandatory, [this]() {
				CSignalFixture f;
				const std::string label = "valve \"A\"\nleft\\right";
				auto t = f.prepare();
				t->SetString("label", label);
				t->Trigger();
				assertTrue(f.receiver(*t)->GetString("label") == label);
			});
			registerTest("DoubleValues", "Exchange signed fractional inputs and outputs", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.prepare();
				t->SetDouble("distance", -1.375);
				t->Trigger();
				auto h = f.receiver(*t);
				assertTrue(h->GetDouble("distance") == -1.375);
				h->SetDoubleResult("distance", 0.125);
				h->SignalHandled();
				assertTrue(t->HasBeenHandled() && t->GetDoubleResult("distance") == 0.125);
			});
			registerTest("WideIntegers", "Keep signed values beyond the 32-bit range", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.prepare();
				t->SetInteger("steps", -5000000000LL);
				t->Trigger();
				auto h = f.receiver(*t);
				assertTrue(h->GetInteger("steps") == -5000000000LL);
				h->SetIntegerResult("steps", 5000000000LL);
				h->SignalHandled();
				assertTrue(t->HasBeenHandled() && t->GetIntegerResult("steps") == 5000000000LL);
			});
			registerTest("Booleans", "Send false and acknowledge true", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.prepare();
				t->SetBool("ready", false);
				t->Trigger();
				auto h = f.receiver(*t);
				assertFalse(h->GetBool("ready"));
				h->SetBoolResult("ready", true);
				h->SignalHandled();
				assertTrue(t->HasBeenHandled() && t->GetBoolResult("ready"));
			});
			registerTest("NormalizedJob", "Normalize UUIDs separately in each direction", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.prepare();
				t->SetUUID("job", "AAAAAAAA-AAAA-AAAA-AAAA-AAAAAAAAAAAA");
				t->Trigger();
				auto h = f.receiver(*t);
				assertTrue(h->GetUUID("job") == "aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa");
				h->SetUUIDResult("job", t->GetSignalUUID());
				h->SignalHandled();
				assertTrue(t->HasBeenHandled() && t->GetUUIDResult("job") == t->GetSignalUUID());
			});
			registerTest("Snapshot", "A sender change cannot mutate an already queued payload", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.prepare();
				t->SetInteger("steps", 7);
				t->Trigger();
				t->SetInteger("steps", 9);
				assertTrue(f.receiver(*t)->GetInteger("steps") == 7);
			});
			registerTest("Phases", "Both peers observe queue, processing and success in order", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.send();
				auto h = f.receiver(*t);
				assertTrue(h->GetSignalPhase() == SDKPhase::InQueue);
				h->SignalInProcess();
				assertTrue(h->GetSignalPhase() == SDKPhase::InProcess && t->GetSignalPhase() == SDKPhase::InProcess);
				h->SignalHandled();
				assertTrue(h->GetSignalPhase() == SDKPhase::Handled && t->GetSignalPhase() == SDKPhase::Handled);
			});
			registerTest("FailureResult", "A failed response carries typed diagnostic values", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.send();
				auto h = f.receiver(*t);
				h->SetStringResult("label", "limit");
				h->SetIntegerResult("steps", 3);
				h->SignalFailed("stopped");
				assertTrue(t->WaitForHandling(0) && h->GetSignalPhase() == SDKPhase::Failed && t->GetSignalPhase() == SDKPhase::Failed);
				assertTrue(t->GetStringResult("label") == "limit" && t->GetIntegerResult("steps") == 3);
			});
			registerTest("ClearedHandler", "A peeked handler observes a clear and cannot acknowledge it", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.send();
				auto h = f.receiver(*t);
				f.slot->clearQueueInternal();
				h->SignalHandled();
				assertTrue(h->GetSignalPhase() == SDKPhase::Cleared && !f.count("handled"));
			});
			registerTest("ExpiredHandler", "A receiver sees timeout even if it retained the pre-timeout handle", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.send();
				auto h = f.receiver(*t);
				f.advance(100000);
				f.expire();
				assertTrue(h->GetSignalPhase() == SDKPhase::TimedOut);
			});
			registerTest("ResultSnapshot", "Later edits to a handler cannot change published results", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.send();
				auto h = f.receiver(*t);
				h->SetIntegerResult("steps", 7);
				h->SignalHandled();
				h->SetIntegerResult("steps", 8);
				assertTrue(t->HasBeenHandled() && t->GetIntegerResult("steps") == 7);
			});
			registerTest("TwoHandlers", "A second handler cannot overwrite the first response", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.send();
				auto first = f.receiver(*t);
				auto second = f.receiver(*t);
				first->SetIntegerResult("steps", 4);
				first->SignalHandled();
				second->SignalFailed("late");
				assertTrue(t->HasBeenHandled() && t->GetIntegerResult("steps") == 4 && second->GetSignalPhase() == SDKPhase::Handled);
			});
			registerTest("UnknownReceiver", "Reject a handler without a matching UUID", mandatory, [this]() {
				CSignalFixture f;
				auto id = Utils::createUUID();
				expectSDKError(LIBMCENV_ERROR_SIGNALNOTFOUND, [&]() { Handler h(f.registry, id, f.clock); });
			});
			registerTest("MissingDependencies", "Require the registry and clock for UUID resolution", mandatory, [this]() {
				CSignalFixture f;
				auto id = Utils::createUUID();
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { Handler h(nullptr, id, f.clock); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { Handler h(f.registry, id, nullptr); });
			});
			registerTest("RepeatedWait", "Repeated reads of the same completed response are stable", mandatory, [this]() {
				CSignalFixture f;
				auto t = f.send();
				auto h = f.receiver(*t);
				h->SetStringResult("label", "done");
				h->SignalHandled();
				assertTrue(t->HasBeenHandled() && t->WaitForHandling(100) && t->GetStringResult("label") == "done");
			});
		}
	};

	class CSignalIntegrationTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "SignalIntegration"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("RoundTrip", "Exchange a command and result across two scripted machine instances", mandatory, [this]() {
				CMachinePair f;
				auto trigger = f.dispatch();
				f.step(f.station, [&](auto& env) {
					auto request = own(env.ClaimSignalFromQueue("move"));
					request->SetIntegerResult("steps", request->GetInteger("steps") + 1);
					request->SignalHandled();
				});
				assertTrue(trigger->WaitForHandling(0) && trigger->GetIntegerResult("steps") == 43);
			});
			registerTest("ForeignID", "A sender cannot retrieve a signal queued on another machine", mandatory, [this]() {
				CMachinePair f;
				auto trigger = f.dispatch();
				f.step(f.sender, [&](auto& env) {
					std::unique_ptr<LibMCEnv::Impl::ISignalHandler> request(env.GetUnhandledSignalByUUID(trigger->GetSignalUUID(), false));
					assertTrue(!request);
				});
				assertTrue(trigger->GetSignalPhase() == SDKPhase::InQueue);
			});
			registerTest("AbsentID", "Optional lookup of an unknown UUID returns no signal", mandatory, [this]() {
				CMachinePair f;
				f.step(f.station, [&](auto& env) {
					std::unique_ptr<LibMCEnv::Impl::ISignalHandler> request(env.GetUnhandledSignalByUUID(Utils::createUUID(), false));
					assertTrue(!request);
				});
			});
			registerTest("TwoWay", "The station can send a separate acknowledgement back to its controller", mandatory, [this]() {
				CMachinePair f;
				auto t = f.dispatch();
				f.step(f.station, [&](auto& env) {
					own(env.ClaimSignalFromQueue("move"))->SignalHandled();
					own(env.PrepareSignal("controller", "ack"))->Trigger();
				});
				f.step(f.sender, [&](auto& env) {
					assertTrue(t->HasBeenHandled());
					own(env.ClaimSignalFromQueue("ack"))->SignalHandled();
				});
			});
			registerTest("Failure", "Report a rejected movement and its partial progress to the sender", mandatory, [this]() {
				CMachinePair f;
				auto t = f.dispatch();
				f.step(f.station, [&](auto& env) {
					auto request = own(env.ClaimSignalFromQueue("move"));
					request->SetIntegerResult("steps", 5);
					request->SignalFailed("stalled");
				});
				assertTrue(t->HasBeenHandled() && t->GetSignalPhase() == SDKPhase::Failed && t->GetIntegerResult("steps") == 5);
			});
			registerTest("StoredWork", "Resume a stored command on a later state callback after its reaction deadline", mandatory, [this]() {
				CMachinePair f;
				auto t = f.dispatch();
				f.step(f.station, [&](auto& env) {
					auto request = own(env.ClaimSignalFromQueue("move"));
					env.StoreSignal("pending", request.get());
				});
				f.advance(150000);
				f.expire();
				f.step(f.station, [&](auto& env) {
					auto request = own(env.RetrieveSignal("pending"));
					assertTrue(request->GetSignalUUID() == t->GetSignalUUID());
					request->SignalHandled();
					env.ClearStoredValue("pending");
				});
				assertTrue(t->GetSignalPhase() == SDKPhase::Handled);
			});
			registerTest("Replacement", "Storing a second request replaces the saved UUID without completing the first", mandatory, [this]() {
				CMachinePair f;
				auto a = f.dispatch();
				auto b = f.dispatch();
				f.step(f.station, [&](auto& env) {
					for (int i = 0; i < 2; ++i) {
						auto request = own(env.ClaimSignalFromQueue("move"));
						env.StoreSignal("pending", request.get());
					}
					own(env.RetrieveSignal("pending"))->SignalHandled();
				});
				assertTrue(a->GetSignalPhase() == SDKPhase::InProcess && b->GetSignalPhase() == SDKPhase::Handled);
			});
			registerTest("SelectiveReply", "Reply by UUID to a later command without changing the queue head", mandatory, [this]() {
				CMachinePair f;
				auto a = f.dispatch(1);
				auto b = f.dispatch(2);
				f.step(f.station, [&](auto& env) {
					own(env.GetUnhandledSignalByUUID(b->GetSignalUUID(), true))->SignalHandled();
					assertTrue(own(env.GetUnhandledSignal("move"))->GetInteger("steps") == 1);
				});
				assertTrue(a->GetSignalPhase() == SDKPhase::InQueue && b->HasBeenHandled());
			});
			registerTest("ExpiredLookup", "UUID lookups enforce reaction timeouts before the background scan", mandatory, [this]() {
				CMachinePair f;
				auto t = f.dispatch();
				f.advance(100000);
				f.step(f.station, [&](auto& env) {
					std::unique_ptr<LibMCEnv::Impl::ISignalHandler> request(env.GetUnhandledSignalByUUID(t->GetSignalUUID(), false));
					assertTrue(!request);
				});
				assertTrue(t->GetSignalPhase() == SDKPhase::TimedOut);
			});
			registerTest("WaitAndClaim", "Waiting peeks and explicit processing removes the signal from the queue", mandatory, [this]() {
				CMachinePair f;
				auto t = f.dispatch();
				f.step(f.station, [&](auto& env) {
					LibMCEnv::Impl::ISignalHandler* raw = nullptr;
					assertTrue(env.WaitForSignal("move", 0, raw));
					auto request = own(raw);
					assertTrue(env.QueueHasSignal("move"));
					request->SignalInProcess();
					assertTrue(env.SignalQueueIsEmpty("move"));
					request->SignalHandled();
				});
				assertTrue(t->HasBeenHandled());
			});
			registerTest("CancelPending", "Clear pending commands without disrupting an active movement", mandatory, [this]() {
				CMachinePair f;
				auto a = f.dispatch();
				auto b = f.dispatch();
				f.step(f.station, [&](auto& env) {
					auto active = own(env.ClaimSignalFromQueue("move"));
					env.ClearAllUnhandledSignals();
					active->SignalHandled();
				});
				assertTrue(a->GetSignalPhase() == SDKPhase::Handled && b->GetSignalPhase() == SDKPhase::Cleared);
			});
			registerTest("RecoverTimeout", "Process the next movement after skipping a stale command", mandatory, [this]() {
				CMachinePair f;
				auto a = f.dispatch(1);
				f.advance(100001);
				auto b = f.dispatch(2);
				f.step(f.station, [&](auto& env) {
					auto request = own(env.ClaimSignalFromQueue("move"));
					assertTrue(request->GetInteger("steps") == 2);
					request->SignalHandled();
				});
				assertTrue(a->GetSignalPhase() == SDKPhase::TimedOut && b->GetSignalPhase() == SDKPhase::Handled);
			});
			registerTest("ArchiveLookup", "An archived command cannot be retrieved by the station", mandatory, [this]() {
				CMachinePair f;
				auto t = f.dispatch();
				f.step(f.station, [&](auto& env) { own(env.ClaimSignalFromQueue("move"))->SignalHandled(); });
				f.advance(50000);
				f.archive();
				f.step(f.station, [&](auto& env) {
					expectSDKError(LIBMCENV_ERROR_SIGNALUUIDNOTACTIVE, [&]() { own(env.GetUnhandledSignalByUUID(t->GetSignalUUID(), true)); });
				});
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerSignalLifecycleTests()
{
	registerTestGroup(std::make_shared<CSignalLifecycleTests>());
	registerTestGroup(std::make_shared<CSignalQueueTests>());
	registerTestGroup(std::make_shared<CSignalTimeoutTests>());
	registerTestGroup(std::make_shared<CSignalArchiveTests>());
	registerTestGroup(std::make_shared<CSignalTriggerSDKTests>());
	registerTestGroup(std::make_shared<CSignalHandlerSDKTests>());
	registerTestGroup(std::make_shared<CSignalIntegrationTests>());
}
