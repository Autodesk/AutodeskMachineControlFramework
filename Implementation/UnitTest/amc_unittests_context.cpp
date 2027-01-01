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

#include "amc_unittests_apifixture.hpp"
#include "amc_accesscontrol.hpp"
#include "amc_alerthandler.hpp"
#include "amc_driverhandler.hpp"
#include "amc_enumdefinition.hpp"
#include "amc_telemetry.hpp"
#include "amc_uuidlist.hpp"
#include "amc_assetdefinition.hpp"
#include "amc_firstrunhandler.hpp"
#include "amc_jsoneventstreaminstance.hpp"
#include "amc_logger_multi.hpp"
#include "amc_parameterhandler.hpp"
#include "amc_resourcepackage.hpp"
#include "amc_parametergroup.hpp"
#include "amc_scalarfunction.hpp"
#include "amc_statemachineinstance.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_statesignalhandler.hpp"
#include "amc_streamregistry.hpp"
#include "amc_ui_handler.hpp"
#include "amc_usermanagementpolicy.hpp"
#include "amc_videostreaminstance.hpp"

#include <chrono>
#include <map>
#include <thread>

namespace AMCUnitTest {

	namespace {
		std::string definition(const std::string& body)
		{
			return R"(<testdefinition xmlns="http://schemas.autodesk.com/amc/testdefinitions/2020/02">)" + body + "</testdefinition>";
		}

		std::string production(const std::string& body)
		{
			return R"(<machinedefinition xmlns="http://schemas.autodesk.com/amc/machinedefinitions/2020/02">)" + body + "</machinedefinition>";
		}

		std::string machine(const std::string& body = "", const std::string& name = "main", const std::string& initial = "init")
		{
			return R"(<statemachine name=")" + name + R"(" description="Controller" library="fixture" initstate=")" + initial +
				R"(" successstate="success" failedstate="failed">
					<state name="init" repeatdelay="1"><outstate target="success"/></state>
					<state name="success" repeatdelay="2"><outstate target="success"/></state>
					<state name="failed" repeatdelay="2"><outstate target="failed"/></state>)" + body + "</statemachine>";
		}

		std::string group(const std::string& parameters, const std::string& attributes = "")
		{
			return R"(<parametergroup name="job" description="Job" )" + attributes + ">" + parameters + "</parametergroup>";
		}

		struct CContext : CMachineContextFixture {
			CContext()
			{
				context.RegisterLibraryPath("fixture", AMC_TEST_CONTEXT_PLUGIN, "");
			}

			void load(const std::string& body = "")
			{
				context.ParseConfiguration(definition(body));
			}

			AMC::PParameterGroup parameters(const std::string& xml)
			{
				load(machine(group(xml)));
				return context.findMachineInstance("main", true)->getParameterHandler()->findGroup("job", true);
			}
		};

		class CContextTests : public CBehaviorTests {
		protected:
			const eUnitTestCategory mandatory = eUnitTestCategory::utMandatoryPass;

			void rejectXML(const std::string& name, const std::string& xml, LibMCResult error)
			{
				registerTest(name, "Reject configuration with error " + std::to_string(error), mandatory, [this, xml, error]() {
					CContext f;
					expectError(error, [&]() { f.context.ParseConfiguration(xml); });
				});
			}
		};

		class CConfigurationTests : public CContextTests {
		public:
			std::string getTestGroupName() override { return "MCConfiguration"; }

			void registerTests() override
			{
				registerTest("MachineDefinition", "Load a production definition with a UI and a state plugin", mandatory, [this]() {
					CContext f;
					f.context.ParseConfiguration(production(machine() +
						R"(<userinterface library="fixture" appname="Test" copyright="AMC" mainpage="home">
							<page name="home"/><menu/><toolbar/></userinterface>)"));
					assertTrue(f.system()->uiHandler()->getAppName() == "Test");
					auto instance = f.context.findMachineInstance("main", true);
					assertTrue(instance->getStateCount() == 3 && instance->getDescription() == "Controller");
					assertTrue(instance->getOutstateNameOfState(0, 0) == "success");
				});
				registerTest("TestDefinition", "Allow a headless test definition without a UI", mandatory, [this]() {
					CContext f;
					f.load();
					assertTrue(f.system()->uiHandler()->getCoreResourcePackage() != nullptr);
					assertTrue(!f.context.findMachineInstance("main", false));
				});
				rejectXML("MalformedXML", "<testdefinition>", LIBMC_ERROR_COULDNOTPARSECONFIGURATION);
				rejectXML("MissingRoot", "<unknown/>", LIBMC_ERROR_MISSINGMAINNODE);
				rejectXML("AmbiguousRoot", "<testdefinition/><machinedefinition/>", LIBMC_ERROR_AMBIGIOUSMAINNODE);
				rejectXML("MissingSchema", "<testdefinition/>", LIBMC_ERROR_MISSINGXMLSCHEMA);
				rejectXML("InvalidSchema", R"(<machinedefinition xmlns="wrong"/>)", LIBMC_ERROR_INVALIDXMLSCHEMA);
				rejectXML("MissingUI", production(""), LIBMC_ERROR_NOUSERINTERFACEDEFINITION);
				rejectXML("MissingUIPlugin", production("<userinterface/>"), LIBMC_ERROR_NOUSERINTERFACEPLUGIN);
				rejectXML("DriverName", definition("<driver/>"), LIBMC_ERROR_MISSINGDRIVERNAME);
				rejectXML("DriverType", definition(R"(<driver name="io"/>)"), LIBMC_ERROR_MISSINGDRIVERTYPE);
				rejectXML("DriverLibrary", definition(R"(<driver name="io" type="io"/>)"), LIBMC_ERROR_MISSINGDRIVERLIBRARY);
				rejectXML("DriverConflict", definition(R"(<driver name="io" type="io" library="io" configurationschema="io" configurationresource="cfg"/>)"),
					LIBMC_ERROR_AMBIGUOUSDRIVERCONFIGURATION);
				rejectXML("UnknownDriver", definition(R"(<driver name="io" type="io" library="unregistered"/>)"), LIBMC_ERROR_LIBRARYPATHNOTFOUND);
				rejectXML("MissingInstanceName", definition("<statemachine/>"), LIBMC_ERROR_MISSINGINSTANCENAME);
				rejectXML("DuplicateInstance", definition(machine() + machine()), LIBMC_ERROR_DUPLICATESTATENAME);
				rejectXML("InvalidInstanceName", definition(machine("", "main.bad")), LIBMC_ERROR_INVALIDSTATEMACHINENAME);
				rejectXML("UnknownInitialState", definition(machine("", "main", "unknown")), LIBMC_ERROR_INITSTATENOTFOUND);
				rejectXML("DuplicateState", definition(machine(R"(<state name="init"/>)")), LIBMC_ERROR_DUPLICATESTATENAME);
				rejectXML("UnknownTransition", definition(machine(R"(<state name="extra"><outstate target="missing"/></state>)")), LIBMC_ERROR_INVALIDOUTSTATETARGET);
				rejectXML("UnknownPluginState", definition(machine(R"(<state name="unimplemented"/>)")), LIBMC_ERROR_COULDNOTCREATESTATE);
				rejectXML("InvalidQueue", definition(machine(R"(<signaldefinition name="start" queuesize="0"/>)")), LIBMC_ERROR_INVALIDSIGNALQUEUESIZE);
				rejectXML("InvalidReactionTimeout", definition(machine(R"(<signaldefinition name="start" reactiontimeout="0"/>)")), LIBMC_ERROR_INVALIDSIGNALREACTIONTIMEOUT);
				rejectXML("MissingSignalType", definition(machine(R"(<signaldefinition name="start"><parameter name="power"/></signaldefinition>)")), LIBMC_ERROR_MISSINGPARAMETERTYPE);
				rejectXML("TelemetryDescription", definition(machine(R"(<telemetry><channel identifier="power"/></telemetry>)")), LIBMC_ERROR_MISSINGTELEMETRYCHANNELDESCRIPTION);
				registerTest("SignalContract", "Load required and optional signal fields and queue settings", mandatory, [this]() {
					CContext f;
					f.load(machine(R"(<signaldefinition name="start" queuesize="4" reactiontimeout="2000" archivetime="30000">
						<parameter name="power" type="int"/><optionalparameter name="label" type="string"/>
						<result name="ok" type="bool"/><optionalresult name="reason" type="string"/>
					</signaldefinition><telemetry><channel identifier="power" description="Power"/></telemetry>)"));
					auto signals = f.system()->stateSignalHandler()->getInstance("main");
					assertTrue(signals->getTotalSignalQueueSize("start") == 4 && signals->getDefaultReactionTimeout("start") == 2000);
					auto channel = f.system()->getTelemetryHandlerInstance()->findChannelByIdentifier("main.power", true);
					assertTrue(channel->getChannelDescription() == "Power");
				});
			}
		};

		class CLifecycleTests : public CContextTests {
			void awaitState(CContext& f, const std::string& name, const std::string& target)
			{
				auto worker = f.context.findMachineInstance(name, true);
				auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
				while (worker->getCurrentStateName() != target && std::chrono::steady_clock::now() < deadline)
					std::this_thread::sleep_for(std::chrono::milliseconds(1));
				assertTrue(worker->getCurrentStateName() == target, name + " did not reach " + target);
			}

		public:
			std::string getTestGroupName() override { return "MCLifecycle"; }

			void registerTests() override
			{
				registerTest("InstanceStartStop", "Run the state callbacks and clear the published state on join", mandatory, [this]() {
					CContext f;
					f.load(machine());
					f.context.StartInstanceThread("main");
					awaitState(f, "main", "success");
					assertTrue(f.context.InstanceStateIsSuccessful("main") && !f.context.InstanceStateHasFailed("main"));
					f.context.TerminateInstanceThread("main");
					assertTrue(f.context.findMachineInstance("main", true)->getCurrentStateName().empty());
					assertTrue(!f.context.InstanceStateIsSuccessful("main"));
				});
				registerTest("CallbackFailure", "Move a throwing plugin to its configured failure state", mandatory, [this]() {
					CContext f;
					f.load(machine(R"(<state name="fault" repeatdelay="1"/>)", "main", "fault"));
					f.context.StartAllThreads();
					awaitState(f, "main", "failed");
					assertTrue(f.context.InstanceStateHasFailed("main") && !f.context.InstanceStateIsSuccessful("main"));
					f.context.TerminateAllThreads();
					assertTrue(!f.context.InstanceStateHasFailed("main"));
				});
				registerTest("DuplicateStart", "Reject a second system start without stopping its existing workers", mandatory, [this]() {
					CContext f;
					f.load(machine());
					f.context.StartAllThreads();
					expectError(LIBMC_ERROR_THREADISRUNNING, [&]() { f.context.StartAllThreads(); });
					expectError(LIBMC_ERROR_THREADISRUNNING, [&]() { f.context.StartInstanceThread("main"); });
					awaitState(f, "main", "success");
					f.context.TerminateAllThreads();
				});
				registerTest("Restart", "Start and stop the same two machines repeatedly", mandatory, [this]() {
					CContext f;
					f.load(machine() + machine("", "other"));
					for (unsigned cycle = 0; cycle < 3; ++cycle) {
						f.context.StartAllThreads();
						awaitState(f, "main", "success");
						awaitState(f, "other", "success");
						f.context.TerminateAllThreads();
						assertTrue(!f.context.findMachineInstance("main", true)->threadIsRunning());
						assertTrue(!f.context.findMachineInstance("other", true)->threadIsRunning());
					}
				});
				registerTest("PartialStartup", "Roll back only workers started by the failed call and permit retry", mandatory, [this]() {
					CContext f;
					f.load(machine() + machine("", "busy"));
					f.context.StartInstanceThread("busy");
					expectError(LIBMC_ERROR_THREADISRUNNING, [&]() { f.context.StartAllThreads(); });
					assertTrue(!f.context.findMachineInstance("main", true)->threadIsRunning());
					assertTrue(f.context.findMachineInstance("busy", true)->threadIsRunning());
					awaitState(f, "busy", "success");
					f.context.TerminateInstanceThread("busy");
					f.context.StartAllThreads();
					awaitState(f, "main", "success");
					awaitState(f, "busy", "success");
					f.context.TerminateAllThreads();
				});
				registerTest("IndividualStop", "Allow a single worker to stop while its peer keeps running", mandatory, [this]() {
					CContext f;
					f.load(machine() + machine("", "peer"));
					f.context.StartAllThreads();
					f.context.TerminateInstanceThread("main");
					awaitState(f, "peer", "success");
					assertTrue(!f.context.findMachineInstance("main", true)->threadIsRunning());
					f.context.TerminateAllThreads();
					assertTrue(!f.context.findMachineInstance("peer", true)->threadIsRunning());
				});
				registerTest("IdleShutdown", "Stop before configuration and repeat shutdown without spurious warnings", mandatory, [this]() {
					CContext f;
					auto logger = std::make_shared<CRecordingLogger>(f.system()->getGlobalChronoInstance());
					auto loggers = std::dynamic_pointer_cast<AMC::CLogger_Multi>(f.system()->getLoggerInstance());
					assertTrue(loggers != nullptr);
					loggers->addLogger(logger);
					f.context.TerminateAllThreads();
					assertTrue(logger->warnings.empty());
					f.load(machine());
					logger->warnings.clear();
					f.context.TerminateAllThreads();
					f.context.TerminateAllThreads();
					assertTrue(logger->warnings.empty());
				});
				registerTest("InactiveInstance", "Reject stopping a worker which has never been started", mandatory, [this]() {
					CContext f;
					f.load(machine());
					expectError(LIBMC_ERROR_THREADISNOTRUNNING, [&]() { f.context.TerminateInstanceThread("main"); });
				});
				registerTest("InvalidInstance", "Validate empty and unknown instance names on all lifecycle operations", mandatory, [this]() {
					CContext f;
					f.load();
					for (const std::string name : {"", "absent"}) {
						auto error = name.empty() ? LIBMC_ERROR_INVALIDSTATEMACHINENAME : LIBMC_ERROR_MACHINEINSTANCENOTFOUND;
						expectError(error, [&]() { f.context.StartInstanceThread(name); });
						expectError(error, [&]() { f.context.TerminateInstanceThread(name); });
						expectError(error, [&]() { f.context.InstanceStateIsSuccessful(name); });
						expectError(error, [&]() { f.context.InstanceStateHasFailed(name); });
					}
				});
				registerTest("ContextRelease", "Join the system and instance workers before unloading the plugin", mandatory, [this]() {
					std::weak_ptr<AMC::CStateMachineInstance> worker;
					{
						CContext f;
						f.load(machine());
						worker = f.context.findMachineInstance("main", true);
						f.context.StartAllThreads();
						awaitState(f, "main", "success");
					}
					assertTrue(worker.expired());
				});
				registerTest("IndividualRelease", "Release a context with just an individual instance running", mandatory, [this]() {
					std::weak_ptr<AMC::CStateMachineInstance> worker;
					{
						CContext f;
						f.load(machine());
						worker = f.context.findMachineInstance("main", true);
						f.context.StartInstanceThread("main");
					}
					assertTrue(worker.expired());
				});
				registerTest("FactoryFailure", "Convert a plugin factory exception into a catchable LibMC error", mandatory, [this]() {
					CContext f;
					expectError(LIBMC_ERROR_COULDNOTCREATESTATEFACTORY, [&]() { f.load(machine("", "reject")); });
					assertTrue(!f.context.findMachineInstance("reject", false));
				});
				registerTest("ConfigurationRecovery", "Release a partly configured context and reopen the same data model", mandatory, [this]() {
					CTemporaryDatabase database;
					auto model = database.open();
					{
						LibMC::Impl::CMCContext first(model);
						CContext::registerCoreLibraries(first);
						first.RegisterLibraryPath("fixture", AMC_TEST_CONTEXT_PLUGIN, "");
						expectError(LIBMC_ERROR_DUPLICATESTATENAME, [&]() { first.ParseConfiguration(definition(machine() + machine())); });
					}
					LibMC::Impl::CMCContext retry(model);
					CContext::registerCoreLibraries(retry);
					retry.RegisterLibraryPath("fixture", AMC_TEST_CONTEXT_PLUGIN, "");
					retry.ParseConfiguration(definition(machine()));
					assertTrue(retry.findMachineInstance("main", true)->getStateCount() == 3);
				});
			}
		};

		class CParameterTests : public CContextTests {
		public:
			std::string getTestGroupName() override { return "MCParameters"; }

			void registerTests() override
			{
				auto rejectParameter = [this](const std::string& name, const std::string& xml, LibMCResult error) {
					rejectXML(name, definition(machine(group(xml))), error);
				};
				rejectParameter("MissingDefault", R"(<parameter name="x" type="int" description="X"/>)", LIBMC_ERROR_MISSINGPARAMETERDEFAULTVALUE);
				rejectParameter("MissingDescription", R"(<parameter name="x" type="int" default="1"/>)", LIBMC_ERROR_MISSINGPARAMETERDESCRIPTION);
				rejectParameter("UnknownType", R"(<parameter name="x" type="fictional" description="X" default="1"/>)", LIBMC_ERROR_INVALIDPARAMETERTYPE);
				rejectParameter("InvalidUnits", R"(<parameter name="x" type="double" description="X" default="1" units="-1"/>)", LIBMC_ERROR_UNITSAREOUTOFRANGE);
				rejectParameter("MissingSource", R"(<derivedparameter name="x" group="unknown"/>)", LIBMC_ERROR_PARAMETERGROUPNOTFOUND);
				rejectParameter("InvalidPath", R"(<parameter name="x" type="int" description="X" default="1" configschema="cfg" configpath="bad//path"/>)", LIBMC_ERROR_INVALIDPARAM);
				rejectParameter("InvalidScalarNumber", R"(<parameter name="x" type="scalarfunction" description="X" xmin="bad"/>)", LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION);
				rejectParameter("MissingPoints", R"(<parameter name="x" type="scalarfunction" description="X"/>)", LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION);
				rejectParameter("MissingAssetClass", R"(<parameter name="x" type="asset" description="X"/>)", LIBMC_ERROR_INVALIDASSETDEFINITION);
				rejectParameter("AssetSize", R"(<parameter name="x" type="asset" description="X" assetclass="image" maxsize="0"/>)", LIBMC_ERROR_INVALIDASSETDEFINITION);
				rejectParameter("InvalidListLimits", R"(<parameter name="x" type="uuidlist" description="X" minitems="4" maxitems="1"/>)", LIBMC_ERROR_INVALIDUUIDLISTDEFINITION);
				rejectParameter("MissingEnum", R"(<parameter name="x" type="enum" description="X" enum="absent" default="a"/>)", LIBMC_ERROR_ENUMERATIONNOTFOUND);
				rejectXML("DuplicateOption", definition(R"(<enumerations><enum name="mode"><option value="a"/><option value="a"/></enum></enumerations>)"),
					LIBMC_ERROR_INVALIDENUMERATIONDEFINITION);
				registerTest("TypedOverrides", "Read the declared defaults and override each basic value type", mandatory, [this]() {
					CContext f;
					auto job = f.parameters(R"(<parameter name="name" description="Name" type="string" default="initial"/>
						<parameter name="count" description="Copies" type="int" default="2"/>
						<parameter name="power" description="Watts" type="double" default="1.5" units="0.01"/>
						<parameter name="active" description="Active" type="bool" default="0"/>
						<parameter name="id" description="ID" type="uuid" default="00000000-0000-0000-0000-000000000000"/>)");
					assertTrue(job->getParameterValueByName("name") == "initial" && job->getIntParameterValueByName("count") == 2);
					assertTrue(job->getDoubleParameterValueByName("power") == 1.5 && !job->getBoolParameterValueByName("active"));
					auto id = Utils::createUUID();
					f.context.SetParameterOverride("main.job.name", "updated");
					f.context.SetParameterOverride("main.job.count", "-4");
					f.context.SetParameterOverride("main.job.power", "3.25");
					f.context.SetParameterOverride("main.job.active", "true");
					f.context.SetParameterOverride("main.job.id", id);
					assertTrue(job->getParameterValueByName("name") == "updated" && job->getIntParameterValueByName("count") == -4);
					assertTrue(job->getBoolParameterValueByName("active") && job->getDoubleParameterValueByName("power") == 3.25);
					assertTrue(job->getUUIDParameterValueByName("id") == id);
				});
				registerTest("InvalidOverrides", "Reject malformed and unknown paths without changing the existing value", mandatory, [this]() {
					CContext f;
					auto job = f.parameters(R"(<parameter name="count" description="Copies" type="int" default="7"/>)");
					expectError(LIBMC_ERROR_INVALIDPARAMETERPATH, [&]() { f.context.SetParameterOverride("main.job", "1"); });
					expectError(LIBMC_ERROR_STATEMACHINENOTFOUND, [&]() { f.context.SetParameterOverride("other.job.count", "1"); });
					expectError(LIBMC_ERROR_PARAMETERGROUPNOTFOUND, [&]() { f.context.SetParameterOverride("main.other.count", "1"); });
					expectError(LIBMC_ERROR_PARAMETERNOTFOUND, [&]() { f.context.SetParameterOverride("main.job.other", "1"); });
					assertTrue(job->getIntParameterValueByName("count") == 7);
				});
				registerTest("DerivedParameters", "Propagate overrides to local and cross-machine aliases", mandatory, [this]() {
					CContext f;
					f.load(machine(group(R"(<parameter name="power" description="Power" type="int" default="8"/>
						<derivedparameter name="alias" parameter="power"/>)")) +
						machine(group(R"(<derivedparameter name="power" statemachine="main" group="job"/>)"), "other"));
					auto source = f.context.findMachineInstance("main", true)->getParameterHandler()->findGroup("job", true);
					auto target = f.context.findMachineInstance("other", true)->getParameterHandler()->findGroup("job", true);
					assertTrue(source->getIntParameterValueByName("alias") == 8);
					std::string description, defaultValue;
					source->getParameterInfoByName("alias", description, defaultValue);
					assertTrue(description == "Power" && defaultValue == "8");
					assertTrue(source->getOriginalParameterPath("alias") == source->getOriginalParameterPath("power"));
					f.context.SetParameterOverride("main.job.power", "9");
					assertTrue(source->getParameterValueByName("alias") == "9");
					assertTrue(source->getChangeCounterOf("alias") == source->getChangeCounterOf("power"));
					assertTrue(target->getIntParameterValueByName("power") == 9 && source->getIntParameterValueByName("alias") == 9);
					expectError(LIBMC_ERROR_DERIVEDPARAMETERSREADONLY, [&]() { f.context.SetParameterOverride("main.job.alias", "1"); });
					auto copy = std::make_shared<AMC::CParameterGroup>("copy", "Copy", f.system()->getGlobalChronoInstance());
					source->copyToGroup(copy.get());
					f.context.SetParameterOverride("main.job.power", "10");
					assertTrue(copy->getIntParameterValueByName("alias") == 9 && source->getIntParameterValueByName("alias") == 10);
				});
				registerTest("ConfigurationMapping", "Inherit a group path and preserve an explicit parameter mapping", mandatory, [this]() {
					CContext f;
					f.load(machine(group(R"(<parameter name="count" description="Copies" type="int" default="1"/>
						<parameter name="mode" description="Mode" type="string" default="auto" configschema="other" configpath="system/mode"/>)",
						R"(configschema="machine" configpath="settings/job")")));
					auto job = f.context.findMachineInstance("main", true)->getParameterHandler()->findGroup("job", true);
					std::string schema, path;
					assertTrue(job->getParameterConfigurationMapping("count", schema, path) && schema == "machine" && path == "settings/job/count");
					assertTrue(job->getParameterConfigurationMapping("mode", schema, path) && schema == "other" && path == "system/mode");
				});
				registerTest("PersistedValue", "Restore a stored value instead of the configured default", mandatory, [this]() {
					CContext f;
					auto id = Utils::createUUID();
					f.model->CreatePersistencyHandler()->StorePersistentIntegerParameter(id, "job.count", 12, 1);
					auto job = f.parameters(R"(<parameter name="count" description="Copies" type="int" default="1" persistent=")" + id + R"("/>)");
					assertTrue(job->getIntParameterValueByName("count") == 12);
				});
				registerTest("ScalarDefinition", "Validate calibration points and preserve interpolation metadata", mandatory, [this]() {
					CContext f;
					auto job = f.parameters(R"(<parameter name="curve" type="scalarfunction" description="Laser" xmin="0" xmax="10" ymin="0" ymax="50"
						minpoints="2" maxpoints="8" xcaption="Input" yunit="W" interpolation="linear" spanxdomain="1">
						<point x="0" y="0"/><point x="10" y="45"/></parameter>)");
					auto curve = job->getScalarFunctionDefinitionByName("curve");
					assertTrue(curve->getSpanXDomain() && curve->getMaxX() == 10 && curve->getMaxY() == 50);
					assertTrue(curve->getMinPoints() == 2 && curve->getMaxPoints() == 8);
					assertTrue(curve->getXCaption() == "Input" && curve->getYUnit() == "W");
					assertTrue(job->getParameterValueByName("curve") == curve->getDefaultJSON());
				});
				registerTest("AssetDefinition", "Preserve asset constraints and the default resource", mandatory, [this]() {
					CContext f;
					auto job = f.parameters(R"(<parameter name="asset" type="asset" description="Preview" assetclass="image" maxsize="2048" accept="image/png" defaultresource="preview"/>)");
					auto asset = job->getAssetDefinitionByName("asset");
					assertTrue(asset->getAssetClass() == "image" && asset->getDefaultResource() == "preview");
					assertTrue(asset->getMaxSize() == 2048 && asset->getAccept() == "image/png");
				});
				registerTest("UUIDList", "Build ordered defaults, enforce limits and accept a new list", mandatory, [this]() {
					CContext f;
					auto first = Utils::createUUID(), next = Utils::createUUID();
					auto job = f.parameters(R"(<parameter name="parts" description="Parts" type="uuidlist" ordered="1" minitems="1" maxitems="2">
						<item uuid=")" + first + R"("/></parameter>)");
					auto parts = job->getUUIDListDefinitionByName("parts");
					assertTrue(parts->isOrdered() && parts->getMinItems() == 1 && parts->getMaxItems() == 2);
					assertTrue(job->getParameterValueByName("parts") == parts->getDefaultJSON());
					f.context.SetParameterOverride("main.job.parts", "[\"" + next + "\"]");
					assertTrue(job->getParameterValueByName("parts").find(next) != std::string::npos);
				});
				registerTest("EnumRegistry", "Record options and validate enum overrides", mandatory, [this]() {
					CContext f;
					f.load(R"(<enumerations><enum name="mode"><option value="slow"/><option value="fast"/></enum></enumerations>)" +
						machine(group(R"(<parameter name="speed" description="Speed" type="enum" enum="mode" default="slow"/>)")));
					assertTrue(f.model->CreatePersistencyHandler()->GetKnownEnumerationOptions("mode") == "fast,slow");
					f.context.SetParameterOverride("main.job.speed", "fast");
					expectError(LIBMC_ERROR_INVALIDENUMVALUE, [&]() { f.context.SetParameterOverride("main.job.speed", "bad"); });
					auto job = f.context.findMachineInstance("main", true)->getParameterHandler()->findGroup("job", true);
					assertTrue(job->getParameterValueByName("speed") == "fast");
				});
				registerTest("RemovedEnumOption", "Refuse removal of a previously recorded enum option", mandatory, [this]() {
					CContext f;
					auto registry = f.model->CreatePersistencyHandler();
					registry->RecordEnumerationOption("mode", "slow", "active", 1);
					expectError(LIBMC_ERROR_ENUMOPTIONREMOVED, [&]() {
						f.load(R"(<enumerations><enum name="mode"><option value="fast"/></enum></enumerations>)");
					});
					assertTrue(registry->GetKnownEnumerationOptions("mode") == "slow");
				});
			}
		};

		class CAccessTests : public CContextTests {
			static std::string access(const std::string& settings = "", const std::string& roles = "")
			{
				return R"(<accesscontrol><permissions><permission identifier="manage" displayname="Manage" description="Users"/></permissions>
					<roles default="operator"><role identifier="operator" displayname="Operator" description="Operate"/>
					<role identifier="admin" displayname="Admin" description="Manage"><permission identifier="manage"/></role>)"
					+ roles + "</roles>" + settings + "</accesscontrol>";
			}

		public:
			std::string getTestGroupName() override { return "MCAccess"; }

			void registerTests() override
			{
				rejectXML("MissingPermissions", definition("<accesscontrol/>"), LIBMC_ERROR_MISSINGACCESSCONTROLPERMISSIONS);
				rejectXML("MissingDefaultRole", definition("<accesscontrol><permissions/><roles/></accesscontrol>"), LIBMC_ERROR_MISSINGDEFAULTACCESSROLE);
				rejectXML("DuplicateRole", definition(access("", R"(<role identifier="operator"/>)")), LIBMC_ERROR_DUPLICATEROLEIDENTIFIER);
				rejectXML("UnknownPermission", definition(access(R"(<usermanagement guardpermission="absent"/>)")), LIBMC_ERROR_PERMISSIONNOTFOUND);
				rejectXML("MigrationCycle", definition(access("", R"(<role identifier="a" migrateto="b"/><role identifier="b" migrateto="a"/>)")),
					LIBMC_ERROR_INVALIDACCESSROLEIDENTIFIER);
				rejectXML("MissingAdminRole", definition(access(R"(<firstrun adminrole="absent"/>)")), LIBMC_ERROR_FIRSTRUNADMINROLEINVALID);
				rejectXML("MissingAdminPermission", definition(access(R"(<usermanagement guardpermission="manage"/><firstrun adminrole="operator"/>)")),
					LIBMC_ERROR_FIRSTRUNADMINROLEINVALID);
				rejectXML("InvalidSetupMode", definition(access(R"(<firstrun setupcode="invalid"/>)")), LIBMC_ERROR_INVALIDFIRSTRUNSETUPCODEMODE);
				rejectXML("DuplicateCapability", definition(access(R"(<usermanagement><capability name="assignrole"/>
					<capability name="assignrole"/></usermanagement>)")), LIBMC_ERROR_DUPLICATEUSERMANAGEMENTCAPABILITY);
				registerTest("RolePermissions", "Enforce role grants, guard permission and assignable roles from XML", mandatory, [this]() {
					CContext f;
					f.load(access(R"(<usermanagement minimummanagers="2"><capability name="assignrole" permission="manage"/>
						<assignableroles><role identifier="operator"/></assignableroles>
						<passwordpolicy mincharacters="12" enforcedigit="true" enforceletter="true"/></usermanagement>)"));
					auto roles = f.system()->accessControl();
					auto policy = roles->getUserManagementPolicy();
					assertTrue(roles->getDefaultRole()->getIdentifier() == "operator");
					assertTrue(roles->findRole("admin", true)->hasPermission("manage") && !roles->getDefaultRole()->hasPermission("manage"));
					assertTrue(policy->getGuardPermission() == "manage" && policy->getMinimumManagers() == 2);
					assertTrue(policy->isAssignableRolesRestricted() && policy->roleIsInAssignableList("operator") && !policy->roleIsInAssignableList("admin"));
					assertTrue(policy->getPasswordMinimumLength() == 12 && policy->passwordRequiresDigit() && policy->passwordRequiresLetter());
				});
				registerTest("PasswordFloor", "Clamp a short minimum without enabling disabled capabilities", mandatory, [this]() {
					CContext f;
					f.load(access(R"(<usermanagement><capability name="assignrole" enabled="false"/>
						<passwordpolicy mincharacters="2"/></usermanagement>)"));
					auto policy = f.system()->accessControl()->getUserManagementPolicy();
					assertTrue(policy->getPasswordMinimumLength() == 5);
					assertTrue(!policy->getCapability(AMC::eUserManagementCapability::AssignRole).m_bEnabled);
				});
				registerTest("RoleMigration", "Resolve a configured migration through two roles", mandatory, [this]() {
					CContext f;
					f.load(access("", R"(<role identifier="old" migrateto="previous"/><role identifier="previous" migrateto="operator"/>)"));
					assertTrue(f.system()->accessControl()->resolveMigratedRole("old") == "operator");
				});
				registerTest("FirstRun", "Use the configured administrator and server code on an empty installation", mandatory, [this]() {
					CContext f;
					expectError(LIBMC_ERROR_INVALIDSERVERSETUPCODE, [&]() { f.context.SetFirstRunSetupCode("bad"); });
					f.context.SetFirstRunSetupCode("ABC1-DEF2");
					f.load(access(R"(<firstrun adminrole="admin" setupcode="server" welcometitle="Setup" welcometext="Welcome">
						<nextstep text="Configure" page="config"/></firstrun>)"));
					auto first = f.system()->getFirstRunHandlerInstance();
					assertTrue(first->isFirstRun() && first->getAdminRoleIdentifier() == "admin");
					assertTrue(first->getWelcomeTitle() == "Setup" && first->getWelcomeText() == "Welcome");
					auto steps = first->getNextSteps();
					assertTrue(steps.size() == 1 && steps[0].m_sPage == "config");
					assertTrue(first->hasServerSetupCode() && first->setupCodeIsRequiredFor("127.0.0.1"));
					first->verifySetupCode("ABC1-DEF2", "127.0.0.1", 1);
				});
				registerTest("LocalSetup", "Limit local setup mode to loopback addresses", mandatory, [this]() {
					CContext f;
					f.load(access(R"(<firstrun setupcode="localhost"/>)"));
					auto first = f.system()->getFirstRunHandlerInstance();
					assertTrue(first->getAdminRoleIdentifier() == "admin");
					assertTrue(first->getUnavailableReason("127.0.0.1").empty() && first->getUnavailableReason("::1").empty());
					assertTrue(first->getUnavailableReason("192.0.2.1") == "localonly");
				});
				registerTest("ExistingUser", "Skip initial setup for an installation with active users", mandatory, [this]() {
					CContext f;
					f.model->CreateLoginHandler()->CreateUser("owner", "admin", std::string(64, 'a'), std::string(64, 'b'), "Owner");
					f.load(access(R"(<firstrun adminrole="admin" setupcode="generated"/>)"));
					auto first = f.system()->getFirstRunHandlerInstance();
					assertTrue(!first->isFirstRun() && first->getCurrentSetupCode().empty());
				});
				registerTest("Languages", "Register language choices without duplicating a repeated identifier", mandatory, [this]() {
					CContext f;
					f.load(access() + R"(<internationalization><language identifier="de" name="Deutsch"/>
						<language identifier="de" name="German"/><language identifier="fr" name="French"/></internationalization>)");
					auto policy = f.system()->accessControl()->getUserManagementPolicy();
					assertTrue(policy->hasLanguage("de") && policy->hasLanguage("fr") && policy->getLanguages().size() == 2);
				});
				registerTest("AlertPermission", "Connect an alert acknowledgement to a declared permission", mandatory, [this]() {
					CContext f;
					f.load(access() + R"(<alerts><alert identifier="temperature" level="warning" description="Warm" acknowledgepermission="manage"/></alerts>)");
					auto alert = f.system()->alertHandler()->findDefinition("temperature", true);
					assertTrue(alert->getAckPermissionIdentifier() == "manage" && alert->getAlertLevel() == LibMCData::eAlertLevel::Warning);
				});
			}
		};

		class CInterfaceTests : public CContextTests {
			using Wrapper = LibMC::Impl::CWrapper;
			using RequestHandler = std::unique_ptr<LibMC::Impl::IAPIRequestHandler>;
			using Connection = std::unique_ptr<LibMC::Impl::IStreamConnection>;
			using Content = std::unique_ptr<LibMC::Impl::IStreamData>;

			class CEvents : public AMC::CJSONEventStreamInstance {
			public:
				using CJSONEventStreamInstance::CJSONEventStreamInstance;

				std::string waitForNextEvent(AMC::sJSONEventStreamCursor& cursor) override
				{
					if (cursor.m_bStarted)
						return "";
					cursor.m_bStarted = true;
					return formatEvent("change", ++cursor.m_nLastEventID, cursor.m_sClientID);
				}
			};

			Bytes read(LibMC::Impl::IStreamData* data)
			{
				uint64_t size = 0;
				data->GetData(0, &size, nullptr);
				Bytes bytes(size);
				data->GetData(size, nullptr, bytes.data());
				return bytes;
			}

		public:
			std::string getTestGroupName() override { return "MCInterface"; }

			void registerTests() override
			{
				registerTest("VersionAndLifetime", "Acquire and release a wrapped context and check its error record", mandatory, [this]() {
					CTemporaryDatabase database;
					auto model = database.open();
					uint32_t major = 0, minor = 0, micro = 0;
					Wrapper::GetVersion(major, minor, micro);
					assertTrue(major == LIBMC_VERSION_MAJOR && minor == LIBMC_VERSION_MINOR && micro == LIBMC_VERSION_MICRO);
					std::unique_ptr<LibMC::Impl::IMCContext, decltype(&Wrapper::ReleaseInstance)> context(
						Wrapper::CreateMCContext(model), &Wrapper::ReleaseInstance);
					Wrapper::AcquireInstance(context.get());
					Wrapper::ReleaseInstance(context.get());
					std::string message;
					assertTrue(!Wrapper::GetLastError(context.get(), message));
					context->RegisterErrorMessage("fixture");
					assertTrue(Wrapper::GetLastError(context.get(), message) && message == "fixture");
					context->ClearErrorMessages();
					assertTrue(!Wrapper::GetLastError(context.get(), message) && message.empty());
				});
				registerTest("LibraryRegistration", "Resolve library and resource paths without loading the driver", mandatory, [this]() {
					CContext f;
					f.context.RegisterLibraryPath("sensor", "module", "resources");
					assertTrue(f.system()->getLibraryPath("sensor") == "module" && f.system()->getLibraryResourcePath("sensor") == "resources");
					expectError(LIBMC_ERROR_LIBRARYPATHNOTFOUND, [&]() { f.system()->getLibraryPath("notregistered"); });
				});
				registerTest("MissingPlugin", "Report a library load failure without registering the instance", mandatory, [this]() {
					CContext f;
					auto missing = (f.database.path() / "absent.plugin").string();
					f.context.RegisterLibraryPath("missing", missing, "");
					auto xml = machine();
					xml.replace(xml.find("fixture"), 7, "missing");
					expectError(LIBMC_ERROR_COULDNOTLOADPLUGIN, [&]() { f.load(xml); });
					assertTrue(!f.context.findMachineInstance("main", false));
				});
				registerTest("TempDirectory", "Preserve the previous driver directory when an empty path is supplied", mandatory, [this]() {
					CContext f;
					auto path = f.database.path().string();
					f.context.SetTempBasePath(path);
					expectError(LIBMC_ERROR_TEMPBASEPATHEMPTY, [&]() { f.context.SetTempBasePath(""); });
					assertTrue(f.system()->driverHandler()->getTempBasePath() == path);
				});
				registerTest("PackageResources", "Serve the exact bytes loaded into the client and documentation routes", mandatory, [this]() {
					CContext f;
					f.load();
					auto path = f.system()->getLibraryResourcePath("core");
					f.context.LoadClientPackage(path);
					f.context.LoadAPIDocumentation(path);
					auto resources = f.system()->uiHandler()->getCoreResourcePackage();
					auto resource = resources->getEntry(0);
					Bytes expected;
					resources->readEntry(resource->getName(), expected);
					assertTrue(!expected.empty());
					for (const std::string prefix : {"/", "/docs/"}) {
						RequestHandler handler(f.context.CreateAPIRequestHandler(prefix + resource->getName(), "GET", ""));
						uint32_t code = 0;
						std::string type;
						handler->Handle(0, nullptr, type, code);
						assertTrue(code == 200 && type == resource->getContentType());
						Bytes data(expected.size());
						uint64_t size = 0;
						handler->GetResultData(data.size(), &size, data.data());
						assertTrue(data == expected && size == expected.size());
					}
				});
				registerTest("LogRouting", "Write and retrieve messages with subsystem and severity intact", mandatory, [this]() {
					CContext f;
					auto logger = f.system()->getLoggerInstance();
					auto first = logger->getLogMessageHeadID();
					f.context.Log("fatal", LibMC::eLogSubSystem::System, LibMC::eLogLevel::FatalError);
					f.context.Log("critical", LibMC::eLogSubSystem::System, LibMC::eLogLevel::CriticalError);
					f.context.Log("network", LibMC::eLogSubSystem::Network, LibMC::eLogLevel::Message);
					f.context.Log("system", LibMC::eLogSubSystem::System, LibMC::eLogLevel::Warning);
					f.context.Log("testing", LibMC::eLogSubSystem::Testing, LibMC::eLogLevel::Info);
					f.context.Log("debug", LibMC::eLogSubSystem::System, LibMC::eLogLevel::Debug);
					f.context.Log("ack", LibMC::eLogSubSystem::System, LibMC::eLogLevel::UserAcknowledge);
					f.context.Log("unknown", LibMC::eLogSubSystem::System, LibMC::eLogLevel::Unknown);
					std::map<std::string, AMC::eLogLevel> expected = {
						{"fatal", AMC::eLogLevel::FatalError}, {"critical", AMC::eLogLevel::CriticalError},
						{"network", AMC::eLogLevel::Message}, {"system", AMC::eLogLevel::Warning},
						{"testing", AMC::eLogLevel::Info}, {"debug", AMC::eLogLevel::Debug},
						{"ack", AMC::eLogLevel::Message}, {"unknown", AMC::eLogLevel::Unknown}
					};
					std::vector<AMC::CLoggerEntry> entries;
					logger->retrieveLogMessages(entries, first, logger->getLogMessageHeadID(), AMC::eLogLevel::Unknown);
					for (auto& entry : entries) {
						auto message = entry.getMessage();
						assertTrue(entry.getSubSystem() == ((message == "testing" || message == "network") ? message : "system"));
						assertTrue(entry.getlogLevel() == expected.at(message));
						expected.erase(message);
					}
					assertTrue(expected.empty());
				});
				registerTest("Authorization", "Reject missing credentials, malformed authorization and invalid methods", mandatory, [this]() {
					CContext f;
					f.load();
					for (const std::string auth : {"", "short", "Basic unexpected"})
						expectError(LIBMC_ERROR_INVALIDAUTHORIZATION, [&]() { RequestHandler request(f.context.CreateAPIRequestHandler("/api/users", "GET", auth)); });
					expectError(LIBMC_ERROR_INVALIDAPIREQUESTTYPE, [&]() { RequestHandler request(f.context.CreateAPIRequestHandler("/api/setup", "XYZ", "")); });
				});
				registerTest("RequestOrder", "Reject response access before handling and duplicate handling", mandatory, [this]() {
					CContext f;
					f.load();
					RequestHandler request(f.context.CreateAPIRequestHandler("/api/version", "GET", ""));
					expectError(LIBMC_ERROR_APIREQUESTNOTHANDLED, [&]() { request->HasStreamResult(); });
					expectError(LIBMC_ERROR_APIREQUESTNOTHANDLED, [&]() { request->GetResultData(0, nullptr, nullptr); });
					expectError(LIBMC_ERROR_APIREQUESTNOTHANDLED, [&]() { request->GetContentDispositionName(); });
					uint32_t fields = 1, code = 0;
					std::string type;
					assertTrue(!request->ExpectsFormData(fields) && fields == 0 && !request->ExpectsRawBody());
					request->SetClientAddress("127.0.0.1");
					request->Handle(0, nullptr, type, code);
					assertTrue(code == 200 && !request->HasStreamResult());
					expectError(LIBMC_ERROR_APIREQUESTALREADYHANDLED, [&]() { request->Handle(0, nullptr, type, code); });
					expectError(LIBMC_ERROR_NOSTREAMRESULT, [&]() { request->FinishStreamResult(false); });
				});
				registerTest("ResponseBuffer", "Return the exact required size and reject short response buffers", mandatory, [this]() {
					CContext f;
					f.load();
					RequestHandler request(f.context.CreateAPIRequestHandler("/api/version", "GET", ""));
					uint32_t code = 0;
					std::string type;
					request->Handle(0, nullptr, type, code);
					uint64_t size = 0;
					request->GetResultData(0, &size, nullptr);
					assertTrue(code == 200 && size > 1);
					Bytes data(size, 0);
					expectError(LIBMC_ERROR_BUFFERTOOSMALL, [&]() { request->GetResultData(size - 1, nullptr, data.data()); });
					assertTrue(data.front() == 0);
					request->GetResultData(size, nullptr, data.data());
					rapidjson::Document json;
					json.Parse(reinterpret_cast<const char*>(data.data()), data.size());
					assertTrue(textField(json, "protocol") == "com.autodesk.machinecontrol.version");
				});
				registerTest("UnknownStream", "Return an inactive connection for an unregistered identifier", mandatory, [this]() {
					CContext f;
					Connection stream(f.context.CreateStreamConnection(Utils::createUUID()));
					assertTrue(!stream->IsActive() && stream->GetStreamType() == LibMC::eStreamConnectionType::Unknown);
					assertTrue(stream->GetIdleDelay() > 0 && !Content(stream->GetNewContent()));
				});
				registerTest("VideoFrames", "Deliver a JPEG once per frame version and protect the receive buffer", mandatory, [this]() {
					CContext f;
					auto video = f.system()->getStreamRegistryInstance()->createVideoStream(4, 4, 40000, 200000, 80000);
					Connection stream(f.context.CreateStreamConnection(video->getUUID()));
					assertTrue(stream->IsActive() && stream->GetStreamType() == LibMC::eStreamConnectionType::JPEGImageStream);
					assertTrue(stream->GetIdleDelay() == 20 && !Content(stream->GetNewContent()));
					Bytes pixels(4 * 4 * 3, 125);
					video->pushFrame(pixels.data(), static_cast<uint32_t>(pixels.size()));
					Content frame(stream->GetNewContent());
					assertTrue(frame && frame->GetMIMEType() == "image/jpeg");
					Bytes expected;
					assertTrue(video->getLatestJPEGFrame(expected) && !expected.empty());
					uint8_t sentinel = 42;
					expectError(LIBMC_ERROR_BUFFERTOOSMALL, [&]() { frame->GetData(0, nullptr, &sentinel); });
					assertTrue(sentinel == 42 && read(frame.get()) == expected);
					assertTrue(!Content(stream->GetNewContent()));
					video->pushFrame(pixels.data(), static_cast<uint32_t>(pixels.size()));
					assertTrue(bool(Content(stream->GetNewContent())));
				});
				registerTest("StreamOwnership", "Keep a connected source alive after registry removal until disconnect", mandatory, [this]() {
					CContext f;
					auto registry = f.system()->getStreamRegistryInstance();
					auto video = registry->createVideoStream(2, 2, 250000, 500000, 500000);
					auto id = video->getUUID();
					std::weak_ptr<AMC::CVideoStreamInstance> retained = video;
					Connection stream(f.context.CreateStreamConnection(id));
					registry->removeStream(id);
					video.reset();
					assertTrue(!retained.expired() && stream->IsActive() && stream->GetIdleDelay() == 100);
					Connection missing(f.context.CreateStreamConnection(id));
					assertTrue(!missing->IsActive());
					stream.reset();
					assertTrue(retained.expired());
				});
				registerTest("EventTickets", "Reject direct access and require a single-use ticket for event streams", mandatory, [this]() {
					CContext f;
					auto events = std::make_shared<CEvents>(Utils::createUUID());
					auto registry = f.system()->getStreamRegistryInstance();
					registry->registerStream(events);
					Connection direct(f.context.CreateStreamConnection(events->getUUID()));
					assertTrue(!direct->IsActive());
					auto ticket = registry->createStreamTicket(events->getUUID(), "client", f.system()->getAbsoluteTimeStamp(), 60000000);
					Connection first(f.context.CreateStreamConnection(ticket)), replay(f.context.CreateStreamConnection(ticket));
					assertTrue(first->IsActive() && !replay->IsActive());
					assertTrue(first->GetStreamType() == LibMC::eStreamConnectionType::JSONEventStream && first->GetIdleDelay() == 0);
					events->endStream();
					assertTrue(!first->IsActive());
				});
				registerTest("EventResume", "Pass a resume cursor and client ID to the stream and lock the cursor on first read", mandatory, [this]() {
					CContext f;
					auto events = std::make_shared<CEvents>(Utils::createUUID());
					auto registry = f.system()->getStreamRegistryInstance();
					registry->registerStream(events);
					auto ticket = registry->createStreamTicket(events->getUUID(), "reader", f.system()->getAbsoluteTimeStamp(), 60000000);
					Connection stream(f.context.CreateStreamConnection(ticket));
					stream->SetResumeEventID(41);
					Content event(stream->GetNewContent());
					assertTrue(event && event->GetMIMEType() == "text/event-stream");
					auto bytes = read(event.get());
					assertTrue(std::string(bytes.begin(), bytes.end()) == "event: change\nid: 42\ndata: reader\n\n");
					expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { stream->SetResumeEventID(0); });
					assertTrue(!Content(stream->GetNewContent()));
				});
			}
		};
	}

	void CUnitTests::registerContextTests()
	{
		registerTestGroup(std::make_shared<CInterfaceTests>());
		registerTestGroup(std::make_shared<CAccessTests>());
		registerTestGroup(std::make_shared<CParameterTests>());
		registerTestGroup(std::make_shared<CLifecycleTests>());
		registerTestGroup(std::make_shared<CConfigurationTests>());
	}
}
