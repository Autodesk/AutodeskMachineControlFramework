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
#include "amc_ui_handler.hpp"
#include "amc_ui_frontendstate.hpp"
#include "amc_ui_frontendsnapshot.hpp"
#include "amc_ui_clientaction.hpp"
#include "amc_api_auth.hpp"
#include "amc_userinformation.hpp"
#include "amc_resourcepackage.hpp"
#include "amc_jsonwriter.hpp"
#include "amc_operationsequencehandler.hpp"
#include "amc_ui_module_item.hpp"
#include "amc_api_jsonrequest.hpp"
#include "amc_accesscontrol.hpp"
#include "libmcenv_uienvironment.hpp"
#include "libmcenv_stateenvironment.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_parameterhandler.hpp"
#include "amc_dataserieshandler.hpp"
#include "amc_dataseries.hpp"
#include "RapidJSON/document.h"

namespace AMCUnitTest {

	namespace {
		using JSON = rapidjson::Value;

		rapidjson::Document parseJSON(const std::string& data)
		{
			rapidjson::Document doc;
			doc.Parse(data.c_str());
			if (doc.HasParseError() || !doc.IsObject())
				throw std::runtime_error("Expected UI object, got " + data);
			return doc;
		}

		const JSON& member(const JSON& object, const char* key)
		{
			if (!object.IsObject() || !object.HasMember(key))
				throw std::runtime_error(std::string("Missing UI property ") + key);
			return object[key];
		}

		const JSON& entry(const JSON& object, const char* key, unsigned index = 0)
		{
			auto& array = member(object, key);
			if (!array.IsArray() || index >= array.Size())
				throw std::runtime_error(std::string("Missing UI array element ") + key + "[" + std::to_string(index) + "]");
			return array[index];
		}

		std::string str(const JSON& object, const char* key)
		{
			auto& value = member(object, key);
			if (!value.IsString())
				throw std::runtime_error(std::string("Expected UI string ") + key);
			return value.GetString();
		}

		const JSON& attrs(const JSON& module)
		{
			return member(module, "attributes");
		}

		const JSON& child(const JSON& module, unsigned index = 0)
		{
			return entry(module, "submodules", index);
		}

		// A content leaf wraps its item, which owns the widget attributes and field UUIDs.
		const JSON& item(const JSON& leaf)
		{
			return child(leaf);
		}

		const JSON& rootModule(const JSON& doc, unsigned index = 0)
		{
			return entry(entry(doc, "pages"), "modules", index);
		}

		rapidjson::Document actions(AMC::CUIHandleEventResponse& response)
		{
			AMC::CJSONWriter writer;
			AMC::CJSONWriterArray array(writer);
			for (auto& action : response.getClientActions()) {
				AMC::CJSONWriterObject obj(writer);
				action->writeToJSON(writer, obj);
				array.addObject(obj);
			}
			writer.addArray("actions", array);
			return parseJSON(writer.saveToString());
		}

		struct CUIFixture : CSystemFixture {
			AMC::CUIHandler* ui = system->uiHandler();
			AMC::PAPIAuth auth;

			void load(const std::string& config)
			{
				pugi::xml_document xml;
				if (!xml.load_string(config.c_str()))
					throw std::runtime_error("Invalid UI test XML");
				auto root = xml.document_element();
				ui->setCoreResourcePackage(std::make_shared<AMC::CResourcePackage>("test"));
				ui->loadFromXML(root, AMC_TEST_UI_PLUGIN);
				auth = session();
			}

			void configure(const std::string& modules, const std::string& extra = "")
			{
				load(R"(<ui appname="Test" copyright="AMC" mainpage="home"><menu/><toolbar/><page name="home">)"
					+ modules + "</page>" + extra + "</ui>");
			}

			void configureForm()
			{
				configure(R"(<form name="editor"><edit name="title" sync:value="session.label" changeevent="apply"/></form>
					<paragraph name="preview" sync:text="session.label"/>)",
					R"(<sessionvariables><parameter name="label" type="string" default="initial"/></sessionvariables>)");
			}

			rapidjson::Document parameters(const std::string& id, const std::string& definition = "",
				const std::string& values = "", const std::string& rows = "")
			{
				AMC::CJSONWriter writer;
				ui->frontendWriteParameterListToJSON(writer, auth.get(), id, !definition.empty(), definition, values, rows);
				return parseJSON(writer.saveToString());
			}

			AMC::PAPIAuth session()
			{
				auto state = std::make_shared<AMC::CUIFrontendState>(ui->getFrontendDefinition());
				ui->populateClientVariables(state->getLegacyParameterHandler().get());
				return std::make_shared<AMC::CAPIAuth>(AMCCommon::CUtils::createUUID(), std::string(64, 'a'),
					AMC::CUserInformation::makeEmpty(), true, state);
			}

			rapidjson::Document render(const std::set<std::string>* pages = nullptr,
				const std::set<std::string>* dialogs = nullptr)
			{
				AMC::CJSONWriter writer;
				ui->frontendWriteStatusToJSON(writer, auth.get(), pages, dialogs, {1, 1});
				return parseJSON(writer.saveToString());
			}
		};

		struct CEditorFixture : CUIFixture {
			AMC::POperationSequenceRegistry registry = system->operationSequenceHandler()->createRegistry("cell");
			AMC::PUIModuleItem widget;

			explicit CEditorFixture(const std::string& extra = "")
			{
				registry->registerState("move", {});
				auto type = registry->registerOperationType("travel", "move");
				type->addIntegerParameter("speed", "Speed", 1, 0, 100);
				type->addBoolParameter("rapid", "Rapid", false);
				type->addItemList("points", "Points", 3)->addDoubleParameter("offset", "Offset", 0, -10, 10);
				auto factory = registry->createSequence("route");
				factory->insertOperation(0, "travel", "")->values().setValue("speed", "3");
				registry->ensureSequence("route", "default", factory->serializeToXMLString());
				configure(R"(<operationsequenceeditor name="editor" statemachine="cell" )" + extra + "/>");
				AMC::CLanguageString title("roles.viewer", "Viewer");
				system->accessControl()->addRole("viewer", title, title);
				auto user = std::make_shared<AMC::CUserInformation>(AMCCommon::CUtils::createUUID(), "guest", "Guest", "viewer", "en");
				auth = std::make_shared<AMC::CAPIAuth>(AMCCommon::CUtils::createUUID(), std::string(64, 'b'), user, true, auth->getFrontendState());
				auto doc = render();
				widget = ui->findModuleItem(str(item(rootModule(doc)), "uuid"));
				if (!widget)
					throw std::runtime_error("Missing operation sequence editor");
			}

			rapidjson::Document request(const std::string& command, const std::string& body = R"({"name":"route"})")
			{
				AMC::CAPIJSONRequest data(reinterpret_cast<const uint8_t*>(body.data()), body.size());
				AMC::CJSONWriter response;
				widget->handleCustomRequest(auth, command, data, response, ui);
				return parseJSON(response.saveToString());
			}

			rapidjson::Document save(const std::string& operations, unsigned revision = 1)
			{
				return request("savesequence", R"({"sequence":{"name":"route","operations":)" + operations
					+ R"(},"baserevision":)" + std::to_string(revision) + "}");
			}
		};
	}

	class CEditorTests : public CBehaviorTests {
	public:
		std::string getTestGroupName() override { return "OperationEditor"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("MissingMachine", "Require the machine name on editor construction", mandatory, [this]() {
				CUIFixture f;
				expectError(LIBMC_ERROR_MISSINGOPERATIONSEQUENCEEDITORSTATEMACHINE, [&]() {
					f.configure(R"(<operationsequenceeditor name="editor"/>)");
				});
			});
			registerTest("Catalog", "Expose the machine catalog, default recipe and parameter definitions", mandatory, [this]() {
				CEditorFixture f;
				auto doc = f.render();
				const auto& view = attrs(item(rootModule(doc)));
				assertTrue(str(view, "statemachine") == "cell" && member(view, "canedit") == true);
				auto& type = entry(view, "catalog");
				assertTrue(str(type, "type") == "travel" && str(entry(type, "parameters"), "name") == "speed");
				assertTrue(str(entry(view, "sequences"), "name") == "route" && member(entry(view, "sequences"), "hasdefault") == true);
			});
			registerTest("Edit", "Publish two steps with typed values, then remove one and reload the other", mandatory, [this]() {
				CEditorFixture f;
				auto saved = f.save(R"([{"type":"travel","comment":"first","enabled":false},
					{"type":"travel","values":{"speed":12,"rapid":true},"items":{"points":[{"offset":2.5}]}}])");
				assertTrue(str(saved, "status") == "saved");
				auto& seq = member(saved, "sequence");
				assertTrue(member(seq, "revision") == 2 && member(entry(seq, "operations"), "enabled") == false);
				auto& second = entry(seq, "operations", 1);
				assertTrue(str(member(second, "values"), "speed") == "12" && str(member(second, "values"), "rapid") == "1");
				assertTrue(str(entry(member(second, "items"), "points"), "offset") == "2.5");
				auto id = str(second, "uuid");
				auto reduced = f.save(R"([{"type":"travel","uuid":")" + id + R"(","values":{"speed":9}}])", 2);
				assertTrue(str(reduced, "status") == "saved");
				auto current = f.request("loadsequence");
				auto& steps = member(member(current, "sequence"), "operations");
				assertTrue(steps.IsArray() && steps.Size() == 1 && str(steps[0], "uuid") == id);
				assertTrue(str(member(steps[0], "values"), "speed") == "9");
				auto session = f.auth->getLegacyParameterHandler(true)->findGroup("home.editor", true);
				assertTrue(session->getParameterValueByName("savedsequence") == "route" && session->getIntParameterValueByName("savedrevision") == 3);
			});
			registerTest("History", "Load and export a specific revision after editing", mandatory, [this]() {
				CEditorFixture f;
				f.save(R"([{"type":"travel","values":{"speed":11}}])");
				auto history = f.request("listrevisions");
				assertTrue(member(history, "revisions").Size() == 2);
				const std::string first = R"({"name":"route","revision":1})";
				auto original = f.request("loadsequence", first);
				assertTrue(member(original, "latestrevision") == 2 && member(member(original, "sequence"), "revision") == 1);
				auto xml = str(f.request("exportsequence", first), "xml");
				assertTrue(xml.find("speed=\"3\"") != std::string::npos);
			});
			registerTest("FactoryReset", "Return the original factory draft without automatically publishing it", mandatory, [this]() {
				CEditorFixture f;
				f.save(R"([{"type":"travel","values":{"speed":11}}])");
				auto draft = f.request("resetsequence");
				assertTrue(str(member(entry(member(draft, "sequence"), "operations"), "values"), "speed") == "3");
				assertTrue(f.registry->getLatestRevisionNumber("route") == 2);
			});
			registerTest("Import", "Import exported XML under another name without publishing it", mandatory, [this]() {
				CEditorFixture f;
				AMC::CJSONWriter payload;
				payload.addString("xml", str(f.request("exportsequence"), "xml"));
				payload.addString("name", "copy");
				auto result = f.request("importsequence", payload.saveToString());
				assertTrue(str(member(result, "sequence"), "name") == "copy" && member(member(result, "validation"), "valid") == true);
				assertFalse(f.registry->hasSequence("copy"));
			});
			registerTest("Conflict", "Reject stale edits without replacing the new revision", mandatory, [this]() {
				CEditorFixture f;
				f.save(R"([{"type":"travel","comment":"winner"}])");
				auto conflict = f.save(R"([{"type":"travel","comment":"loser"}])");
				assertTrue(str(conflict, "status") == "conflict" && member(conflict, "latestrevision") == 2);
				assertTrue(f.registry->getSequence("route")->getOperation(0)->getComment() == "winner");
			});
			registerTest("Validation", "Report invalid operation types without publishing rejected data", mandatory, [this]() {
				CEditorFixture f;
				auto doc = f.request("validatesequence", R"({"sequence":{"name":"route","operations":[{"type":"missing"}]}})");
				assertTrue(member(member(doc, "validation"), "valid") == false);
				auto rejected = f.save(R"([{"type":"missing"}])");
				assertTrue(str(rejected, "status") == "invalid" && member(member(rejected, "validation"), "issues").Size() == 1);
				assertTrue(f.registry->getLatestRevisionNumber("route") == 1);
			});
			registerTest("Filter", "Reject requests for an existing sequence outside the editor filter", mandatory, [this]() {
				CEditorFixture f(R"(sequences="other")");
				expectError(LIBMC_ERROR_OPERATIONSEQUENCENOTFOUND, [&]() { f.request("loadsequence"); });
				expectError(LIBMC_ERROR_OPERATIONSEQUENCENOTFOUND, [&]() { f.save("[]"); });
			});
			registerTest("ReadOnly", "Enforce edit permission on direct save requests", mandatory, [this]() {
				CEditorFixture f(R"(editpermission="editrecipe")");
				expectError(LIBMC_ERROR_OPERATIONSEQUENCEEDITNOTPERMITTED, [&]() { f.save("[]"); });
				assertTrue(member(f.request("loadsequence"), "latestrevision") == 1);
			});
			auto malformed = [this, mandatory](const std::string& name, const std::string& steps) {
				registerTest(name, "Reject malformed editor data and preserve the current revision", mandatory, [this, steps]() {
					CEditorFixture f;
					auto original = f.registry->getSequence("route")->getRevisionUUID();
					expectError(LIBMC_ERROR_INVALIDOPERATIONSEQUENCEJSON, [&]() { f.save(steps); });
					assertTrue(f.registry->getSequence("route")->getRevisionUUID() == original);
				});
			};
			malformed("OperationsShape", "{}");
			malformed("OperationShape", "[1]");
			malformed("MissingType", "[{}]");
			malformed("InvalidUUID", R"([{"type":"travel","uuid":"bad"}])");
			malformed("EnabledType", R"([{"type":"travel","enabled":"false"}])");
			malformed("ReservedKey", R"([{"type":"travel","values":{"uuid":1}}])");
			malformed("NestedValue", R"([{"type":"travel","values":{"speed":[]}}])");
			malformed("ListShape", R"([{"type":"travel","items":{"points":{}}}])");
			malformed("ItemShape", R"([{"type":"travel","items":{"points":[0]}}])");
		}
	};

	class CUITests : public CBehaviorTests {
	public:
		std::string getTestGroupName() override { return "UIComponents"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ScalarFormValues", "Deliver integer, decimal and boolean form inputs to the event handler", mandatory, [this]() {
				CUIFixture f;
				f.configureForm();
				auto doc = f.render();
				auto id = str(child(item(rootModule(doc))), "uuid");
				auto submit = [&](const std::string& value) {
					auto response = f.ui->handleEvent("apply", id, "{\"" + id + "\":" + value + "}", "", f.auth);
					assertTrue(response.getErrorCode() == 0, response.getErrorMessage());
					return str(parseJSON(response.getReturnValueJSON()), "received");
				};
				assertTrue(submit("-42") == "-42" && std::stod(submit("1.25")) == 1.25);
				assertTrue(submit("true") == "1" && submit("false") == "0");
			});

			registerTest("InvalidWorkflow", "Require workflow step IDs and parameter names", mandatory, [this]() {
				expectError(LIBMC_ERROR_INVALIDPARAM, []() {
					CUIFixture().configure(R"(<workflow name="bad"><step label="Heat"/></workflow>)");
				});
				expectError(LIBMC_ERROR_INVALIDPARAM, []() {
					CUIFixture().configure(R"(<workflow name="bad"><step id="heat"><param/></step></workflow>)");
				});
			});

			registerTest("ListSelections", "Route list field IDs to the correct selection and row action", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<buildlist name="jobs" entriesperpage="4"><button name="details" caption="View" event="inspect"/></buildlist>
					<executionlist name="runs" entriesperpage="4"><button name="details" caption="View" event="inspect"/></executionlist>
					<configurationlist name="configs" entriesperpage="4" schema="machine">
						<button name="details" caption="View" event="inspect"/></configurationlist>)");
				auto doc = f.render();
				auto variables = f.auth->getFrontendState()->getLegacyParameterHandler();
				for (unsigned index = 0; index < 3; ++index) {
					auto& leaf = rootModule(doc, index);
					auto& list = attrs(item(leaf));
					auto& button = entry(list, "entrybuttons");
					assertTrue(member(list, "entriesperpage") == 4 && str(button, "caption") == "View");
					auto selection = AMCCommon::CUtils::createUUID();
					auto payload = "{\"" + str(list, "selectionvalueuuid") + "\":\"" + selection
						+ "\",\"" + str(list, "buttonvalueuuid") + "\":\"" + str(button, "uuid") + "\"}";
					auto response = f.ui->handleEvent(str(button, "selectevent"), str(item(leaf), "uuid"), payload, "", f.auth);
					assertTrue(response.getErrorCode() == 0, response.getErrorMessage());
					auto path = "home." + str(attrs(leaf), "name");
					assertTrue(str(parseJSON(response.getReturnValueJSON()), "sender") == path);
					auto group = variables->findGroup(path, true);
					assertTrue(group->getParameterValueByName("selecteduuid") == selection);
					assertTrue(group->getParameterValueByName("buttonname") == "details");
				}
				assertTrue(str(attrs(item(rootModule(doc, 2))), "schema") == "machine");
			});

			registerTest("InvalidLists", "Reject invalid page sizes, duplicate list actions and bad event names", mandatory, [this]() {
				expectError(LIBMC_ERROR_INVALIDENTRIESPERPAGE, []() {
					CUIFixture().configure(R"(<alertlist name="alerts" entriesperpage="3"/>)");
				});
				expectError(LIBMC_ERROR_INVALIDENTRIESPERPAGE, []() {
					CUIFixture().configure(R"(<executionlist name="runs" entriesperpage="1025"/>)");
				});
				expectError(LIBMC_ERROR_DUPLICATEBUTTONNAME, []() {
					CUIFixture().configure(R"(<buildlist name="jobs"><button name="edit"/><button name="edit"/></buildlist>)");
				});
				expectError(LIBMC_ERROR_INVALIDEVENTNAME, []() {
					CUIFixture().configure(R"(<configurationlist name="configs"><button name="edit" event="bad.event"/></configurationlist>)");
				});
			});

			registerTest("ChartSessions", "Expose chart data and its current version only in the selected session", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<chart name="trend"/><journalhistory name="history" title="Power" compact="1" livewindow="60"/>)");
				auto series = f.system->getDataSeriesHandlerInstance()->createDataSeries("power");
				auto state = f.auth->getFrontendState();
				auto chart = state->getLegacyParameterHandler()->findGroup("home.trend", true);
				chart->setParameterValueByName("dataseries", series->getUUID());
				series->increaseVersion();
				auto doc = f.render();
				auto& view = attrs(item(rootModule(doc)));
				assertTrue(str(view, "dataseries") == series->getUUID() && member(view, "version") == series->getVersion());
				auto& history = attrs(item(rootModule(doc, 1)));
				assertTrue(member(history, "compact") == true && member(history, "livewindow") == 60);
				f.auth = f.session();
				auto other = f.render();
				assertTrue(str(attrs(item(rootModule(other))), "dataseries") == AMCCommon::CUtils::createEmptyUUID());
				assertTrue(member(attrs(item(rootModule(other))), "version") == 0);
			});

			registerTest("StatusAndControls", "Render numeric status, state labels, alerts and toggle events", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<statuslist name="summary" title="System">
					<row label="Power" source="12.345" display="number" decimals="1" unit="W" severity="ok"/>
					<row label="State" source="1" display="map"><map value="1" text="Heating" severity="warning"/></row>
				</statuslist>
				<togglepanel name="switches" columns="2"><toggle label="Heater" event="inspect" mode="switch" source="1"/></togglepanel>
				<alertlist name="alarms" entriesperpage="8" selectevent="inspect"/>)");
				auto doc = f.render();
				auto& summary = attrs(item(rootModule(doc)));
				auto& power = entry(summary, "rows");
				assertTrue(str(power, "value") == "12.3" && str(power, "unit") == "W" && str(power, "severity") == "ok");
				auto& map = entry(entry(summary, "rows", 1), "maps");
				assertTrue(str(map, "text") == "Heating" && str(map, "severity") == "warning");
				auto& toggle = entry(attrs(item(rootModule(doc, 1))), "toggles");
				assertTrue(str(toggle, "event") == "inspect" && str(toggle, "value") == "1");
				auto& alerts = attrs(item(rootModule(doc, 2)));
				assertTrue(member(alerts, "entriesperpage") == 8 && member(alerts, "alertlistheadid").IsNumber());
			});

			registerTest("EventParameterShape", "Reject non-object event parameters before dispatching to a plugin", mandatory, [this]() {
				CUIFixture f;
				f.configure("");
				for (const auto* params : {"[", "[]", "null", "42"}) {
					auto response = f.ui->handleEvent("inspect", "", "", params, f.auth);
					assertTrue(response.getErrorCode() == LIBMC_ERROR_COULDNOTHANDLEEVENT && response.getReturnValueJSON().empty(), params);
				}
			});

			registerTest("MalformedForm", "Leave client fields unchanged when a later payload value is malformed", mandatory, [this]() {
				CUIFixture f;
				f.configureForm();
				auto doc = f.render();
				auto id = str(child(item(rootModule(doc))), "uuid");
				auto group = f.auth->getFrontendState()->getLegacyParameterHandler()->findGroup("home.editor.title", true);
				auto original = group->getParameterValueByName("value");
				auto response = f.ui->handleEvent("apply", id, "{\"" + id + "\":\"uncommitted\",\"other\":[]}", "", f.auth);
				assertTrue(response.getErrorCode() == LIBMC_ERROR_INVALIDEVENTPARAMETERS, response.getErrorMessage());
				assertTrue(group->getParameterValueByName("value") == original, "Rejected payload changed an earlier field");
			});

			registerTest("ParameterUpdates", "Check row selection, definition changes and unchanged value responses", mandatory, [this]() {
				CUIFixture f;
				auto data = f.system->stateMachineData();
				auto handler = std::make_shared<AMC::CParameterHandler>("Controller", f.clock, data->getFrontendChangeCounter());
				auto group = handler->addGroup("job", "Job");
				group->addNewIntParameter("count", "Copies", 2);
				group->addNewStringParameter("label", "Label", "A");
				data->registerParameterHandler("main", handler, f.clock);
				f.configure(R"(<parameterlist name="params" editevent="inspect">
					<entry statemachine="main" group="job" editable="1" min="0" max="9" step="1"/></parameterlist>)");
				auto doc = f.render();
				auto id = str(item(rootModule(doc)), "uuid");
				auto definition = f.parameters(id);
				auto hash = str(definition, "definitionhash");
				auto& count = entry(definition, "entries");
				assertTrue(str(count, "paramType") == "integer" && str(count, "paramName") == "count");
				assertTrue(member(count, "paramEditable") == true && str(count, "paramMax") == "9");
				assertTrue(entry(definition, "values") == "2" && entry(definition, "values", 1) == "A");
				auto selected = f.parameters(id, hash, "", "1,0");
				assertTrue(entry(selected, "values") == "A" && entry(selected, "values", 1) == "2");
				auto previous = str(selected, "valueshash");
				auto unchanged = f.parameters(id, hash, previous, "1,0");
				assertTrue(member(unchanged, "unchanged") == true && !unchanged.HasMember("values"));
				auto reordered = f.parameters(id, hash, previous, "0-1");
				assertTrue(entry(reordered, "values") == "2" && str(reordered, "valueshash") != previous);
				group->setParameterValueByName("count", "4");
				auto updated = f.parameters(id, hash, previous, "1,0");
				assertTrue(entry(updated, "values", 1) == "4" && str(updated, "valueshash") != previous);
				expectError(LIBMC_ERROR_INVALIDINDEX, [&]() { f.parameters(id, hash, "", "2"); });
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { f.parameters(id, hash, "", "1-0"); });
				group->addNewBoolParameter("busy", "Busy", false);
				auto changed = f.parameters(id, hash);
				assertTrue(member(changed, "definitionchanged") == true && !changed.HasMember("values"));
			});

			registerTest("ParameterVisibility", "Reject hidden lists, unknown IDs and non-list widgets consistently", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<paragraph name="message" text="Visible"/>)",
					R"(<page name="private" visible="0"><parameterlist name="params"/></page>)");
				auto doc = f.render();
				auto hidden = str(item(entry(entry(doc, "pages", 1), "modules")), "uuid");
				expectError(LIBMC_ERROR_MODULEITEMNOTFOUND, [&]() { f.parameters(hidden); });
				expectError(LIBMC_ERROR_MODULEITEMNOTFOUND, [&]() { f.parameters(str(item(rootModule(doc)), "uuid")); });
				expectError(LIBMC_ERROR_MODULEITEMNOTFOUND, [&]() { f.parameters(AMCCommon::CUtils::createUUID()); });
			});

			registerTest("FormSubmission", "Pass a posted edit through the UI plugin and render a session-local patch", mandatory, [this]() {
				CUIFixture f;
				f.configureForm();
				auto other = f.session();
				auto before = f.render();
				auto id = str(child(item(rootModule(before))), "uuid");
				auto response = f.ui->handleEvent("apply", id, "{\"" + id + "\":\"new title\"}", "", f.auth);
				assertTrue(response.getErrorCode() == 0, response.getErrorMessage());
				auto result = parseJSON(response.getReturnValueJSON());
				assertTrue(str(result, "sender") == "home.editor.title" && str(result, "senderid") == id);
				assertTrue(str(result, "received") == "new title");
				auto after = f.render();
				auto preview = str(item(rootModule(after, 1)), "uuid");
				AMC::CUIFrontendSnapshot first, second;
				first.readFromFrontendJSON(before);
				second.readFromFrontendJSON(after);
				auto patch = AMC::CUIFrontendPatch::createDiff(first, second);
				assertTrue(patch.getChanges().size() == 2 && patch.getChanges().count(id) && patch.getChanges().count(preview));
				assertTrue(second.getValue(id, "value") == "\"new title\"" && second.getValue(preview, "text") == "\"new title\"");
				f.auth = other;
				auto untouched = f.render();
				assertTrue(str(attrs(item(rootModule(untouched, 1))), "text") == "initial");
			});

			registerTest("RejectedEvents", "Reject invalid senders, unknown events and malformed form data", mandatory, [this]() {
				CUIFixture f;
				f.configureForm();
				auto doc = f.render();
				auto id = str(child(item(rootModule(doc))), "uuid");
				f.ui->ensureUIEventExists("apply");
				expectError(LIBMC_ERROR_EVENTNOTFOUND, [&]() { f.ui->ensureUIEventExists("missing"); });
				auto verify = [&](const std::string& sender, const std::string& payload, uint32_t expected) {
					auto response = f.ui->handleEvent("apply", sender, payload, "", f.auth);
					assertTrue(response.getErrorCode() == expected, response.getErrorMessage());
					assertTrue(response.getClientActions().empty() && response.getReturnValueJSON().empty());
					assertTrue(f.auth->getFrontendState()->getSessionVariable("label") == "initial");
				};
				verify(AMCCommon::CUtils::createUUID(), "{}", LIBMC_ERROR_COULDNOTFINDEVENTSENDERPAGE);
				verify(id, "[", LIBMC_ERROR_COULDNOTPARSEEVENTPARAMETERS);
				verify(id, "{\"" + id + "\":[]}", LIBMC_ERROR_INVALIDEVENTPARAMETERS);
			});

			registerTest("NavigationEvents", "Map page and toolbar senders to an ordered sequence of client actions", mandatory, [this]() {
				CUIFixture f;
				f.load(R"(<ui appname="Test" copyright="AMC" mainpage="home"><page name="home"/>
					<menu><item id="main" icon="home" caption="Home" targetpage="home"/></menu>
					<toolbar><item id="details" icon="info" caption="Details" event="open"/></toolbar>
					<dialog name="confirm"/></ui>)");
				auto doc = f.render();
				assertTrue(str(entry(doc, "menuitems"), "targetpage") == "home");
				auto toolbar = str(entry(doc, "toolbaritems"), "uuid");
				auto open = f.ui->handleEvent("open", toolbar, "", R"({"message":"Continue?"})", f.auth);
				assertTrue(open.getErrorCode() == 0, open.getErrorMessage());
				auto result = parseJSON(open.getReturnValueJSON());
				assertTrue(str(result, "sender") == "toolbar.details" && str(result, "message") == "Continue?");
				auto show = actions(open);
				assertTrue(str(entry(show, "actions"), "action") == "activatemodaldialog" && str(entry(show, "actions"), "dialogname") == "confirm");
				auto close = f.ui->handleEvent("close", str(entry(doc, "pages"), "uuid"), "", "", f.auth);
				assertTrue(close.getErrorCode() == 0, close.getErrorMessage());
				assertTrue(str(parseJSON(close.getReturnValueJSON()), "sender") == "home");
				auto hide = actions(close);
				assertTrue(str(entry(hide, "actions"), "action") == "closemodaldialog");
				assertTrue(str(entry(hide, "actions", 1), "action") == "activatepage" && str(entry(hide, "actions", 1), "pagename") == "home");
			});

			registerTest("ButtonBindings", "Resolve form and field references and dispatch a nested button by UUID", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<content name="panel"><buttongroup name="actions" distribution="equal">
					<button name="send" caption="Send" event="inspect" formvalues="editor"/>
					<button name="one" caption="One" event="inspect" formvalues="editor.note"/></buttongroup>
					<form name="editor"><edit name="title"/><memo name="note" rows="3"/></form></content>)");
				auto doc = f.render();
				auto& buttons = item(child(rootModule(doc)));
				auto& form = item(child(rootModule(doc), 1));
				auto title = str(child(form), "uuid"), note = str(child(form, 1), "uuid");
				assertTrue(str(attrs(child(buttons)), "eventformvalues") == title + " " + note);
				assertTrue(str(attrs(child(buttons, 1)), "eventformvalues") == note);
				auto response = f.ui->handleEvent("inspect", str(child(buttons), "uuid"), "", "", f.auth);
				assertTrue(response.getErrorCode() == 0, response.getErrorMessage());
				assertTrue(str(parseJSON(response.getReturnValueJSON()), "sender") == "home.panel.actions.send");
			});

			registerTest("InvalidBindings", "Reject missing form targets, duplicate buttons and duplicate fields", mandatory, [this]() {
				expectError(LIBMC_ERROR_FORMNOTFOUND, []() {
					CUIFixture().configure(R"(<buttongroup name="actions"><button name="save" formvalues="missing"/></buttongroup>)");
				});
				expectError(LIBMC_ERROR_FORMENTITYNOTFOUND, []() {
					CUIFixture().configure(R"(<form name="editor"/><buttongroup name="actions"><button name="save" formvalues="editor.missing"/></buttongroup>)");
				});
				expectError(LIBMC_ERROR_DUPLICATEBUTTONNAME, []() {
					CUIFixture().configure(R"(<buttongroup name="actions"><button name="save"/><button name="save"/></buttongroup>)");
				});
				expectError(LIBMC_ERROR_DUPLICATEENTITYNAME, []() {
					CUIFixture().configure(R"(<form name="editor"><edit name="title"/><memo name="title"/></form>)");
				});
			});

			registerTest("FormControls", "Preserve types and nested choices across form controls", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<form name="editor" layout="row">
					<section name="settings" caption="Settings" collapsible="1" defaultopen="1">
						<switch name="active" value="1"/><number name="power" value="3" step="0.5" unit="W"/>
					</section>
					<combobox name="material" valuetype="string" value="Co"><item text="Cobalt" value="Co"/><item text="Tin" value="Sn"/></combobox>
					<slider name="speed" min="0" max="120" value="20" unit="mm/s"/>
					<datetime name="when" mode="date" value="2026-01-02"/>
					<multiselect name="options"><item text="Detail" value="1"/></multiselect>
				</form>)");
				auto doc = f.render();
				auto& form = item(rootModule(doc));
				assertTrue(str(attrs(form), "layout") == "row");
				auto& section = child(form);
				assertTrue(member(attrs(section), "collapsible") == true && member(attrs(child(section)), "value") == true);
				assertTrue(str(attrs(child(section, 1)), "unit") == "W" && str(attrs(child(section, 1)), "step") == "0.5");
				auto& choices = child(form, 1);
				assertTrue(str(attrs(choices), "value") == "Co" && str(attrs(child(choices, 1)), "value") == "Sn");
				assertTrue(str(attrs(child(form, 2)), "maxvalue") == "120");
				assertTrue(str(attrs(child(form, 3)), "mode") == "date");
				assertTrue(member(attrs(child(child(form, 4))), "value") == 1);
			});

			registerTest("SessionSDK", "Isolate typed session writes and apply state broadcasts to existing sessions", mandatory, [this]() {
				CUIFixture f;
				f.configure("", R"(<sessionvariables>
					<parameter name="name" type="string" default="original"/>
					<parameter name="count" type="int" default="1"/>
					<parameter name="height" type="double" default="0"/>
					<parameter name="enabled" type="bool" default="0"/>
					<parameter name="job" type="uuid" default="00000000-0000-0000-0000-000000000000"/>
				</sessionvariables>)");
				auto sender = AMCCommon::CUtils::createUUID();
				LibMCEnv::Impl::CUIEnvironment first(f.ui, sender, "home.run", f.auth, "");
				LibMCEnv::Impl::CUIEnvironment second(f.ui, sender, "home.run", f.session(), "");
				auto parameters = std::make_shared<AMC::CParameterHandler>("main", f.clock, f.system->stateMachineData()->getFrontendChangeCounter());
				LibMCEnv::Impl::CStateEnvironment state(f.system, parameters, "main", f.clock->getStartTimeStampInMicrosecondsSince1970(), "idle");
				assertTrue(first.HasSessionVariable("height") && state.HasSessionVariable("count") && !second.HasSessionVariable("unknown"));
				first.SetSessionVariable("name", "first");
				first.SetSessionVariableAsInteger("count", 42);
				first.SetSessionVariableAsBool("enabled", true);
				first.SetSessionVariableAsDouble("height", 2.5);
				first.SetSessionVariableAsUUID("job", sender);
				assertTrue(first.GetSessionVariable("name") == "first" && first.GetSessionVariableAsInteger("count") == 42);
				assertTrue(first.GetSessionVariableAsBool("enabled") && first.GetSessionVariableAsDouble("height") == 2.5);
				assertTrue(first.GetSessionVariableAsUUID("job") == sender);
				assertTrue(second.GetSessionVariable("name") == "original" && second.GetSessionVariableAsInteger("count") == 1);
				assertFalse(second.GetSessionVariableAsBool("enabled"));
				state.SetSessionVariableForAllSessions("name", "broadcast");
				state.SetSessionVariableForAllSessionsAsInteger("count", 7);
				state.SetSessionVariableForAllSessionsAsDouble("height", 1.5);
				state.SetSessionVariableForAllSessionsAsBool("enabled", false);
				state.SetSessionVariableForAllSessionsAsUUID("job", "");
				for (auto* ui : {&first, &second}) {
					assertTrue(ui->GetSessionVariable("name") == "broadcast" && ui->GetSessionVariableAsInteger("count") == 7);
					assertTrue(ui->GetSessionVariableAsDouble("height") == 1.5 && !ui->GetSessionVariableAsBool("enabled"));
					assertTrue(ui->GetSessionVariableAsUUID("job") == AMCCommon::CUtils::createEmptyUUID());
				}
				expectError(LIBMC_ERROR_SESSIONVARIABLENOTFOUND, [&]() { state.SetSessionVariableForAllSessions("unknown", "bad"); });
			});
			registerTest("PostedProperty", "Prefer posted form values until the plugin deliberately writes the property", mandatory, [this]() {
				CUIFixture f;
				f.configureForm();
				auto doc = f.render();
				const auto id = str(child(item(rootModule(doc))), "uuid");
				LibMCEnv::Impl::CUIEnvironment ui(f.ui, id, "home.editor.title", f.auth, "");
				auto group = f.auth->getLegacyParameterHandler(true)->findGroup("home.editor.title", true);
				ui.capturePostedFormValue("home.editor.title", group, "posted");
				group->setParameterValueByName("value", "polled");
				assertTrue(ui.GetUIProperty("home.editor.title", "value") == "posted");
				ui.SetUIProperty("home.editor.title", "value", "accepted");
				assertTrue(ui.GetUIProperty("home.editor.title", "value") == "accepted" && group->getParameterValueByName("value") == "accepted");
			});
			registerTest("TypedProperties", "Keep typed property writes scoped to the current frontend", mandatory, [this]() {
				CUIFixture f;
				f.configureForm();
				auto group = f.auth->getLegacyParameterHandler(true)->addGroup("probe", "Probe");
				group->setJournal(nullptr, "ui");
				group->addNewIntParameter("count", "Count", 0);
				group->addNewBoolParameter("ready", "Ready", false);
				group->addNewDoubleParameter("speed", "Speed", 0, 0.001);
				group->addNewUUIDParameter("job", "Job", AMCCommon::CUtils::createEmptyUUID());
				auto id = AMCCommon::CUtils::createUUID();
				LibMCEnv::Impl::CUIEnvironment ui(f.ui, id, "home.editor", f.auth, "");
				ui.SetUIPropertyAsInteger("probe", "count", 7000000000LL);
				ui.SetUIPropertyAsDouble("probe", "speed", 0.125);
				ui.SetUIPropertyAsBool("probe", "ready", true);
				ui.SetUIPropertyAsUUID("probe", "job", id);
				assertTrue(ui.GetUIPropertyAsInteger("probe", "count") == 7000000000LL && ui.GetUIPropertyAsDouble("probe", "speed") == 0.125);
				assertTrue(ui.GetUIPropertyAsBool("probe", "ready") && ui.GetUIPropertyAsUUID("probe", "job") == id);
				assertFalse(f.session()->getLegacyParameterHandler(true)->hasGroup("probe"));
			});
			registerTest("SessionVisibility", "Keep session expressions local and propagate broadcasts to existing sessions", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<content name="details" sync:visible="session.enabled">
					<paragraph sync:text="session.label"/></content>)",
					R"(<sessionvariables><parameter name="enabled" type="bool" default="0"/>
						<parameter name="label" type="string" default="ready"/></sessionvariables>
						<dialog name="details" sync:active="session.enabled" sync:closable="not session.enabled"/>)");
				auto other = f.session();
				f.auth->getFrontendState()->setSessionVariableAsBool("enabled", true);
				auto active = f.render();
				assertTrue(member(attrs(rootModule(active)), "visible") == true);
				assertTrue(member(entry(active, "dialogs"), "active") == true && member(entry(active, "dialogs"), "closable") == false);
				f.ui->getFrontendDefinition()->broadcastSessionVariable("label", "paused");
				assertTrue(f.auth->getFrontendState()->getSessionVariable("label") == "paused");
				f.auth = other;
				auto inactive = f.render();
				assertTrue(member(attrs(rootModule(inactive)), "visible") == false && member(entry(inactive, "dialogs"), "active") == false);
				assertTrue(str(attrs(item(child(rootModule(inactive)))), "text") == "paused");
				assertTrue(f.session()->getFrontendState()->getSessionVariable("label") == "ready");
			});

			registerTest("InvalidConfiguration", "Reject missing bootstrap fields, invalid colors and unknown pages", mandatory, [this]() {
				expectError(LIBMC_ERROR_MISSINGAPPNAME, []() { CUIFixture().load("<ui/>"); });
				expectError(LIBMC_ERROR_MISSINGMENUNODE, []() {
					CUIFixture().load(R"(<ui appname="Test" copyright="AMC" mainpage="home"><page name="home"/></ui>)");
				});
				expectError(LIBMC_ERROR_PAGENOTFOUND, []() {
					CUIFixture().load(R"(<ui appname="Test" copyright="AMC" mainpage="absent"><menu/><toolbar/></ui>)");
				});
				expectError(LIBMC_ERROR_INVALIDCOLORGREENCHANNEL, []() {
					CUIFixture().configure("", R"(<colors><color name="primary" red="0" green="1.1" blue="1"/></colors>)");
				});
			});

			registerTest("InvalidModules", "Reject unknown components, invalid item paths and duplicate pages", mandatory, [this]() {
				expectError(LIBMC_ERROR_INVALIDMODULETYPE, []() {
					CUIFixture().configure(R"(<content name="panel"><typo/></content>)");
				});
				expectError(LIBMC_ERROR_INVALIDITEMPATH, []() {
					CUIFixture().configure(R"(<content name="panel"><paragraph name="a.b"/></content>)");
				});
				expectError(LIBMC_ERROR_DUPLICATEPAGE, []() {
					CUIFixture().configure("", R"(<page name="home"/>)");
				});
				expectError(LIBMC_ERROR_DUPLICATEDIALOG, []() {
					CUIFixture().configure("", R"(<dialog name="modal"/><dialog name="modal"/>)");
				});
			});

			registerTest("InvalidSessions", "Validate declarations and references during UI loading", mandatory, [this]() {
				expectError(LIBMC_ERROR_MISSINGSESSIONVARIABLETYPE, []() {
					CUIFixture().configure("", R"(<sessionvariables><parameter name="power"/></sessionvariables>)");
				});
				expectError(LIBMC_ERROR_DUPLICATESESSIONVARIABLE, []() {
					CUIFixture().configure("", R"(<sessionvariables><parameter name="power" type="double"/>
						<parameter name="power" type="string"/></sessionvariables>)");
				});
				expectError(LIBMC_ERROR_SESSIONVARIABLENOTFOUND, []() {
					CUIFixture().configure(R"(<content name="panel" sync:visible="session.unknown"/>)");
				});
			});

			registerTest("ScopedPages", "Include modules only on active pages, custom pages and dialogs", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<content name="first"/>)", R"(<page name="other"><content name="second"/></page>
					<custompage name="custom" component="preview"><modules><content name="tools"/></modules></custompage>
					<dialog name="prompt" title="Confirm" active="1" closable="0"><content name="choices"/></dialog>
					<dialog name="warning"/>)");
				auto full = f.render();
				assertTrue(str(entry(full, "custompages"), "component") == "preview");
				auto& modules = member(entry(full, "custompages"), "modules");
				assertTrue(modules.IsArray() && modules.Size() == 2);
				auto& prompt = entry(full, "dialogs");
				assertTrue(str(prompt, "title") == "Confirm" && member(prompt, "active") == true && member(prompt, "closable") == false);
				assertTrue(!entry(full, "dialogs", 1).HasMember("active") && member(entry(full, "dialogs", 1), "closable") == true);
				std::set<std::string> pages{"other"}, dialogs{"prompt"};
				auto scoped = f.render(&pages, &dialogs);
				assertTrue(!entry(scoped, "pages").HasMember("modules") && !entry(scoped, "custompages").HasMember("modules"));
				assertTrue(str(entry(entry(scoped, "pages", 1), "modules"), "uuid") == str(entry(entry(full, "pages", 1), "modules"), "uuid"));
				assertTrue(entry(scoped, "dialogs").HasMember("modules") && !entry(scoped, "dialogs", 1).HasMember("modules"));
			});

			registerTest("ContentTree", "Preserve widget order, visibility, escaping and default names", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<content name="panel" cardstyle="outlined" title="A &amp; B" spacing="3">
					<paragraph text="First" variant="h2"/><separator orientation="vertical"/>
					<statusbanner title="Check" severity="warning" description="Review" visible="0"/>
					<paragraph text="Last"/></content>)");
				auto doc = f.render();
				auto& panel = rootModule(doc);
				assertTrue(str(attrs(panel), "title") == "A & B" && str(attrs(panel), "cardstyle") == "outlined");
				assertTrue(str(attrs(item(child(panel))), "text") == "First" && str(attrs(item(child(panel, 1))), "orientation") == "vertical");
				auto& banner = child(panel, 2);
				assertTrue(str(attrs(item(banner)), "severity") == "warning" && member(attrs(banner), "visible") == false);
				assertTrue(str(attrs(item(child(panel, 3))), "text") == "Last");
				assertTrue(str(attrs(child(panel)), "name") == "paragraph1" && str(attrs(child(panel, 3)), "name") == "paragraph4");
			});

			registerTest("WorkflowCatalog", "Expose workflow steps and typed parameter defaults", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<workflow name="recipe"><step id="heat" category="thermal" label="Preheat">
					<param name="temp" type="double" unit="C" default="50"/></step><step id="finish"/></workflow>)");
				auto doc = f.render();
				auto& workflow = attrs(item(rootModule(doc)));
				auto& heat = entry(workflow, "catalog");
				assertTrue(str(heat, "label") == "Preheat" && str(heat, "category") == "thermal");
				auto& temp = entry(heat, "params");
				assertTrue(str(temp, "unit") == "C" && str(temp, "default") == "50" && str(temp, "type") == "double");
				auto& finish = entry(workflow, "catalog", 1);
				assertTrue(str(finish, "label") == "finish" && !finish.HasMember("params"));
			});

			registerTest("GridAndTabs", "Render a grid with nested tabs, captions and upload options", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<grid name="layout"><column width="1" unit="free"/><column width="50" unit="pt"/><row height="1" unit="free"/>
					<tabs name="jobs" columnstart="1" columnend="2" rowstart="1" rowend="1" scrollbars="1" title="Jobs">
						<content name="first" caption="Load"><upload class="build" caption="Upload" successevent="inspect"/></content>
						<content name="second" caption="Review"/>
					</tabs></grid>)");
				auto doc = f.render();
				auto& grid = rootModule(doc);
				assertTrue(member(attrs(grid), "columncount") == 2 && member(attrs(grid), "rowcount") == 1);
				auto& tabs = child(grid);
				assertTrue(str(tabs, "moduletype") == "tabs" && str(attrs(tabs), "title") == "Jobs");
				assertTrue(str(attrs(child(tabs, 1)), "caption") == "Review");
				auto& upload = attrs(item(child(child(tabs))));
				assertTrue(str(upload, "uploadclass") == "build" && str(upload, "successevent") == "inspect");
			});

			registerTest("InvalidGrid", "Reject incomplete dimensions and reversed column ranges", mandatory, [this]() {
				expectError(LIBMC_ERROR_MISSINGCOLUMNUNIT, []() {
					CUIFixture().configure(R"(<grid name="layout"><column width="1"/></grid>)");
				});
				expectError(LIBMC_ERROR_INVALIDCOLUMNENDATTRIB, []() {
					CUIFixture().configure(R"(<grid name="layout"><column width="1" unit="free"/><column width="1" unit="free"/>
						<row height="1" unit="free"/><content name="item" columnstart="2" columnend="1" rowstart="1" rowend="1"/></grid>)");
				});
			});

			registerTest("Bootstrap", "Serialize theme, colors and login options", mandatory, [this]() {
				CUIFixture f;
				f.configure("", R"(<colors><color name="primary" red="1" green="0.5" blue="0"/></colors>
					<darkcolors><color name="primary" red="0" green="0" blue="1"/></darkcolors>
					<login welcomemessage="Hello" showappname="false"/>)");
				AMC::CJSONWriter writer;
				f.ui->writeConfigurationToJSON(writer);
				auto doc = parseJSON(writer.saveToString());
				assertTrue(str(doc, "appname") == "Test" && str(doc, "mainpage") == "home");
				assertTrue(str(doc, "defaulttheme") == "light" && str(doc, "loginwelcomemessage") == "Hello");
				assertTrue(member(doc, "loginshowappname") == false);
				assertTrue(str(member(doc, "colors"), "primary") == "#ff7f00");
				assertTrue(str(member(doc, "darkcolors"), "primary") == "#0000ff");
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerUITests()
{
	registerTestGroup(std::make_shared<AMCUnitTest::CUITests>());
	registerTestGroup(std::make_shared<AMCUnitTest::CEditorTests>());
}
