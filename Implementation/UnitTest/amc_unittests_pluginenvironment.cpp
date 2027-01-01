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
#include "amc_accesscontrol.hpp"
#include "amc_alerthandler.hpp"
#include "amc_logger_multi.hpp"
#include "amc_operationsequencehandler.hpp"
#include "amc_statesignalhandler.hpp"
#include "amc_ui_handler.hpp"
#include "amc_ui_clientaction.hpp"
#include "amc_jsonwriter.hpp"
#include "common_importstream_native.hpp"

namespace AMCUnitTest {

	namespace {
		struct CPluginFixture : CEnvironmentFixture {
			AMC::PAPIAuth auth = std::make_shared<AMC::CAPIAuth>(Utils::createUUID(), std::string(64, 'a'), user, true, nullptr);
			LibMCEnv::Impl::CUIEnvironment ui{system()->uiHandler(), Utils::createUUID(), "home.controls.run", auth, ""};

			CPluginFixture()
			{
				system()->stateMachineData()->registerParameterHandler("main", parameters, clock);
			}

			void addJob()
			{
				auto group = parameters->addGroup("job", "Job");
				group->setJournal(nullptr, "main");
				group->addNewIntParameter("layer", "Current layer", 5);
				group->addNewDoubleParameter("speed", "Speed", 1.25, 0.001);
				group->addNewBoolParameter("ready", "Ready", true);
				group->addNewStringParameter("part", "Part", "rotor");
				group->addNewUUIDParameter("id", "ID", user->getUUID());
			}

			void addSignals()
			{
				auto queue = system()->stateSignalHandler()->registerInstance("main");
				queue->addSignalDefinition("move", {{"target", "int", true}}, {{"position", "int", false}}, 60000, 30000, 3, nullptr);
				queue->addSignalDefinition("stop", {}, {}, 60000, 30000, 1, nullptr);
			}

			std::unique_ptr<LibMCEnv::Impl::ISignalTrigger> move(int64_t target)
			{
				auto signal = own(ui.PrepareSignal("main", "move"));
				signal->SetInteger("target", target);
				signal->Trigger();
				return signal;
			}

			void addAlert()
			{
				system()->alertHandler()->addDefinition("overheat", LibMCData::eAlertLevel::Warning,
					AMC::CLanguageString("alerts.overheat", "Overheat"), true);
			}

			AMC::PResourcePackage resources()
			{
				AMCCommon::CImportStream_Native stream(AMC_TEST_RECIPE_PACKAGE);
				auto package = AMC::CResourcePackage::makeFromStream(&stream, "recipes", "http://schemas.autodesk.com/amc/resourcepackage/2020/07");
				system()->uiHandler()->setCoreResourcePackage(package);
				return package;
			}
		};

		class CPluginEnvironmentTests : public CEnvironmentChecks {
			template<class F>
			void check(const std::string& name, const std::string& description, F action)
			{
				registerTest(name, description, eUnitTestCategory::utMandatoryPass, [action]() {
					CPluginFixture f;
					action(f);
				});
			}

			void machines()
			{
				check("MachineState", "Read a peer transition from the UI and state environment", [this](CPluginFixture& f) {
					auto data = f.system()->stateMachineData();
					data->setInstanceStateName("station", "heating");
					assertTrue(f.state.GetMachineState("station") == "heating");
					data->setInstanceStateName("station", "ready");
					assertTrue(f.ui.GetMachineState("station") == "ready" && f.state.GetMachineState("missing").empty());
				});
				check("MachineValues", "Read all five typed machine values and observe a live change", [this](CPluginFixture& f) {
					f.addJob();
					assertTrue(f.ui.GetMachineParameter("main", "job", "part") == "rotor");
					assertTrue(f.ui.GetMachineParameterAsUUID("main", "job", "id") == f.user->getUUID());
					assertTrue(f.ui.GetMachineParameterAsDouble("main", "job", "speed") == 1.25);
					assertTrue(f.ui.GetMachineParameterAsBool("main", "job", "ready"));
					f.state.SetIntegerParameter("job", "layer", 12);
					assertTrue(f.ui.GetMachineParameterAsInteger("main", "job", "layer") == 12);
				});
				check("MachineMetadata", "Expose the same parameter catalog to both plugin interfaces", [this](CPluginFixture& f) {
					f.addJob();
					assertTrue(f.ui.GetMachineParameterGroupParameterCount("main", "job") == 5);
					assertTrue(f.ui.GetMachineParameterGroupParameterType("main", "job", "layer") == LibMCEnv::eParameterDataType::Integer);
					assertTrue(f.state.GetParameterGroupParameterDescription("job", 0) == "Current layer");
					for (uint32_t i = 0; i < 5; ++i) {
						assertTrue(f.ui.GetMachineParameterGroupParameterName("main", "job", i) == f.state.GetParameterGroupParameterName("job", i));
						assertTrue(f.ui.GetMachineParameterGroupParameterDescription("main", "job", i) == f.state.GetParameterGroupParameterDescription("job", i));
					}
				});
				check("MetadataBounds", "Reject invalid parameter positions in state and UI code", [this](CPluginFixture& f) {
					f.addJob();
					expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.state.GetParameterGroupParameterName("job", 5); });
					expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.state.GetParameterGroupParameterDescription("job", 5); });
					expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.ui.GetMachineParameterGroupParameterName("main", "job", 5); });
					expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.ui.GetMachineParameterGroupParameterDescription("main", "job", 5); });
				});
				check("MissingMachine", "Do not read another instance when the requested owner is absent", [this](CPluginFixture& f) {
					f.addJob();
					expectError(LIBMC_ERROR_STATEMACHINENOTFOUND, [&]() { f.ui.GetMachineParameter("peer", "job", "part"); });
				});
				check("MissingGroup", "Report missing groups before inspecting metadata", [this](CPluginFixture& f) {
					expectSDKError(LIBMCENV_ERROR_PARAMETERGROUPNOTFOUND, [&]() { f.state.GetParameterGroupParameterName("x", 0); });
					expectSDKError(LIBMCENV_ERROR_PARAMETERGROUPNOTFOUND, [&]() { f.state.GetParameterGroupParameterDescription("x", 0); });
					expectSDKError(LIBMCENV_ERROR_PARAMETERGROUPNOTFOUND, [&]() { f.state.GetParameterGroupParameterType("x", "layer"); });
				});
				check("FormulaBinding", "Resolve references again after the machine changes", [this](CPluginFixture& f) {
					f.addJob();
					auto formula = own(f.ui.CreateFormula("main.job.layer * 2"));
					assertTrue(formula->GetReferenceCount() == 1 && formula->EvaluateAsInteger() == 10);
					f.state.SetIntegerParameter("job", "layer", 7);
					assertTrue(formula->EvaluateAsInteger() == 14 && f.state.EvaluateFormulaAsInteger("main.job.layer * 2") == 14);
					assertTrue(f.ui.EvaluateFormulaAsBool("main.job.ready") && f.state.EvaluateFormulaAsBool("main.job.ready"));
				});
				check("FormulaTypes", "Agree on numeric and text results across state and UI code", [this](CPluginFixture& f) {
					f.addJob();
					auto formula = own(f.state.CreateFormula("main.job.speed * 2"));
					assertTrue(formula->EvaluateAsDouble() == 2.5 && f.ui.EvaluateFormulaAsDouble(formula->GetFormula()) == 2.5);
					assertTrue(f.state.EvaluateFormulaAsDouble("main.job.speed") == 1.25);
					assertTrue(f.ui.EvaluateFormulaAsInteger("main.job.layer") == 5);
					assertTrue(f.ui.EvaluateFormula("main.job.part") == "rotor" && f.state.EvaluateFormula("main.job.part") == "rotor");
				});
				check("StateTiming", "Expose monotonic durations and consistent state start units", [this](CPluginFixture& f) {
					auto& state = f.state;
					assertTrue(state.GetEndTimeOfPreviousStateInMicroseconds() == 0 && state.GetEndTimeOfPreviousStateInMilliseconds() == 0);
					assertTrue(state.GetStartTimeOfStateInMilliseconds() == state.GetStartTimeOfStateInMicroseconds() / 1000);
					auto elapsed = state.GetElapsedTimeInStateInMicroseconds();
					assertTrue(state.GetElapsedTimeInStateInMilliseconds() >= elapsed / 1000);
					assertTrue(state.GetGlobalTimerInMicroseconds() >= state.GetStartTimeOfStateInMicroseconds());
				});
				check("OperationAccess", "Only state plugins may register operation types", [this](CPluginFixture& f) {
					auto registry = f.system()->operationSequenceHandler()->createRegistry("main");
					registry->registerState("move", {});
					auto setup = own(f.state.GetOperationSequenceHandler());
					own(setup->RegisterOperationType("travel", "move"));
					auto reader = own(f.ui.GetOperationSequenceHandler("main"));
					assertTrue(reader->HasOperationType("travel"));
					expectSDKError(LIBMCENV_ERROR_OPERATIONTYPEREGISTRATIONNOTALLOWED, [&]() { own(reader->RegisterOperationType("extra", "move")); });
				});
				check("ExecutionLookup", "Distinguish a missing execution from no dispatched operation", [this](CPluginFixture& f) {
					f.system()->operationSequenceHandler()->createRegistry("main");
					assertFalse(f.state.HasDispatchedOperation());
					assertTrue(!f.state.FindOperationSequenceExecution("absent", false));
					expectSDKError(LIBMCENV_ERROR_OPERATIONSEQUENCEEXECUTIONNOTFOUND, [&]() { own(f.state.FindOperationSequenceExecution("absent", true)); });
					expectSDKError(LIBMCENV_ERROR_NOOPERATIONDISPATCHED, [&]() { own(f.state.GetDispatchedOperation()); });
				});
			}

			void signals()
			{
				check("SignalRoundTrip", "Deliver a UI request to a state and return a typed result", [this](CPluginFixture& f) {
					f.addSignals();
					auto move = f.move(17);
					assertTrue(f.state.QueueHasSignal("move") && !f.state.SignalQueueIsEmpty("move"));
					auto request = own(f.state.ClaimSignalFromQueue("move"));
					assertTrue(request->GetSignalUUID() == move->GetSignalUUID() && request->GetInteger("target") == 17);
					request->SetIntegerResult("position", 17);
					request->SignalHandled();
					assertTrue(move->WaitForHandling(0) && move->GetIntegerResult("position") == 17 && f.state.SignalQueueIsEmpty("move"));
				});
				check("SignalStore", "Resume a claimed signal across state callbacks using the stored UUID", [this](CPluginFixture& f) {
					f.addSignals();
					auto move = f.move(4);
					auto request = own(f.state.GetUnhandledSignal("move"));
					f.state.StoreSignal("pending", request.get());
					request.reset();
					auto stored = own(f.state.RetrieveSignal("pending"));
					assertTrue(stored->GetSignalUUID() == move->GetSignalUUID() && stored->GetInteger("target") == 4);
					stored->SignalFailed("stopped");
					f.state.ClearStoredValue("pending");
					assertTrue(move->GetSignalPhase() == LibMCEnv::eSignalPhase::Failed);
				});
				check("SignalByUUID", "Look up only queued requests by ID", [this](CPluginFixture& f) {
					f.addSignals();
					auto move = f.move(9);
					auto id = move->GetSignalUUID();
					assertTrue(own(f.state.GetUnhandledSignalByUUID(id, true))->GetSignalUUID() == id);
					auto request = own(f.state.ClaimSignalFromQueue("move"));
					assertTrue(!f.state.GetUnhandledSignalByUUID(id, false));
					expectSDKError(LIBMCENV_ERROR_SIGNALUUIDNOTACTIVE, [&]() { own(f.state.GetUnhandledSignalByUUID(id, true)); });
					request->SignalHandled();
				});
				check("SignalWait", "A zero timeout polls once and still accepts a ready request", [this](CPluginFixture& f) {
					f.addSignals();
					LibMCEnv::Impl::ISignalHandler* request = nullptr;
					assertFalse(f.state.WaitForSignal("stop", 0, request));
					auto stop = own(f.state.PrepareSignal("main", "stop"));
					stop->Trigger();
					assertTrue(f.state.WaitForSignal("stop", 0, request));
					own(request)->SignalHandled();
					assertTrue(stop->WaitForHandling(0));
				});
				check("SignalClear", "Clear a selected signal type before draining the rest", [this](CPluginFixture& f) {
					f.addSignals();
					auto first = f.move(2);
					auto second = f.move(3);
					auto stop = own(f.ui.PrepareSignal("main", "stop"));
					stop->Trigger();
					f.state.ClearUnhandledSignalsOfType("move");
					assertTrue(first->GetSignalPhase() == LibMCEnv::eSignalPhase::Cleared && second->GetSignalPhase() == LibMCEnv::eSignalPhase::Cleared);
					assertTrue(f.state.QueueHasSignal("stop"));
					f.state.ClearAllUnhandledSignals();
					assertTrue(stop->GetSignalPhase() == LibMCEnv::eSignalPhase::Cleared && !f.state.GetUnhandledSignal("stop"));
				});
				check("SignalErrors", "Reject undeclared signals and null handlers", [this](CPluginFixture& f) {
					f.addSignals();
					expectSDKError(LIBMCENV_ERROR_COULDNOTFINDSIGNALDEFINITON, [&]() { own(f.state.PrepareSignal("main", "missing")); });
					expectSDKError(LIBMCENV_ERROR_COULDNOTFINDSIGNALDEFINITON, [&]() { own(f.ui.PrepareSignal("main", "missing")); });
					expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.state.StoreSignal("invalid", nullptr); });
				});
			}

			void accessAndAlerts()
			{
				check("RolePermissions", "Match persisted login and current UI role decisions", [this](CPluginFixture& f) {
					auto access = f.system()->accessControl();
					AMC::CLanguageString title("controls.run", "Run");
					auto role = access->addRole("operator", title, title);
					role->addPermission(access->addPermission("run", title, title));
					access->addPermission("admin", title, title);
					assertTrue(f.ui.GetCurrentUserRole() == "operator" && f.ui.GetCurrentUserLanguage() == f.user->getLanguageIdentifier());
					assertTrue(f.state.CheckUserPermission("tester", "run") && f.ui.CheckPermission("run"));
					assertFalse(f.state.CheckUserPermission("tester", "admin") || f.ui.CheckPermission("admin"));
				});
				check("PermissionInputs", "Validate login and permission identifiers before lookup", [this](CPluginFixture& f) {
					expectSDKError(LIBMCENV_ERROR_EMPTYUSERLOGIN, [&]() { f.state.CheckUserPermission("", "run"); });
					expectSDKError(LIBMCENV_ERROR_INVALIDUSERLOGIN, [&]() { f.state.CheckUserPermission("bad user", "run"); });
					expectSDKError(LIBMCENV_ERROR_EMPTYPERMISSIONIDENTIFIER, [&]() { f.state.CheckUserPermission("tester", ""); });
					expectSDKError(LIBMCENV_ERROR_INVALIDPERMISSIONIDENTIFIER, [&]() { f.state.CheckUserPermission("tester", "bad permission"); });
				});
				check("AlertVisibility", "Read a state alert with its original context from UI code", [this](CPluginFixture& f) {
					f.addAlert();
					auto alert = own(f.state.CreateAlert("overheat", "axis 1", true));
					auto id = alert->GetUUID();
					assertTrue(f.state.AlertExists(id) && f.ui.AlertExists(id) && f.ui.HasAlertOfType("overheat", true));
					auto view = own(f.ui.FindAlert(id));
					assertTrue(view->IsActive() && view->GetIdentifier() == "overheat" && view->GetReadableContextInformation() == "axis 1");
					assertTrue(view->GetAlertLevel() == LibMCEnv::eAlertLevel::Warning && view->NeedsAcknowledgement());
				});
				check("AlertAcknowledgement", "Persist the logged-in user and comment on acknowledgement", [this](CPluginFixture& f) {
					f.addAlert();
					auto alert = own(f.ui.CreateAlert("overheat", "test", true));
					assertFalse(alert->HasBeenAcknowledged());
					alert->AcknowledgeAlertForCurrentUser("inspected");
					auto state = own(f.state.FindAlert(alert->GetUUID()));
					assertTrue(state->HasBeenAcknowledged());
					std::string user, comment, time;
					state->GetAcknowledgementInformation(user, comment, time);
					assertTrue(user == f.user->getUUID() && comment == "inspected" && !time.empty());
					assertTrue(own(state->GetAcknowledgementTime())->ToUnixTimestamp() > 0);
				});
				check("AlertUserContext", "Require an explicit user UUID outside a UI session", [this](CPluginFixture& f) {
					f.addAlert();
					auto alert = own(f.state.CreateAlert("overheat", "", false));
					expectSDKError(LIBMCENV_ERROR_ALERTHASNOUSERCONTEXT, [&]() { alert->AcknowledgeAlertForCurrentUser("test"); });
					alert->AcknowledgeForUser(f.user->getUUID(), "manual");
					assertTrue(own(f.ui.FindAlert(alert->GetUUID()))->HasBeenAcknowledged());
				});
				check("AlertHistory", "Keep inactive alerts discoverable through the history filters", [this](CPluginFixture& f) {
					f.addAlert();
					auto alert = own(f.ui.CreateAlert("overheat", "test", false));
					auto current = own(f.state.RetrieveAlertsByType("overheat", true));
					assertTrue(current->Count() == 1 && current->MoveNext());
					assertTrue(own(current->GetCurrentAlert())->GetUUID() == alert->GetUUID());
					alert->DeactivateAlert();
					assertFalse(f.state.HasAlertOfType("overheat", true) || f.ui.HasAlertOfType("overheat", true));
					assertTrue(f.state.HasAlertOfType("overheat", false) && f.ui.HasAlertOfType("overheat", false));
					assertTrue(own(f.ui.RetrieveAlertsByType("overheat", false))->Count() == 1);
					assertTrue(own(f.state.RetrieveAlerts(false))->Count() == 1 && own(f.ui.RetrieveAlerts(true))->Count() == 0);
				});
				check("AlertMissing", "Differentiate absent alerts from malformed identifiers", [this](CPluginFixture& f) {
					auto id = Utils::createUUID();
					assertFalse(f.ui.AlertExists(id) || f.state.AlertExists(id));
					expectSDKError(LIBMCENV_ERROR_ALERTNOTFOUND, [&]() { own(f.ui.FindAlert(id)); });
					expectSDKError(LIBMCENV_ERROR_ALERTNOTFOUND, [&]() { own(f.state.FindAlert(id)); });
					expectSDKError(LIBMCENV_ERROR_EMPTYALERTIDENTIFIER, [&]() { own(f.ui.CreateAlert("", "", false)); });
					expectSDKError(LIBMCENV_ERROR_INVALIDALERTIDENTIFIER, [&]() { own(f.state.CreateAlert("bad name", "", false)); });
				});
				check("LogRouting", "Preserve the origin and severity of state, UI and driver messages", [this](CPluginFixture& f) {
					auto driver = makeDriver(f);
					auto logger = f.system()->getLoggerInstance();
					auto first = logger->getLogMessageHeadID();
					auto write = [](auto& owner) {
						owner.LogMessage("message");
						owner.LogWarning("warning");
						owner.LogInfo("info");
					};
					write(f.state);
					write(f.ui);
					write(*driver);
					std::vector<AMC::CLoggerEntry> entries;
					logger->retrieveLogMessages(entries, first, logger->getLogMessageHeadID(), AMC::eLogLevel::Unknown);
					std::map<std::string, AMC::eLogLevel> levels = {{"message", AMC::eLogLevel::Message}, {"warning", AMC::eLogLevel::Warning}, {"info", AMC::eLogLevel::Info}};
					std::set<std::pair<std::string, std::string>> seen;
					for (auto& entry : entries) {
						assertTrue(entry.getlogLevel() == levels.at(entry.getMessage()));
						seen.emplace(entry.getSubSystem(), entry.getMessage());
					}
					for (const auto& source : {"main", "ui", "drive"})
						for (auto& level : levels)
							assertTrue(seen.count({source, level.first}) == 1);
				});
				registerTest("JournalCatalog", "Share journal names, parameter types and resolution between environments", eUnitTestCategory::utMandatoryPass, [this]() {
					// Register variables during setup, before ParseConfiguration starts recording.
					CSystemFixture f;
					auto parameters = std::make_shared<AMC::CParameterHandler>("main", f.clock, f.system->stateMachineData()->getFrontendChangeCounter());
					LibMCEnv::Impl::CStateEnvironment machine(f.system, parameters, "main", f.clock->getStartTimeStampInMicrosecondsSince1970(), "idle");
					auto auth = std::make_shared<AMC::CAPIAuth>(Utils::createUUID(), std::string(64, 'a'), AMC::CUserInformation::makeEmpty(), true, nullptr);
					LibMCEnv::Impl::CUIEnvironment frontend(f.system->uiHandler(), "", "", auth, "");
					auto state = own(machine.GetCurrentJournal());
					auto count = state->GetVariableCount();
					f.journal->registerDoubleValue("main.job.speed", 1.5, 0.001);
					auto ui = own(frontend.GetCurrentJournal());
					assertTrue(ui->GetVariableCount() == count + 1 && state->GetVariableCount() == count + 1);
					std::string name;
					double units;
					LibMCEnv::eParameterDataType type;
					ui->GetVariableInformation(count, name, type, units);
					assertTrue(name == "main.job.speed" && type == LibMCEnv::eParameterDataType::Double && units == 0.001);
					assertTrue(own(state->RetrieveJournalVariable(name))->GetVariableName() == name);
				});
			}

			void buildsAndResources()
			{
				check("BuildVisibility", "Expose the same uploaded 3MF through all three environments", [this](CPluginFixture& f) {
					auto job = f.build();
					auto driver = makeDriver(f);
					auto id = job->GetBuildUUID();
					assertTrue(f.ui.HasBuildJob(id) && driver->HasBuildJob(id));
					auto uiJob = own(f.ui.GetBuildJob(id));
					auto driverJob = own(driver->GetBuildJob(id));
					assertTrue(uiJob->GetStorageUUID() == job->GetStorageUUID() && driverJob->GetStorageSHA256() == job->GetStorageSHA256());
				});
				check("RecentJobs", "List a validated job and enforce a positive result limit", [this](CPluginFixture& f) {
					expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(f.ui.GetRecentBuildJobs(0)); });
					auto job = f.build();
					auto jobs = own(f.ui.GetRecentBuildJobs(1));
					assertTrue(jobs->Count() == 1 && jobs->MoveNext());
					assertTrue(own(jobs->GetCurrentBuild())->GetBuildUUID() == job->GetBuildUUID() && !jobs->MoveNext());
				});
				check("ExecutionVisibility", "Read running and completed execution state across owners", [this](CPluginFixture& f) {
					auto driver = makeDriver(f);
					auto job = f.build();
					auto run = own(job->StartExecution("trial", f.user->getUUID()));
					auto id = run->GetUUID();
					assertTrue(f.ui.HasBuildExecution(id) && driver->HasBuildExecution(id));
					assertTrue(own(driver->GetBuildExecution(id))->IsInProcess());
					run->SetStatusToFinished();
					assertTrue(own(f.ui.GetBuildExecution(id))->IsFinished() && own(driver->GetBuildExecution(id))->IsFinished());
				});
				check("AbsentBuild", "Do not create a job or execution by checking a missing UUID", [this](CPluginFixture& f) {
					auto driver = makeDriver(f);
					auto id = Utils::createUUID();
					assertFalse(f.state.HasBuildJob(id) || f.ui.HasBuildJob(id) || driver->HasBuildJob(id));
					assertFalse(f.state.HasBuildExecution(id) || f.ui.HasBuildExecution(id) || driver->HasBuildExecution(id));
				});
				check("ResourceData", "Read identical package bytes and UTF-8 strings from UI and state code", [this](CPluginFixture& f) {
					auto package = f.resources();
					auto expected = package->readEntryUTF8String("route");
					assertTrue(f.state.HasResourceData("route") && f.ui.HasResourceData("route"));
					assertFalse(f.ui.HasResourceData("missing") || f.state.HasResourceData("missing"));
					auto read = [&](auto& owner) {
						uint64_t size = 0;
						owner.LoadResourceData("route", 0, &size, nullptr);
						assertTrue(size == expected.size() && owner.LoadResourceString("route") == expected);
						Bytes bytes(size);
						owner.LoadResourceData("route", size, nullptr, bytes.data());
						assertTrue(std::string(bytes.begin(), bytes.end()) == expected);
					};
					read(f.state);
					read(f.ui);
				});
				check("ResourceBounds", "Reject short buffers without overwriting the caller byte", [this](CPluginFixture& f) {
					f.resources();
					uint8_t sentinel = 42;
					expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { f.state.LoadResourceData("route", 1, nullptr, &sentinel); });
					expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { f.ui.LoadResourceData("route", 1, nullptr, &sentinel); });
					assertTrue(sentinel == 42);
				});
				check("DriverResources", "Keep driver resource and machine resource namespaces separate", [this](CPluginFixture& f) {
					auto package = f.resources();
					auto driver = makeDriver(f, package);
					assertTrue(driver->DriverHasResourceData("route") && !driver->MachineHasResourceData("route"));
					uint64_t size = 0;
					driver->RetrieveDriverResourceData("route", 0, &size, nullptr);
					assertTrue(size == package->findEntryByName("route", true)->getSize());
					Bytes bytes(size);
					driver->RetrieveDriverData("route", size, nullptr, bytes.data());
					assertTrue(std::string(bytes.begin(), bytes.end()) == f.state.LoadResourceString("route"));
					expectSDKError(LIBMCENV_ERROR_RESOURCEENTRYNOTFOUND, [&]() { driver->RetrieveMachineResourceData("route", 0, &size, nullptr); });
				});
				check("MachineResources", "Support machine package reads through the driver environment", [this](CPluginFixture& f) {
					auto package = f.resources();
					auto driver = makeDriver(f, AMC::CResourcePackage::makeEmpty("driver"), package);
					assertTrue(driver->MachineHasResourceData("route") && !driver->DriverHasResourceData("route"));
					uint64_t size = 0;
					driver->RetrieveMachineResourceData("route", 0, &size, nullptr);
					Bytes bytes(size);
					driver->RetrieveMachineResourceData("route", size, nullptr, bytes.data());
					assertTrue(std::string(bytes.begin(), bytes.end()) == f.ui.LoadResourceString("route"));
					expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { driver->RetrieveMachineResourceData("route", 1, nullptr, bytes.data()); });
				});
				check("DriverRegistration", "Enforce the registration window for every driver parameter type", [this](CPluginFixture& f) {
					auto driver = makeDriver(f);
					driver->setIsInitializing(true);
					driver->RegisterDoubleParameter("speed", "Speed", 0.5);
					driver->setIsInitializing(false);
					assertTrue(f.state.GetDoubleParameter("drive", "speed") == 0.5);
					const auto code = LIBMCENV_ERROR_DRIVERISNOTINITIALISING;
					expectSDKError(code, [&]() { driver->RegisterStringParameter("late", "Late", ""); });
					expectSDKError(code, [&]() { driver->RegisterIntegerParameter("late", "Late", 1); });
					expectSDKError(code, [&]() { driver->RegisterDoubleParameter("late", "Late", 1); });
					expectSDKError(code, [&]() { driver->RegisterUUIDParameter("late", "Late", Utils::createUUID()); });
					assertFalse(f.state.HasParameter("drive", "late"));
				});
			}

			void sharedServices()
			{
				check("ClockAgreement", "Use a common start time and consistent time units", [this](CPluginFixture& f) {
					auto driver = makeDriver(f);
					auto verify = [&](auto& owner) {
						auto start = own(owner.GetStartDateTime());
						assertTrue(start->ToMicrosecondsSince1970() == f.clock->getStartTimeStampInMicrosecondsSince1970());
						assertTrue(!own(owner.GetCurrentDateTime())->IsEarlierThan(start.get()));
						auto micros = owner.GetGlobalTimerInMicroseconds();
						assertTrue(owner.GetGlobalTimerInMilliseconds() >= micros / 1000);
						assertTrue(own(owner.GetCustomDateTime(1970, 1, 1, 0, 0, 1, 234))->ToMicrosecondsSince1970() == 1000234);
					};
					verify(f.state);
					verify(f.ui);
					verify(*driver);
				});
				check("JSONExchange", "Exchange structured event payloads with the driver", [this](CPluginFixture& f) {
					auto driver = makeDriver(f);
					auto params = own(driver->CreateJSONObject());
					params->AddIntegerValue("layer", 42);
					auto json = params->SerializeToString();
					f.ui.setExternalEventParameters(json);
					assertTrue(own(f.ui.GetExternalEventParameters())->GetIntegerValue("layer") == 42);
					auto result = own(f.ui.GetExternalEventResults());
					result->AddValue("status", "done");
					auto reply = f.ui.getExternalEventReturnValues();
					assertTrue(own(driver->ParseJSONString(reply))->GetValue("status") == "done");
					Bytes bytes(reply.begin(), reply.end());
					assertTrue(own(driver->ParseJSONData(bytes.size(), bytes.data()))->GetValue("status") == "done");
					assertTrue(own(f.ui.ParseJSONData(bytes.size(), bytes.data()))->GetValue("status") == "done");
				});
				check("XMLExchange", "Round trip a namespaced document through binary and text APIs", [this](CPluginFixture& f) {
					auto driver = makeDriver(f);
					auto verify = [&](auto& owner) {
						auto doc = own(owner.CreateXMLDocument("machine", "urn:amcf"));
						auto xml = doc->SaveToString(false);
						auto text = own(owner.ParseXMLString(xml));
						assertTrue(text->GetDefaultNamespace() == "urn:amcf");
						Bytes bytes(xml.begin(), xml.end());
						auto binary = own(owner.ParseXMLData(bytes.size(), bytes.data()));
						assertTrue(own(binary->GetRootNode())->GetName() == "machine");
					};
					verify(f.state);
					verify(f.ui);
					verify(*driver);
				});
				check("XMLRejection", "Translate malformed XML failures consistently for callers", [this](CPluginFixture& f) {
					auto driver = makeDriver(f);
					auto verify = [&](auto& owner) {
						const Bytes data{'<', 'a', '>'};
						expectSDKError(LIBMCENV_ERROR_COULDNOTPARSEXMLSTRING, [&]() { own(owner.ParseXMLString("<a>")); });
						expectSDKError(LIBMCENV_ERROR_COULDNOTPARSEXMLDATA, [&]() { own(owner.ParseXMLData(data.size(), data.data())); });
					};
					verify(f.state);
					verify(f.ui);
					verify(*driver);
				});
				check("VideoRegistry", "Share video streams by UUID and allow missing lookups", [this](CPluginFixture& f) {
					auto driver = makeDriver(f);
					auto first = own(f.ui.CreateVideoStream(4, 4, 40000, 200000, 80000));
					auto second = own(driver->CreateVideoStream(4, 4, 40000, 200000, 80000));
					auto third = own(f.state.CreateVideoStream(4, 4, 40000, 200000, 80000));
					assertTrue(own(driver->FindVideoStream(first->GetUUID()))->GetUUID() == first->GetUUID());
					assertTrue(own(f.state.FindVideoStream(second->GetUUID()))->GetUUID() == second->GetUUID());
					assertTrue(own(f.ui.FindVideoStream(third->GetUUID()))->GetUUID() == third->GetUUID());
					auto missing = Utils::createUUID();
					assertTrue(!driver->FindVideoStream(missing) && !f.ui.FindVideoStream(missing) && !f.state.FindVideoStream(missing));
				});
				check("SeriesSharing", "Release shared series through either UI or state code", [this](CPluginFixture& f) {
					auto ui = own(f.ui.CreateDataSeries("temperature", false));
					auto state = own(f.state.CreateDataSeries("power"));
					assertTrue(f.ui.HasDataSeries(state->GetUUID()) && f.state.HasDataSeries(ui->GetUUID()));
					auto view = own(f.ui.FindDataSeries(state->GetUUID()));
					f.ui.ReleaseDataSeries(state->GetUUID());
					f.state.ReleaseDataSeries(ui->GetUUID());
					assertFalse(f.ui.HasDataSeries(state->GetUUID()) || f.state.HasDataSeries(ui->GetUUID()));
					assertTrue(view->GetUUID() == state->GetUUID());
				});
				check("ImageFactories", "Construct fields and images with the requested dimensions", [this](CPluginFixture& f) {
					auto driver = makeDriver(f);
					auto verify = [&](auto& owner) {
						auto image = own(owner.CreateEmptyImage(3, 2, 96, 96, LibMCEnv::eImagePixelFormat::RGBA32bit));
						uint32_t x, y;
						image->GetSizeInPixels(x, y);
						assertTrue(x == 3 && y == 2 && image->GetPixelFormat() == LibMCEnv::eImagePixelFormat::RGBA32bit);
						auto field = own(owner.CreateDiscreteField2D(3, 2, 96, 96, 0, 0, 0.75));
						assertTrue(field->GetPixel(2, 1) == 0.75);
					};
					verify(f.state);
					verify(f.ui);
					verify(*driver);
				});
				check("ClientActions", "Collect navigation, notification and dialog actions in emission order", [this](CPluginFixture& f) {
					auto& ui = f.ui;
					assertTrue(ui.RetrieveEventSender() == "home.controls.run" && ui.getClientActions().empty());
					ui.ActivatePage("home");
					ui.ActivateModalDialog("confirm");
					ui.CloseModalDialog();
					ui.ShowHint("ready", 2000);
					ui.HideHint();
					ui.ShowNotification(LibMCEnv::eNotificationSeverity::Warning, "Drive", "Hot");
					auto id = ui.ShowMessageDlg("Complete", "Job", LibMCEnv::eMessageDialogType::DialogOK, "", "", "");
					assertTrue(Utils::stringIsUUIDString(id) && ui.getClientActions().size() == 7);
					const char* expected[] = {"activatepage", "activatemodaldialog", "closemodaldialog", "showhint", "hidehint", "shownotification", "showmessagedlg"};
					size_t index = 0;
					for (auto& action : ui.getClientActions()) {
						AMC::CJSONWriter writer;
						AMC::CJSONWriterObject obj(writer);
						action->writeToJSON(writer, obj);
						writer.addObject("item", obj);
						rapidjson::Document doc;
						doc.Parse(writer.saveToString().c_str());
						assertTrue(textField(field(doc, "item", rapidjson::kObjectType), "action") == expected[index++]);
					}
				});
				check("MissingEventPlugin", "Reject named dialog callbacks when no UI plugin is configured", [this](CPluginFixture& f) {
					expectError(LIBMC_ERROR_EVENTNOTFOUND, [&]() {
						f.ui.ShowMessageDlg("Continue?", "Job", LibMCEnv::eMessageDialogType::DialogYesNo, "yes", "no", "");
					});
					assertTrue(f.ui.getClientActions().empty());
				});
			}

		public:
			std::string getTestGroupName() override { return "PluginEnvironment"; }

			void registerTests() override
			{
				machines();
				signals();
				accessAndAlerts();
				buildsAndResources();
				sharedServices();
			}
		};
	}
}

void AMCUnitTest::CUnitTests::registerPluginEnvironmentTests()
{
	registerTestGroup(std::make_shared<CPluginEnvironmentTests>());
}
