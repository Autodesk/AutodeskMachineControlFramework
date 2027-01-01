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

#include "amc_unittests_configurationfixture.hpp"
#include "amc_unittests_scriptedmachine.hpp"
#include "amc_unittests_manualclock.hpp"
#include "amc_api_auth.hpp"
#include "amc_enumdefinition.hpp"
#include "amc_ui_frontendstate.hpp"
#include "amc_ui_handler.hpp"
#include "libmcenv_enumeration.hpp"
#include "libmcenv_scalarfunction.hpp"
#include "libmcenv_uuidlist.hpp"

#include <limits>

namespace AMCUnitTest {
	namespace {
		using Status = LibMCEnv::eEnumerationOptionStatus;
		using Type = LibMCEnv::eParameterDataType;
		using Trend = AMC::eScalarFunctionMonotonicity;
		using Outside = AMC::eScalarFunctionExtrapolation;
		using Between = AMC::eScalarFunctionInterpolation;

		AMC::PEnumDefinition modes()
		{
			using Option = AMC::eEnumOptionStatus;
			auto mode = std::make_shared<AMC::CEnumDefinition>("mode", "Travel mode");
			mode->addOption("run", "Normal travel", Option::Active, "", "");
			mode->addOption("fast", "Rapid", Option::Active, "", "");
			mode->addOption("slow", "Legacy", Option::Deprecated, "", "Use run");
			mode->addOption("old", "", Option::Retired, "slowpath", "");
			mode->addOption("slowpath", "", Option::Retired, "run", "");
			mode->finalize();
			return mode;
		}

		struct CParameterFixture : CConfigurationFixture {
			static constexpr const char* a = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa";
			static constexpr const char* upper = "AAAAAAAA-AAAA-4AAA-8AAA-AAAAAAAAAAAA";
			static constexpr const char* b = "bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbbb";
			static constexpr const char* c = "cccccccc-cccc-4ccc-8ccc-cccccccccccc";
			AMC::PParameterGroup job = parameters->addGroup("job", "Job");
			AMC::PEnumDefinition mode = modes();

			CParameterFixture()
			{
				auto data = system()->stateMachineData();
				data->registerParameterHandler("main", parameters, clock);
				data->addEnumDefinition(mode);
				job->setJournal(nullptr, "main");
				job->addNewStringParameter("text", "Text", "run");
				job->addNewEnumParameter("mode", "Mode", mode, "run");
				job->addNewUUIDListParameter("parts", "Parts", std::make_shared<AMC::CUUIDListDefinition>(true, 0, 2));
			}

			void addCurve(Between interpolation = Between::Linear, Outside extrapolation = Outside::Clamp,
				Trend trend = Trend::None, bool falling = false)
			{
				auto definition = std::make_shared<AMC::CScalarFunctionDefinition>();
				definition->setInterpolation(interpolation);
				definition->setExtrapolation(extrapolation);
				definition->setMonotonicity(trend, 0);
				definition->setYLimits(true, 0, true, 20);
				if (falling)
					definition->setDefaultPoints({{0, 15}, {1, 5}, {2, 0}});
				else
					definition->setDefaultPoints({{0, 0}, {1, 5}, {2, 15}});
				job->addNewScalarFunctionParameter("power", "Power", definition);
			}

			void addLens(const std::string& mapping = schema)
			{
				job->addNewAssetParameter("lens", "Lens", std::make_shared<AMC::CAssetDefinition>("correction", ".ct5", 4, ""));
				if (!mapping.empty())
					job->setParameterConfigurationMapping("lens", mapping, "Lens");
			}

			auto installLens(const Bytes& data = payload())
			{
				auto item = asset(data);
				job->setParameterValueByName("lens", item->GetUUID());
				return item;
			}

			auto parts() { return own(state.GetUUIDListParameter("job", "parts")); }
			auto lens() { return own(state.GetAssetParameter("job", "lens")); }
			auto power() { return own(state.GetScalarFunctionParameter("job", "power")); }
			auto options() { return own(state.GetEnumeration("mode")); }
			auto list(std::initializer_list<std::string> ids)
			{
				auto result = own(state.CreateUUIDList());
				for (const auto& id : ids)
					result->Add(id);
				return result;
			}
			void store(std::initializer_list<std::string> ids)
			{
				state.SetUUIDListParameter("job", "parts", list(ids).get());
			}
		};

		struct CParameterMachine : CSystemFixture {
			std::shared_ptr<CManualClock> timer;
			CStateMachineFixture driver{*this, "controller"};
			AMC::PParameterGroup job = driver.machine.getParameterHandler()->addGroup("job", "Job");

			explicit CParameterMachine(std::shared_ptr<CManualClock> source = std::make_shared<CManualClock>())
				: CSystemFixture(source), timer(source)
			{
				auto mode = modes();
				system->stateMachineData()->addEnumDefinition(mode);
				job->setJournal(nullptr, "controller");
				job->addNewEnumParameter("mode", "Mode", mode, "run");
				job->addNewUUIDListParameter("parts", "Parts", std::make_shared<AMC::CUUIDListDefinition>(true, 0, 2));
				driver.initialize();
			}

			template<class F> void step(F action)
			{
				timer->advanceMicroseconds(1000);
				driver.step([&](auto& env) {
					action(env);
					env.SetNextState("run");
				});
				if (!logger->critical.empty())
					throw std::runtime_error(logger->critical.front());
				if (driver.machine.getCurrentStateName() != "run")
					throw std::runtime_error("Parameter callback failed");
			}
		};

		struct CFormFixture : CParameterFixture {
			AMC::PUIFrontendState frontend = std::make_shared<AMC::CUIFrontendState>(system()->uiHandler()->getFrontendDefinition());
			AMC::PAPIAuth auth = std::make_shared<AMC::CAPIAuth>(Utils::createUUID(), std::string(64, 'a'), user, true, frontend);
			LibMCEnv::Impl::CUIEnvironment ui{system()->uiHandler(), Utils::createUUID(), "editor", auth, ""};
			AMC::PParameterGroup field = auth->getLegacyParameterHandler(false)->addGroup("editor", "Editor");

			CFormFixture()
			{
				field->setJournal(nullptr, "ui");
				field->addNewStringParameter("value", "Input", "");
			}

			void bind(const std::string& reference, const std::string& name, const std::string& value)
			{
				field->addNewStringParameter(reference, "Binding", "main.job." + name);
				ui.SetUIProperty("editor", "value", value);
			}

			auto readMode() { return ui.GetUIPropertyAsEnum("editor", "value"); }
			auto readParts() { return own(ui.GetUIPropertyAsUUIDList("editor", "value")); }
			auto readPower() { return own(ui.GetUIPropertyAsScalarFunction("editor", "value")); }
		};
	}

	class CEnumerationSDKTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "EnumerationSDK"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("Catalog", "Find the travel mode catalog", mandatory, [this]() {
				CParameterFixture f;
				auto e = f.options();
				assertTrue(e->GetName() == "mode" && e->GetDescription() == "Travel mode");
			});
			registerTest("CountHistory", "Include historical options", mandatory, [this]() {
				CParameterFixture f;
				assertTrue(f.options()->GetOptionCount() == 5);
			});
			registerTest("FirstOption", "Read the first option as a tuple", mandatory, [this]() {
				CParameterFixture f;
				auto e = f.options();
				std::string value, caption;
				Status status = Status::Retired;
				e->GetOption(0, value, caption, status);
				assertTrue(value == "run" && caption == "Normal travel" && status == Status::Active);
			});
			registerTest("LegacyOption", "Keep the legacy caption", mandatory, [this]() {
				CParameterFixture f;
				std::string value, caption;
				Status status = Status::Active;
				f.options()->GetOption(2, value, caption, status);
				assertTrue(value == "slow" && caption == "Legacy" && status == Status::Deprecated);
			});
			registerTest("FinalOption", "Read the last retired option", mandatory, [this]() {
				CParameterFixture f;
				auto e = f.options();
				std::string value, caption;
				Status status = Status::Active;
				e->GetOption(e->GetOptionCount() - 1, value, caption, status);
				assertTrue(value == "slowpath" && caption == value && status == Status::Retired);
			});
			registerTest("PastEnd", "Keep outputs intact past the end", mandatory, [this]() {
				CParameterFixture f;
				auto e = f.options();
				std::string value = "a", caption = "b";
				Status status = Status::Deprecated;
				expectSDKError(LIBMCENV_ERROR_INVALIDENUMOPTIONINDEX, [&]() {
					e->GetOption(e->GetOptionCount(), value, caption, status);
				});
				assertTrue(value == "a" && caption == "b" && status == Status::Deprecated);
			});
			registerTest("ExactKey", "Distinguish keys from labels", mandatory, [this]() {
				CParameterFixture f;
				auto e = f.options();
				assertTrue(e->HasOption("fast") && !e->HasOption("Rapid") && !e->HasOption("FAST"));
			});
			registerTest("RetiredKnown", "Distinguish history from selection", mandatory, [this]() {
				CParameterFixture f;
				auto e = f.options();
				assertTrue(e->HasOption("old") && e->GetOptionStatus("old") == Status::Retired);
			});
			registerTest("ActiveStatus", "Read status by stable key", mandatory, [this]() {
				CParameterFixture f;
				auto e = f.options();
				assertTrue(e->GetOptionStatus("fast") == Status::Active && e->GetOptionCaption("fast") == "Rapid");
			});
			registerTest("DeprecatedStatus", "Expose a deprecated option by name", mandatory, [this]() {
				CParameterFixture f;
				auto e = f.options();
				assertTrue(e->GetOptionStatus("slow") == Status::Deprecated && e->ResolveValue("slow") == "slow");
			});
			registerTest("ReplacementChain", "Follow two replacements", mandatory, [this]() {
				CParameterFixture f;
				assertTrue(f.options()->ResolveValue("old") == "run");
			});
			registerTest("Idempotent", "Resolve an active key twice", mandatory, [this]() {
				CParameterFixture f;
				auto e = f.options();
				auto key = e->ResolveValue("fast");
				assertTrue(key == "fast" && e->ResolveValue(key) == key);
			});
			registerTest("UnknownStatus", "Reject an unknown status query", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDENUMVALUE, [&]() {
					f.options()->GetOptionStatus("turbo");
				});
			});
			registerTest("UnknownCaption", "Reject an unknown caption query", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDENUMVALUE, [&]() {
					f.options()->GetOptionCaption("");
				});
			});
			registerTest("UnknownResolution", "Reject an unknown migration key", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDENUMVALUE, [&]() {
					f.options()->ResolveValue("turbo");
				});
			});
			registerTest("MissingCatalog", "Report a missing catalog", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_ENUMERATIONNOTFOUND, [&]() {
					own(f.state.GetEnumeration("absent"));
				});
			});
			registerTest("NullDefinition", "Reject a missing definition", mandatory, [this]() {
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() {
					LibMCEnv::Impl::CEnumeration empty(nullptr);
				});
			});
			registerTest("IndependentHandles", "Release one catalog handle", mandatory, [this]() {
				CParameterFixture f;
				auto first = f.options();
				auto second = f.options();
				first.reset();
				assertTrue(second->GetOptionCaption("run") == "Normal travel");
			});
		}
	};

	class CEnumParameterSDKTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "EnumParameterSDK"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("SelectActive", "Switch to rapid travel", mandatory, [this]() {
				CParameterFixture f;
				f.state.SetEnumParameter("job", "mode", "fast");
				assertTrue(f.state.GetEnumParameter("job", "mode") == "fast");
			});
			registerTest("DeclaredDefault", "Read the declared starting mode", mandatory, [this]() {
				CParameterFixture f;
				assertTrue(f.state.GetEnumParameter("job", "mode") == "run");
			});
			registerTest("ParameterType", "Distinguish an enum from text", mandatory, [this]() {
				CParameterFixture f;
				assertTrue(f.state.GetParameterGroupParameterType("job", "mode") == Type::Enum);
				assertTrue(f.state.GetParameterGroupParameterType("job", "text") == Type::String);
			});
			registerTest("Compare", "Compare two selectable values", mandatory, [this]() {
				CParameterFixture f;
				assertTrue(f.state.EnumParameterIs("job", "mode", "run"));
				assertTrue(!f.state.EnumParameterIs("job", "mode", "fast"));
			});
			registerTest("RetiredWrite", "Refuse a retired selection", mandatory, [this]() {
				CParameterFixture f;
				f.state.SetEnumParameter("job", "mode", "fast");
				expectSDKError(LIBMCENV_ERROR_ENUMOPTIONRETIRED, [&]() {
					f.state.SetEnumParameter("job", "mode", "old");
				});
				assertTrue(f.state.EnumParameterIs("job", "mode", "fast"));
			});
			registerTest("InvalidWrite", "Reject an unknown option", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDENUMVALUE, [&]() {
					f.state.SetEnumParameter("job", "mode", "turbo");
				});
				assertTrue(f.job->getParameterValueByName("mode") == "run");
			});
			registerTest("RetiredCompare", "Reject a retired comparison", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_ENUMOPTIONRETIRED, [&]() {
					f.state.EnumParameterIs("job", "mode", "old");
				});
			});
			registerTest("InvalidCompare", "Catch a typo in a comparison", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDENUMVALUE, [&]() {
					f.state.EnumParameterIs("job", "mode", "RUN");
				});
			});
			registerTest("LegacyWrite", "Preserve a legacy machine choice", mandatory, [this]() {
				CParameterFixture f;
				f.state.SetEnumParameter("job", "mode", "slow");
				assertTrue(f.state.EnumParameterIs("job", "mode", "slow"));
			});
			registerTest("WarnOnce", "Warn once per parameter path", mandatory, [this]() {
				CParameterFixture f;
				auto log = f.system()->getLoggerInstance();
				auto first = log->getLogMessageHeadID();
				for (auto value : {"slow", "run", "slow"})
					f.state.SetEnumParameter("job", "mode", value);
				std::vector<AMC::CLoggerEntry> entries;
				log->retrieveLogMessages(entries, first, log->getLogMessageHeadID(), AMC::eLogLevel::Unknown);
				assertTrue(entries.size() == 1 && entries.front().getlogLevel() == AMC::eLogLevel::Warning);
				auto message = entries.front().getMessage();
				assertTrue(message.find("main.job.mode") != std::string::npos);
				assertTrue(message.find("mode.slow") != std::string::npos);
			});
			registerTest("DistinctWarnings", "Warn for each independent field", mandatory, [this]() {
				CParameterFixture f;
				f.job->addNewEnumParameter("backup", "Backup", f.mode, "run");
				auto log = f.system()->getLoggerInstance();
				auto first = log->getLogMessageHeadID();
				f.state.SetEnumParameter("job", "mode", "slow");
				f.state.SetEnumParameter("job", "backup", "slow");
				assertTrue(log->getLogMessageHeadID() == first + 2);
			});
			registerTest("MissingGroup", "Name an absent group", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_PARAMETERGROUPNOTFOUND, [&]() {
					f.state.GetEnumParameter("absent", "mode");
				});
			});
			registerTest("MissingField", "Reject an undeclared field", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_PARAMETERNOTFOUND, [&]() {
					f.state.SetEnumParameter("job", "absent", "run");
				});
				assertTrue(!f.job->hasParameter("absent"));
			});
			registerTest("TextRead", "Reject a string as an enum", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTANENUM, [&]() {
					f.state.GetEnumParameter("job", "text");
				});
			});
			registerTest("TextWrite", "Protect a plain string from enum writes", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTANENUM, [&]() {
					f.state.SetEnumParameter("job", "text", "fast");
				});
				assertTrue(f.job->getParameterValueByName("text") == "run");
			});
			registerTest("TextCompare", "Check the declaration before comparison", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTANENUM, [&]() {
					f.state.EnumParameterIs("job", "text", "run");
				});
			});
		}
	};

	class CScalarFunctionSDKTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ScalarFunctionSDK"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ShortY", "Reject both arrays together", mandatory, [this]() {
				CParameterFixture f;
				auto curve = f.curve();
				double x[] = {-1, -1, -1}, y[] = {-2, -2};
				uint64_t nx = 0, ny = 0;
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() {
					curve->GetPoints(3, &nx, x, 2, &ny, y);
				});
				assertTrue(nx == 3 && ny == 3);
				assertTrue(x[0] == -1 && x[1] == -1 && x[2] == -1 && y[0] == -2 && y[1] == -2);
			});
			registerTest("Coordinates", "Read a calibration point", mandatory, [this]() {
				CParameterFixture f;
				auto curve = f.curve();
				double x = -1, y = -1;
				curve->GetPoint(1, x, y);
				assertTrue(curve->GetPointCount() == 3 && x == 1 && y == 5);
			});
			registerTest("PointIndex", "Reject the first missing point", mandatory, [this]() {
				CParameterFixture f;
				auto curve = f.curve();
				double x = 7, y = 8;
				expectSDKError(LIBMCENV_ERROR_INVALIDSCALARFUNCTIONPOINTINDEX, [&]() {
					curve->GetPoint(3, x, y);
				});
				assertTrue(x == 7 && y == 8);
			});
			registerTest("QuerySizes", "Size both arrays before allocation", mandatory, [this]() {
				CParameterFixture f;
				uint64_t nx = 0, ny = 0;
				f.curve()->GetPoints(0, &nx, nullptr, 0, &ny, nullptr);
				assertTrue(nx == 3 && ny == 3);
			});
			registerTest("BulkRead", "Keep coordinate pairs aligned", mandatory, [this]() {
				CParameterFixture f;
				double x[4] = {9, 9, 9, 9}, y[4] = {8, 8, 8, 8};
				f.curve()->GetPoints(4, nullptr, x, 4, nullptr, y);
				assertTrue(x[0] == 0 && x[1] == 1 && x[2] == 2 && x[3] == 9);
				assertTrue(y[0] == 0 && y[1] == 5 && y[2] == 15 && y[3] == 8);
			});
			registerTest("SingleAxis", "Read only one axis", mandatory, [this]() {
				CParameterFixture f;
				uint64_t nx = 0;
				double y[3] = {};
				f.curve()->GetPoints(0, &nx, nullptr, 3, nullptr, y);
				assertTrue(nx == 3 && y[0] == 0 && y[1] == 5 && y[2] == 15);
			});
			registerTest("ShortX", "Reject an undersized first array", mandatory, [this]() {
				CParameterFixture f;
				double x[2] = {1, 2}, y[3] = {3, 4, 5};
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() {
					f.curve()->GetPoints(2, nullptr, x, 3, nullptr, y);
				});
				assertTrue(x[0] == 1 && x[1] == 2 && y[0] == 3 && y[1] == 4 && y[2] == 5);
			});
			registerTest("DomainRange", "Find the interior peak", mandatory, [this]() {
				CParameterFixture f;
				double x[] = {-2, 0, 4}, y[] = {1, 9, -3};
				auto curve = own(f.state.CreateScalarFunction(3, x, 3, y));
				double lo = 0, hi = 0;
				curve->GetDomain(lo, hi);
				assertTrue(lo == -2 && hi == 4);
				curve->GetRange(lo, hi);
				assertTrue(lo == -3 && hi == 9);
			});
			registerTest("Linear", "Use the local slope", mandatory, [this]() {
				CParameterFixture f;
				auto curve = f.curve();
				assertTrue(curve->GetInterpolation() == LibMCEnv::eScalarFunctionInterpolation::Linear);
				assertTrue(curve->Evaluate(0.5) == 2.5 && curve->Evaluate(1.5) == 10);
			});
			registerTest("Clamp", "Hold the nearest endpoint", mandatory, [this]() {
				CParameterFixture f;
				auto curve = f.curve();
				assertTrue(curve->GetExtrapolation() == LibMCEnv::eScalarFunctionExtrapolation::Clamp);
				assertTrue(curve->Evaluate(-1) == 0 && curve->Evaluate(3) == 15);
			});
			registerTest("Step", "Switch exactly at the knot", mandatory, [this]() {
				CParameterFixture f;
				f.addCurve(Between::Step);
				auto curve = f.power();
				assertTrue(curve->GetInterpolation() == LibMCEnv::eScalarFunctionInterpolation::Step);
				assertTrue(curve->Evaluate(0.99) == 0 && curve->Evaluate(1) == 5 && curve->Evaluate(2) == 15);
			});
			registerTest("Extend", "Extend each boundary slope", mandatory, [this]() {
				CParameterFixture f;
				f.addCurve(Between::Linear, Outside::Linear);
				auto curve = f.power();
				assertTrue(curve->GetExtrapolation() == LibMCEnv::eScalarFunctionExtrapolation::Linear);
				assertTrue(curve->Evaluate(-1) == -5 && curve->Evaluate(3) == 25);
			});
			registerTest("DomainError", "Stop at the declared domain", mandatory, [this]() {
				CParameterFixture f;
				f.addCurve(Between::Linear, Outside::Error);
				auto curve = f.power();
				assertTrue(curve->GetExtrapolation() == LibMCEnv::eScalarFunctionExtrapolation::Error);
				assertTrue(curve->Evaluate(2) == 15);
				expectSDKError(LIBMCENV_ERROR_SCALARFUNCTIONVALUEOUTOFDOMAIN, [&]() {
					curve->Evaluate(3);
				});
			});
			registerTest("Inverse", "Recover the input on a rising curve", mandatory, [this]() {
				CParameterFixture f;
				auto curve = f.curve();
				assertTrue(curve->GetMonotonicity() == LibMCEnv::eScalarFunctionMonotonicity::None);
				assertTrue(curve->IsInvertible() && curve->EvaluateInverse(10) == 1.5);
			});
			registerTest("FallingInverse", "Invert a falling calibration", mandatory, [this]() {
				CParameterFixture f;
				f.addCurve(Between::Linear, Outside::Clamp, Trend::StrictlyDecreasing, true);
				auto curve = f.power();
				assertTrue(curve->GetMonotonicity() == LibMCEnv::eScalarFunctionMonotonicity::StrictlyDecreasing);
				assertTrue(curve->EvaluateInverse(10) == 0.5 && curve->EvaluateInverse(-1) == 2);
			});
			registerTest("Trend", "Preserve a declared trend", mandatory, [this]() {
				CParameterFixture f;
				f.addCurve(Between::Linear, Outside::Clamp, Trend::Increasing);
				CParameterFixture strict;
				strict.addCurve(Between::Linear, Outside::Clamp, Trend::StrictlyIncreasing);
				assertTrue(f.power()->GetMonotonicity() == LibMCEnv::eScalarFunctionMonotonicity::Increasing);
				assertTrue(strict.power()->GetMonotonicity() == LibMCEnv::eScalarFunctionMonotonicity::StrictlyIncreasing);
			});
			registerTest("InverseLimit", "Reject inverse extrapolation", mandatory, [this]() {
				CParameterFixture f;
				f.addCurve(Between::Linear, Outside::Error, Trend::Decreasing, true);
				auto curve = f.power();
				assertTrue(curve->GetMonotonicity() == LibMCEnv::eScalarFunctionMonotonicity::Decreasing);
				expectSDKError(LIBMCENV_ERROR_SCALARFUNCTIONVALUEOUTOFDOMAIN, [&]() {
					curve->EvaluateInverse(16);
				});
			});
			registerTest("Flat", "Reject a nonunique inverse", mandatory, [this]() {
				CParameterFixture f;
				double x[] = {0, 1}, y[] = {5, 5};
				auto curve = own(f.state.CreateScalarFunction(2, x, 2, y));
				assertTrue(!curve->IsInvertible());
				expectSDKError(LIBMCENV_ERROR_SCALARFUNCTIONNOTINVERTIBLE, [&]() {
					curve->EvaluateInverse(5);
				});
			});
			registerTest("Singleton", "Keep a single point constant", mandatory, [this]() {
				CParameterFixture f;
				double x = 2, y = 7;
				auto curve = own(f.state.CreateScalarFunction(1, &x, 1, &y));
				assertTrue(curve->Evaluate(2) == 7 && curve->Evaluate(100) == 7 && !curve->IsInvertible());
			});
			registerTest("FiniteInputs", "Reject nonfinite queries", mandatory, [this]() {
				CParameterFixture f;
				auto curve = f.curve();
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() {
					curve->Evaluate(std::numeric_limits<double>::quiet_NaN());
				});
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() {
					curve->EvaluateInverse(std::numeric_limits<double>::infinity());
				});
			});
			registerTest("NoPoints", "Reject missing point storage", mandatory, [this]() {
				CParameterFixture f;
				double p = 1;
				expectSDKError(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, [&]() {
					own(f.state.CreateScalarFunction(0, nullptr, 0, nullptr));
				});
				expectSDKError(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, [&]() {
					own(f.state.CreateScalarFunction(1, nullptr, 1, &p));
				});
				expectSDKError(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, [&]() {
					own(f.state.CreateScalarFunction(1, &p, 1, nullptr));
				});
			});
			registerTest("UnequalAxes", "Require paired arrays", mandatory, [this]() {
				CParameterFixture f;
				double x[] = {0, 1}, y = 2;
				expectSDKError(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, [&]() {
					own(f.state.CreateScalarFunction(2, x, 1, &y));
				});
			});
			registerTest("Capacity", "Enforce the point ceiling", mandatory, [this]() {
				CParameterFixture f;
				std::vector<double> x(AMC_SCALARFUNCTION_MAXPOINTS + 1);
				for (size_t i = 0; i < x.size(); ++i)
					x[i] = static_cast<double>(i);
				auto n = x.size() - 1;
				assertTrue(own(f.state.CreateScalarFunction(n, x.data(), n, x.data()))->GetPointCount() == n);
				expectSDKError(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, [&]() {
					own(f.state.CreateScalarFunction(n + 1, x.data(), n + 1, x.data()));
				});
			});
			registerTest("DuplicateX", "Reject a vertical segment", mandatory, [this]() {
				CParameterFixture f;
				double x[] = {1, 1}, y[] = {2, 3};
				expectSDKError(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, [&]() {
					own(f.state.CreateScalarFunction(2, x, 2, y));
				});
			});
			registerTest("NonfinitePoint", "Reject an infinite sample", mandatory, [this]() {
				CParameterFixture f;
				double x = 0, y = std::numeric_limits<double>::infinity();
				expectSDKError(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, [&]() {
					own(f.state.CreateScalarFunction(1, &x, 1, &y));
				});
			});
			registerTest("Serialization", "Restore a curve from its JSON", mandatory, [this]() {
				CParameterFixture f;
				f.addCurve();
				auto json = f.curve()->ToJSON();
				f.job->setParameterValueByName("power", json);
				auto restored = f.power();
				assertTrue(restored->ToJSON() == json && restored->Evaluate(1.5) == 10);
			});
			registerTest("MissingPath", "Distinguish a missing group from a missing curve", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_PARAMETERGROUPNOTFOUND, [&]() {
					own(f.state.GetScalarFunctionParameter("absent", "power"));
				});
				expectSDKError(LIBMCENV_ERROR_PARAMETERNOTFOUND, [&]() {
					f.power();
				});
			});
			registerTest("WrongType", "Refuse a text calibration", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTASCALARFUNCTION, [&]() {
					own(f.state.GetScalarFunctionParameter("job", "text"));
				});
			});
			registerTest("NullCurve", "Guard the SDK adapter", mandatory, [this]() {
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() {
					LibMCEnv::Impl::CScalarFunction empty(nullptr);
				});
			});
		}
	};

	class CUUIDListParameterSDKTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "UUIDListParameterSDK"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("Ordered", "Preserve the order of selected parts", mandatory, [this]() {
				CParameterFixture f;
				f.store({f.b, f.a});
				auto items = f.parts();
				assertTrue(items->GetUUID(0) == f.b && items->GetUUID(1) == f.a);
			});
			registerTest("EmptyDefault", "Read an empty selection", mandatory, [this]() {
				CParameterFixture f;
				auto items = f.parts();
				assertTrue(items->GetCount() == 0 && items->ToJSON() == "[]");
			});
			registerTest("Normalize", "Normalize UUID spelling", mandatory, [this]() {
				CParameterFixture f;
				auto items = f.list({f.upper});
				assertTrue(items->GetUUID(0) == f.a && items->Contains(f.upper) && items->Contains(f.a));
			});
			registerTest("Duplicate", "Detect a duplicate after normalization", mandatory, [this]() {
				CParameterFixture f;
				auto items = f.list({f.a});
				expectSDKError(LIBMCENV_ERROR_INVALIDUUIDLIST, [&]() {
					items->Add(f.upper);
				});
				assertTrue(items->GetCount() == 1 && items->GetUUID(0) == f.a);
			});
			registerTest("InvalidItems", "Exclude malformed and nil identifiers", mandatory, [this]() {
				CParameterFixture f;
				auto items = f.parts();
				expectSDKError(LIBMCENV_ERROR_INVALIDUUIDLIST, [&]() {
					items->Add("invalid");
				});
				expectSDKError(LIBMCENV_ERROR_INVALIDUUIDLIST, [&]() {
					items->Add(Utils::createEmptyUUID());
				});
				assertTrue(items->GetCount() == 0);
			});
			registerTest("PastEnd", "Check the list index boundary", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDUUIDLISTINDEX, [&]() {
					f.list({f.a})->GetUUID(1);
				});
			});
			registerTest("Remove", "Remove by normalized identity", mandatory, [this]() {
				CParameterFixture f;
				auto items = f.list({f.a, f.b});
				assertTrue(items->Remove(f.upper) && !items->Remove(f.a));
				assertTrue(items->GetCount() == 1 && items->GetUUID(0) == f.b);
			});
			registerTest("InvalidSearch", "Treat malformed searches as misses", mandatory, [this]() {
				CParameterFixture f;
				auto items = f.list({f.a});
				assertTrue(!items->Contains("bad") && !items->Remove("bad") && items->Contains(f.a));
			});
			registerTest("Membership", "Search the persisted list", mandatory, [this]() {
				CParameterFixture f;
				f.store({f.a, f.b});
				assertTrue(f.state.UUIDListParameterContains("job", "parts", f.upper));
				assertTrue(!f.state.UUIDListParameterContains("job", "parts", f.c));
			});
			registerTest("MalformedProbe", "Ignore malformed membership input", mandatory, [this]() {
				CParameterFixture f;
				f.store({f.a});
				assertTrue(!f.state.UUIDListParameterContains("job", "parts", "aaaaaaaa"));
			});
			registerTest("InputOwnership", "Snapshot the caller list on write", mandatory, [this]() {
				CParameterFixture f;
				auto items = f.list({f.a});
				f.state.SetUUIDListParameter("job", "parts", items.get());
				items->Clear();
				assertTrue(items->GetCount() == 0 && f.parts()->Contains(f.a));
			});
			registerTest("OutputOwnership", "Edit a fetched list privately", mandatory, [this]() {
				CParameterFixture f;
				f.store({f.a});
				auto items = f.parts();
				items->Add(f.b);
				assertTrue(items->GetCount() == 2 && f.parts()->GetCount() == 1);
			});
			registerTest("Maximum", "Reject an oversized selection", mandatory, [this]() {
				CParameterFixture f;
				f.store({f.a, f.b});
				auto before = f.parts()->ToJSON();
				expectSDKError(LIBMCENV_ERROR_INVALIDUUIDLIST, [&]() {
					f.store({f.a, f.b, f.c});
				});
				assertTrue(f.parts()->ToJSON() == before);
			});
			registerTest("Minimum", "Protect a required selection", mandatory, [this]() {
				CParameterFixture f;
				auto definition = std::make_shared<AMC::CUUIDListDefinition>(true, 1, 2);
				definition->addDefaultItem(f.a);
				f.job->addNewUUIDListParameter("required", "Required", definition);
				expectSDKError(LIBMCENV_ERROR_INVALIDUUIDLIST, [&]() {
					f.state.SetUUIDListParameter("job", "required", f.list({}).get());
				});
				assertTrue(f.state.UUIDListParameterContains("job", "required", f.a));
			});
			registerTest("Unordered", "Canonicalize an unordered selection", mandatory, [this]() {
				CParameterFixture f;
				auto definition = std::make_shared<AMC::CUUIDListDefinition>(false, 0, 2);
				f.job->addNewUUIDListParameter("set", "Set", definition);
				f.state.SetUUIDListParameter("job", "set", f.list({f.b, f.a}).get());
				auto items = own(f.state.GetUUIDListParameter("job", "set"));
				assertTrue(items->GetUUID(0) == f.a && items->GetUUID(1) == f.b);
			});
			registerTest("NullWrite", "Reject an absent list handle", mandatory, [this]() {
				CParameterFixture f;
				f.store({f.a});
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() {
					f.state.SetUUIDListParameter("job", "parts", nullptr);
				});
				assertTrue(f.parts()->Contains(f.a));
			});
			registerTest("WrongType", "Require a UUID list declaration", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTAUUIDLIST, [&]() {
					own(f.state.GetUUIDListParameter("job", "text"));
				});
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTAUUIDLIST, [&]() {
					f.state.SetUUIDListParameter("job", "text", f.list({}).get());
				});
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTAUUIDLIST, [&]() {
					f.state.UUIDListParameterContains("job", "text", f.a);
				});
			});
			registerTest("NullList", "Reject a missing core list", mandatory, [this]() {
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() {
					LibMCEnv::Impl::CUUIDList empty(nullptr);
				});
			});
		}
	};

	class CAssetParameterSDKTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "AssetParameterSDK"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("Resolve", "Resolve the mapped lens", mandatory, [this]() {
				CParameterFixture f;
				f.addLens();
				auto item = f.installLens();
				assertTrue(f.lens()->GetUUID() == item->GetUUID());
			});
			registerTest("Unset", "Distinguish an empty asset slot", mandatory, [this]() {
				CParameterFixture f;
				f.addLens();
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTSET, [&]() {
					f.lens();
				});
			});
			registerTest("Unmapped", "Require a configuration mapping", mandatory, [this]() {
				CParameterFixture f;
				f.addLens("");
				f.installLens();
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, [&]() {
					f.lens();
				});
			});
			registerTest("UnknownSchema", "Reject an unknown schema", mandatory, [this]() {
				CParameterFixture f;
				f.addLens("com.autodesk.unittest.absent");
				f.installLens();
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, [&]() {
					f.lens();
				});
			});
			registerTest("MissingRecord", "Report a dangling reference", mandatory, [this]() {
				CParameterFixture f;
				f.addLens();
				f.job->setParameterValueByName("lens", f.a);
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, [&]() {
					f.lens();
				});
			});
			registerTest("WrongClass", "Keep masks out of the lens slot", mandatory, [this]() {
				CParameterFixture f;
				f.addLens();
				auto mask = f.asset(f.payload(), "mask");
				f.job->setParameterValueByName("lens", mask->GetUUID());
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETMISMATCH, [&]() {
					f.lens();
				});
			});
			registerTest("ForeignType", "Keep assets inside their schema", mandatory, [this]() {
				CParameterFixture f;
				auto other = own(f.handler->RegisterMachineConfigurationType("com.autodesk.unittest.other", "Other"));
				f.addLens("com.autodesk.unittest.other");
				f.installLens();
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, [&]() {
					f.lens();
				});
			});
			registerTest("Metadata", "Keep identity and ownership together", mandatory, [this]() {
				CParameterFixture f;
				f.addLens();
				f.installLens();
				auto item = f.lens();
				assertTrue(item->GetTypeUUID() == f.type->GetUUID() && item->GetUserUUID() == f.operatorID);
				assertTrue(item->GetAssetClass() == "correction");
			});
			registerTest("BinaryData", "Read the exact correction bytes", mandatory, [this]() {
				CParameterFixture f;
				f.addLens();
				f.installLens();
				auto item = f.lens();
				Bytes data(item->GetSize());
				item->ReadData(data.size(), nullptr, data.data());
				assertTrue(data == f.payload());
			});
			registerTest("Replace", "Retain the old handle across replacement", mandatory, [this]() {
				CParameterFixture f;
				f.addLens();
				f.installLens();
				auto first = f.lens();
				f.installLens({4, 5});
				auto next = f.lens();
				assertTrue(first->GetUUID() != next->GetUUID() && first->GetSize() == 5 && next->GetSize() == 2);
			});
			registerTest("Clear", "Remove an asset reference", mandatory, [this]() {
				CParameterFixture f;
				f.addLens();
				auto original = f.installLens();
				f.job->setParameterValueByName("lens", "");
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTSET, [&]() {
					f.lens();
				});
				assertTrue(original->GetSize() == f.payload().size());
			});
			registerTest("MissingPath", "Distinguish two missing asset paths", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_PARAMETERGROUPNOTFOUND, [&]() {
					own(f.state.GetAssetParameter("absent", "lens"));
				});
				expectSDKError(LIBMCENV_ERROR_PARAMETERNOTFOUND, [&]() {
					f.lens();
				});
			});
			registerTest("WrongType", "Refuse an asset read from text", mandatory, [this]() {
				CParameterFixture f;
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTANASSET, [&]() {
					own(f.state.GetAssetParameter("job", "text"));
				});
			});
		}
	};

	class CUIParameterBindingTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "UIParameterBinding"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ListType", "Reject a list bound to text", mandatory, [this]() {
				CFormFixture f;
				f.bind(AMC_UUIDLIST_UIPARAMETERREFERENCE, "text", "[]");
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTAUUIDLIST, [&]() {
					f.readParts();
				});
			});
			registerTest("CurveType", "Require a calibration declaration", mandatory, [this]() {
				CFormFixture f;
				f.bind(AMC_SCALARFUNCTION_UIPARAMETERREFERENCE, "text", f.curve()->ToJSON());
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTASCALARFUNCTION, [&]() {
					f.readPower();
				});
			});
			registerTest("Catalog", "Look up the form catalog", mandatory, [this]() {
				CFormFixture f;
				auto e = own(f.ui.GetEnumeration("mode"));
				assertTrue(e->GetOptionCaption("fast") == "Rapid" && e->ResolveValue("old") == "run");
			});
			registerTest("MissingCatalog", "Report an unregistered editor catalog", mandatory, [this]() {
				CFormFixture f;
				expectSDKError(LIBMCENV_ERROR_ENUMERATIONNOTFOUND, [&]() {
					own(f.ui.GetEnumeration("absent"));
				});
			});
			registerTest("ActiveChoice", "Preview a new travel mode", mandatory, [this]() {
				CFormFixture f;
				f.bind(AMC_ENUM_UIPARAMETERREFERENCE, "mode", "fast");
				assertTrue(f.readMode() == "fast" && f.state.GetEnumParameter("job", "mode") == "run");
			});
			registerTest("KeepLegacy", "Preserve a deprecated selection", mandatory, [this]() {
				CFormFixture f;
				f.state.SetEnumParameter("job", "mode", "slow");
				f.bind(AMC_ENUM_UIPARAMETERREFERENCE, "mode", "slow");
				assertTrue(f.readMode() == "slow");
			});
			registerTest("NewLegacy", "Block a new deprecated selection", mandatory, [this]() {
				CFormFixture f;
				f.bind(AMC_ENUM_UIPARAMETERREFERENCE, "mode", "slow");
				expectSDKError(LIBMCENV_ERROR_ENUMOPTIONDEPRECATED, [&]() {
					f.readMode();
				});
				assertTrue(f.state.EnumParameterIs("job", "mode", "run"));
			});
			registerTest("Retired", "Refuse a retired form choice", mandatory, [this]() {
				CFormFixture f;
				f.bind(AMC_ENUM_UIPARAMETERREFERENCE, "mode", "old");
				expectSDKError(LIBMCENV_ERROR_ENUMOPTIONRETIRED, [&]() {
					f.readMode();
				});
			});
			registerTest("UnknownChoice", "Catch an edited option key", mandatory, [this]() {
				CFormFixture f;
				f.bind(AMC_ENUM_UIPARAMETERREFERENCE, "mode", "Rapid");
				expectSDKError(LIBMCENV_ERROR_INVALIDENUMVALUE, [&]() {
					f.readMode();
				});
			});
			registerTest("UnboundEnum", "Require an enum reference", mandatory, [this]() {
				CFormFixture f;
				f.ui.SetUIProperty("editor", "value", "run");
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTANENUM, [&]() {
					f.readMode();
				});
			});
			registerTest("TextEnum", "Reject an enum reference to a string", mandatory, [this]() {
				CFormFixture f;
				f.bind(AMC_ENUM_UIPARAMETERREFERENCE, "text", "run");
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTANENUM, [&]() {
					f.readMode();
				});
			});
			registerTest("BadPath", "Reject an incomplete reference", mandatory, [this]() {
				CFormFixture f;
				f.field->addNewStringParameter(AMC_ENUM_UIPARAMETERREFERENCE, "Reference", "main.job");
				expectError(LIBMC_ERROR_INVALIDPARAMETERPATH, [&]() { f.readMode(); });
			});
			registerTest("MissingMachine", "Do not fall back to the local machine", mandatory, [this]() {
				CFormFixture f;
				f.field->addNewStringParameter(AMC_ENUM_UIPARAMETERREFERENCE, "Reference", "other.job.mode");
				expectError(LIBMC_ERROR_STATEMACHINENOTFOUND, [&]() { f.readMode(); });
			});
			registerTest("ListInput", "Read a bounded form selection", mandatory, [this]() {
				CFormFixture f;
				auto input = own(f.ui.CreateUUIDList());
				input->Add(f.b);
				input->Add(f.upper);
				f.bind(AMC_UUIDLIST_UIPARAMETERREFERENCE, "parts", input->ToJSON());
				auto result = f.readParts();
				assertTrue(result->GetUUID(0) == f.b && result->GetUUID(1) == f.a);
			});
			registerTest("UnboundList", "Require a list reference", mandatory, [this]() {
				CFormFixture f;
				f.ui.SetUIProperty("editor", "value", "[]");
				expectSDKError(LIBMCENV_ERROR_PARAMETERISNOTAUUIDLIST, [&]() {
					f.readParts();
				});
			});
			registerTest("ListLimit", "Apply the machine limit to a form", mandatory, [this]() {
				CFormFixture f;
				f.bind(AMC_UUIDLIST_UIPARAMETERREFERENCE, "parts", f.list({f.a, f.b, f.c})->ToJSON());
				expectSDKError(LIBMCENV_ERROR_INVALIDUUIDLIST, [&]() {
					f.readParts();
				});
			});
			registerTest("ListShape", "Reject an object as a list", mandatory, [this]() {
				CFormFixture f;
				f.bind(AMC_UUIDLIST_UIPARAMETERREFERENCE, "parts", "{}");
				expectSDKError(LIBMCENV_ERROR_INVALIDUUIDLIST, [&]() {
					f.readParts();
				});
			});
			registerTest("BoundStep", "Use the bound interpolation rule", mandatory, [this]() {
				CFormFixture f;
				f.addCurve(Between::Step);
				double x[] = {0, 2}, y[] = {0, 10};
				auto input = own(f.ui.CreateScalarFunction(2, x, 2, y));
				f.bind(AMC_SCALARFUNCTION_UIPARAMETERREFERENCE, "power", input->ToJSON());
				assertTrue(input->Evaluate(1) == 5 && f.readPower()->Evaluate(1) == 0);
			});
			registerTest("CurveLimit", "Enforce the bound power ceiling", mandatory, [this]() {
				CFormFixture f;
				f.addCurve();
				double x = 1, y = 21;
				auto input = own(f.ui.CreateScalarFunction(1, &x, 1, &y));
				f.bind(AMC_SCALARFUNCTION_UIPARAMETERREFERENCE, "power", input->ToJSON());
				expectSDKError(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, [&]() {
					f.readPower();
				});
				assertTrue(f.power()->Evaluate(2) == 15);
			});
			registerTest("CurveShape", "Reject malformed curve text", mandatory, [this]() {
				CFormFixture f;
				f.addCurve();
				f.bind(AMC_SCALARFUNCTION_UIPARAMETERREFERENCE, "power", "{");
				expectSDKError(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, [&]() {
					f.readPower();
				});
			});
			registerTest("DirectCurve", "Read a directly declared curve", mandatory, [this]() {
				CFormFixture f;
				auto definition = std::make_shared<AMC::CScalarFunctionDefinition>();
				definition->setInterpolation(Between::Step);
				definition->setDefaultPoints({{0, 2}, {1, 6}});
				f.field->addNewScalarFunctionParameter("local", "Local", definition);
				auto curve = own(f.ui.GetUIPropertyAsScalarFunction("editor", "local"));
				assertTrue(curve->Evaluate(0.5) == 2);
			});
			registerTest("PostedChoice", "Protect the submitted choice from polling", mandatory, [this]() {
				CFormFixture f;
				f.bind(AMC_ENUM_UIPARAMETERREFERENCE, "mode", "run");
				f.ui.capturePostedFormValue("editor", f.field, "fast");
				f.field->setParameterValueByName("value", "run");
				assertTrue(f.readMode() == "fast" && f.field->getParameterValueByName("value") == "run");
			});
		}
	};

	class CParameterIntegrationTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ParameterIntegration"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("TypeParity", "Report the same types to plugins and UI", mandatory, [this]() {
				CFormFixture f;
				f.addCurve();
				f.addLens();
				for (auto name : {"mode", "parts", "power", "lens"}) {
					auto type = f.state.GetParameterGroupParameterType("job", name);
					assertTrue(type != Type::Unknown);
					assertTrue(f.ui.GetMachineParameterGroupParameterType("main", "job", name) == type);
				}
			});
			registerTest("AcceptMode", "Apply an operator choice explicitly", mandatory, [this]() {
				CFormFixture f;
				f.bind(AMC_ENUM_UIPARAMETERREFERENCE, "mode", "fast");
				f.state.SetEnumParameter("job", "mode", f.readMode());
				assertTrue(f.ui.GetMachineParameter("main", "job", "mode") == "fast");
			});
			registerTest("AcceptList", "Pass a form selection to the machine", mandatory, [this]() {
				CFormFixture f;
				auto json = f.list({f.b, f.a})->ToJSON();
				f.bind(AMC_UUIDLIST_UIPARAMETERREFERENCE, "parts", json);
				f.state.SetUUIDListParameter("job", "parts", f.readParts().get());
				assertTrue(f.ui.GetMachineParameter("main", "job", "parts") == json);
			});
			registerTest("RevalidateLegacy", "Recheck the machine after a form opens", mandatory, [this]() {
				CFormFixture f;
				f.state.SetEnumParameter("job", "mode", "slow");
				f.bind(AMC_ENUM_UIPARAMETERREFERENCE, "mode", "slow");
				assertTrue(f.readMode() == "slow");
				f.state.SetEnumParameter("job", "mode", "fast");
				expectSDKError(LIBMCENV_ERROR_ENUMOPTIONDEPRECATED, [&]() {
					f.readMode();
				});
			});
			registerTest("PersistMode", "Activate a saved mode", mandatory, [this]() {
				CFormFixture f;
				f.job->setParameterConfigurationMapping("mode", f.schema, "Mode");
				f.ensure();
				auto edit = f.edit();
				edit->SetStringParameter("Mode", "fast");
				own(edit->CommitAndActivate(f.operatorID, "Travel"));
				assertTrue(f.type->SynchronizeParameters() == 1);
				assertTrue(f.state.EnumParameterIs("job", "mode", "fast"));
			});
			registerTest("ProtectMode", "Validate configuration writes against the catalog", mandatory, [this]() {
				CFormFixture f;
				f.job->setParameterConfigurationMapping("mode", f.schema, "Mode");
				f.ensure();
				auto edit = f.edit();
				expectSDKError(LIBMCENV_ERROR_ENUMOPTIONRETIRED, [&]() {
					edit->SetStringParameter("Mode", "old");
				});
				assertTrue(!edit->HasChanges());
			});
			registerTest("MigrateMode", "Resolve a historical key during sync", mandatory, [this]() {
				CFormFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetStringParameter("Mode", "old");
				own(edit->CommitAndActivate(f.operatorID, "Legacy"));
				f.job->setParameterConfigurationMapping("mode", f.schema, "Mode");
				f.state.SetEnumParameter("job", "mode", "fast");
				assertTrue(f.type->SynchronizeParameters() == 1);
				assertTrue(f.state.EnumParameterIs("job", "mode", "run") && f.edit()->GetStringParameter("Mode") == "old");
			});
			registerTest("PersistList", "Synchronize a saved selection", mandatory, [this]() {
				CFormFixture f;
				f.job->setParameterConfigurationMapping("parts", f.schema, "Parts");
				f.ensure();
				auto edit = f.edit();
				edit->SetUUIDList("Parts", f.list({f.b, f.a}).get());
				own(edit->CommitAndActivate(f.operatorID, "Selection"));
				assertTrue(f.type->SynchronizeParameters() == 1);
				assertTrue(f.parts()->ToJSON() == own(f.edit()->GetUUIDList("Parts"))->ToJSON());
				assertTrue(f.parts()->GetUUID(0) == f.b && f.parts()->GetUUID(1) == f.a);
			});
			registerTest("PersistCurve", "Apply a calibration from the editor", mandatory, [this]() {
				CFormFixture f;
				f.addCurve();
				f.job->setParameterConfigurationMapping("power", f.schema, "Curve");
				f.ensure();
				double x[] = {0, 2}, y[] = {4, 12};
				auto input = own(f.ui.CreateScalarFunction(2, x, 2, y));
				f.bind(AMC_SCALARFUNCTION_UIPARAMETERREFERENCE, "power", input->ToJSON());
				auto edit = f.edit();
				edit->SetScalarFunction("Curve", f.readPower().get());
				own(edit->CommitAndActivate(f.operatorID, "Power"));
				assertTrue(f.type->SynchronizeParameters() == 1);
				assertTrue(f.power()->Evaluate(1) == 8);
			});
			registerTest("PersistAsset", "Activate the recorded lens", mandatory, [this]() {
				CFormFixture f;
				f.addLens();
				f.ensure();
				auto item = f.asset();
				auto edit = f.edit();
				edit->SetAsset("Lens", item->GetUUID());
				own(edit->CommitAndActivate(f.operatorID, "Lens"));
				assertTrue(f.type->SynchronizeParameters() == 1);
				auto lens = f.lens();
				assertTrue(lens->GetStreamUUID() == item->GetStreamUUID() && lens->GetSHA256() == item->GetSHA256());
			});
			registerTest("MachineMode", "Carry a selection between callbacks", mandatory, [this]() {
				CParameterMachine f;
				f.step([](auto& env) { env.SetEnumParameter("job", "mode", "fast"); });
				bool seen = false;
				f.step([&](auto& env) { seen = env.EnumParameterIs("job", "mode", "fast"); });
				assertTrue(seen);
			});
			registerTest("MachineList", "Carry a part across a transition", mandatory, [this]() {
				CParameterMachine f;
				auto id = Utils::createUUID();
				f.step([&](auto& env) {
					auto items = own(env.CreateUUIDList());
					items->Add(id);
					env.SetUUIDListParameter("job", "parts", items.get());
				});
				bool seen = false;
				f.step([&](auto& env) { seen = env.UUIDListParameterContains("job", "parts", id); });
				assertTrue(seen);
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerParameterIntegrityTests()
{
	registerTestGroup(std::make_shared<CEnumerationSDKTests>());
	registerTestGroup(std::make_shared<CEnumParameterSDKTests>());
	registerTestGroup(std::make_shared<CScalarFunctionSDKTests>());
	registerTestGroup(std::make_shared<CUUIDListParameterSDKTests>());
	registerTestGroup(std::make_shared<CAssetParameterSDKTests>());
	registerTestGroup(std::make_shared<CUIParameterBindingTests>());
	registerTestGroup(std::make_shared<CParameterIntegrationTests>());
}
