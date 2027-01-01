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

#include "amc_unittests_uifixture.hpp"
#include "amc_unittests_environmentfixture.hpp"
#ifndef __AMCIMPL_UI_MODULE
#define __AMCIMPL_UI_MODULE
#endif
#include "amc_ui_module.hpp"
#include "amc_ui_module_glscene.hpp"
#include "amc_meshhandler.hpp"
#include "amc_meshentity.hpp"
#include "amc_enumdefinition.hpp"
#include "amc_assetdefinition.hpp"
#include "amc_scalarfunction.hpp"
#include "amc_uuidlist.hpp"

namespace AMCUnitTest {
	namespace {
		struct CWidgetFixture : CEnvironmentFixture, CUIContext {
			using CEnvironmentFixture::parameters;

			CWidgetFixture() : CUIContext(system()->uiHandler()) {}

			void open(const std::string& xml)
			{
				configure(xml);
				auth = std::make_shared<AMC::CAPIAuth>(Utils::createUUID(), std::string(64, 'b'), user, true, auth->getFrontendState());
			}

			rapidjson::Document route(const std::string& suffix, const std::string& body = "{}", uint32_t status = 200,
				Request method = Request::rtPost)
			{
				return send("widget/" + suffix, body, status, method);
			}

			rapidjson::Document send(const std::string& path, const std::string& body, uint32_t status = 200,
				Request method = Request::rtPost)
			{
				AMC::CAPIFormFields fields;
				auto result = api()->handleRequest("api/" + path, method, reinterpret_cast<const uint8_t*>(body.data()),
					body.size(), fields, auth, nullptr);
				std::string json(reinterpret_cast<const char*>(result->getStreamData()), result->getStreamSize());
				if (result->getHTTPCode() != status)
					throw std::runtime_error(path + " returned " + std::to_string(result->getHTTPCode()) + " " + json);
				return parseJSON(json);
			}

			AMC::PParameterGroup group(const std::string& path)
			{
				return auth->getLegacyParameterHandler(true)->findGroup("home." + path, true);
			}
		};

		struct CSceneFixture : CWidgetFixture {
			CSceneFixture()
			{
				open(R"(<glscene name="scene" caption="Parts"/>)");
			}

			void select(const std::string& id)
			{
				group("scene")->setParameterValueByName("builduuid", id);
			}

			std::string mesh()
			{
				return str(entry(attrs(rootModule(render())), "instances"), "meshuuid");
			}
		};

		struct CBoundFormFixture : CUIFixture {
			AMC::PParameterGroup group;

			CBoundFormFixture()
			{
				auto data = system->stateMachineData();
				auto handler = std::make_shared<AMC::CParameterHandler>("main", clock, data->getFrontendChangeCounter());
				group = handler->addGroup("job", "Job");
				group->setJournal(nullptr, "main");
				group->addNewIntParameter("count", "Copies", 2);
				group->addNewBoolParameter("busy", "Busy", false);
				group->addNewStringParameter("unit", "Unit", "mm");
				data->registerParameterHandler("main", handler, clock);
			}

			void addEnum()
			{
				auto options = std::make_shared<AMC::CEnumDefinition>("mode", "Mode");
				options->addOption("run", "Run", AMC::eEnumOptionStatus::Active, "", "");
				options->addOption("slow", "Slow", AMC::eEnumOptionStatus::Deprecated, "", "Use run");
				options->addOption("old", "Old", AMC::eEnumOptionStatus::Retired, "run", "");
				group->addNewEnumParameter("mode", "Mode", options, "run");
			}

			void form(const std::string& fields)
			{
				configure(R"(<form name="editor">)" + fields + "</form>");
			}
		};

		const JSON& control(const JSON& doc, unsigned index = 0)
		{
			return attrs(child(item(rootModule(doc)), index));
		}

		struct CMotionFixture : CUIFixture {
			AMC::PParameterGroup axis;

			CMotionFixture()
			{
				auto data = system->stateMachineData();
				auto handler = std::make_shared<AMC::CParameterHandler>("main", clock, data->getFrontendChangeCounter());
				axis = handler->addGroup("stage", "Stage");
				axis->setJournal(nullptr, "main");
				axis->addNewDoubleParameter("position", "Position", 5, 0.001);
				data->registerParameterHandler("main", handler, clock);
			}

			void motion(const std::string& settings, const std::string& extra = "")
			{
				configure(R"(<graphic name="bed"><svgimage name="head" resource="laser" x="3" y="4">
					<linearmotion parameter="main.stage.position" )" + settings + "/>" + extra + "</svgimage></graphic>");
			}

			bool at(double x, double y)
			{
				auto doc = render();
				auto& a = attrs(child(rootModule(doc)));
				return member(a, "x") == x && member(a, "y") == y;
			}
		};

		AMC::PUIModule_GLSceneModel sceneModel()
		{
			return std::make_shared<AMC::CUIModule_GLSceneModel>(Utils::createUUID(), "part", "sample", Utils::createUUID());
		}

		struct CLayerFixture : CWidgetFixture {
			std::string platform;

			void view(const std::string& extra = "", const std::string& children = "", const std::string& options = "")
			{
				open(R"(<layerview name="layers" )" + options +
					R"(><platform sizex="200" sizey="100" originx="-5" originy="10" baseimage="" )" + extra +
					"/>" + children + "</layerview>");
				platform = str(attrs(rootModule(render())), "platformuuid");
			}

			std::unique_ptr<LibMCEnv::Impl::IBuild> showBuild()
			{
				auto job = build(3);
				job->LoadToolpath();
				view("", R"(<references builduuid=")" + job->GetBuildUUID() + R"("/>)");
				return job;
			}

			void change(unsigned layer)
			{
				route(platform + "/changelayer", R"({"targetlayer":)" + std::to_string(layer) + "}");
			}

			unsigned current()
			{
				return numberField(attrs(rootModule(render())), "currentlayer");
			}
		};

		struct CLibraryFixture : CWidgetFixture {
			std::unique_ptr<LibMCEnv::Impl::ILibraryKind> kind;
			std::string widget;

			explicit CLibraryFixture(const std::string& options = "")
			{
				AMC::CLanguageString title("roles.operator", "Operator");
				system()->accessControl()->addRole("operator", title, title);
				auto group = parameters->addGroup("recipe", "Recipe");
				group->setJournal(nullptr, "main");
				group->addNewIntParameter("speed", "Speed", 10);
				group->setParameterConfigurationMapping("speed", "com.autodesk.unittest.material", "Speed");
				system()->stateMachineData()->registerParameterHandler("main", parameters, clock);
				auto library = own(state.CreateLibraryHandler());
				kind = own(library->RegisterKind("com.autodesk.unittest.material", "Materials"));
				kind->EnsureXSDVersion(R"(<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:element name="Configuration"/></xs:schema>)",
					1, R"(<Configuration xmlns="com.autodesk.unittest.material"><Speed value="10"/></Configuration>)");
				open(R"(<library name="materials" kind="com.autodesk.unittest.material" )" + options + "/>");
				widget = str(item(rootModule(render())), "uuid");
			}

			rapidjson::Document post(const std::string& command, const std::string& body, uint32_t status = 200)
			{
				return route(widget + "/" + command, body, status);
			}

			void registerSlot()
			{
				auto registry = system()->operationSequenceHandler()->createRegistry("cell");
				registry->registerState("move", {});
				registry->registerOperationType("travel", "move");
				kind->RegisterSlot("path", "cell", false, "");
			}

			std::string create()
			{
				return str(post("createentry", R"({"name":"Steel","description":"316L"})"), "entryuuid");
			}

			rapidjson::Document withEntry(const std::string& command, const std::string& id,
				const std::string& extra = "", uint32_t status = 200)
			{
				return post(command, R"({"entryuuid":")" + id + "\"" + extra + "}", status);
			}

			rapidjson::Document browse(const std::string& entryID = "")
			{
				AMC::CAPIFormFields query;
				query.addRequestParameter("kind", kind->GetSchemaType());
				if (!entryID.empty())
					query.addRequestParameter("entry", entryID);
				return request(Request::rtGet, entryID.empty() ? "api/library/entries" : "api/library/versions", "", 200, true, query);
			}
		};
	}

	class CUILibraryTests : public CBehaviorTests {
	public:
		std::string getTestGroupName() override { return "UILibrary"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("CreateEntry", "Open a new material with its original description and revision", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				auto doc = f.withEntry("loadentry", id);
				assertTrue(str(member(doc, "entry"), "description") == "316L");
				assertTrue(member(member(doc, "version"), "iscurrent") == true);
			});
			registerTest("Catalog", "Render the registered kind, permissions and a stable head ID", mandatory, [this]() {
				CLibraryFixture f;
				auto doc = f.render();
				auto& a = attrs(item(rootModule(doc)));
				assertTrue(str(a, "kind") == f.kind->GetSchemaType());
				assertTrue(member(a, "canedit") == true && member(a, "canselect") == true);
				assertTrue(numberField(a, "libraryheadid") == numberField(attrs(item(rootModule(f.render()))), "libraryheadid"));
			});
			registerTest("EmptyLibrary", "Browse an empty material catalog", mandatory, [this]() {
				CLibraryFixture f;
				auto doc = f.browse();
				assertTrue(member(doc, "groups").Empty() && member(doc, "entries").Empty());
			});
			registerTest("GroupOrder", "Order groups by their configured priority", mandatory, [this]() {
				CLibraryFixture f;
				f.post("creategroup", R"({"name":"Other","sortorder":10})");
				auto id = str(f.post("creategroup", R"({"name":"Metals"})"), "groupuuid");
				assertTrue(str(entry(f.browse(), "groups"), "uuid") == id);
			});
			registerTest("UpdateGroup", "Persist both display name and order on an existing group", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.kind->CreateGroup("Other", 1);
				f.post("updategroup", R"({"groupuuid":")" + id + R"(","name":"Alloys","sortorder":4})");
				auto doc = f.browse();
				assertTrue(str(entry(doc, "groups"), "name") == "Alloys" && numberField(entry(doc, "groups"), "sortorder") == 4);
			});
			registerTest("DeleteGroup", "Remove a group from the catalog", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.kind->CreateGroup("Other", 1);
				f.post("deletegroup", R"({"groupuuid":")" + id + R"("})");
				assertTrue(member(f.browse(), "groups").Empty());
			});
			registerTest("MoveEntry", "Change a material name, description and group", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				auto group = f.kind->CreateGroup("Metals", 2);
				f.withEntry("updateentry", id, R"(,"name":"Alloy","description":"A","groupuuid":")" + group + "\"");
				auto doc = f.withEntry("loadentry", id);
				auto& row = member(doc, "entry");
				assertTrue(str(row, "name") == "Alloy" && str(row, "description") == "A" && str(row, "groupuuid") == group);
			});
			registerTest("ArchiveFilter", "Hide archived entries unless explicitly requested", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				f.withEntry("updateentry", id, R"(,"name":"Steel","archived":"1")");
				assertTrue(member(f.browse(), "entries").Empty());
				AMC::CAPIFormFields query;
				query.addRequestParameter("kind", f.kind->GetSchemaType());
				query.addRequestParameter("archived", "1");
				auto doc = f.request(Request::rtGet, "api/library/entries", "", 200, true, query);
				assertTrue(member(entry(doc, "entries"), "archived") == true && str(entry(doc, "entries"), "uuid") == id);
			});
			registerTest("SelectEntry", "Publish selection to the catalog and initiating session", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				assertTrue(str(f.withEntry("selectentry", id), "status") == "selected");
				assertTrue(str(f.browse(), "selectedentryuuid") == id);
				auto group = f.group("materials");
				assertTrue(group->getParameterValueByName("selectedentry") == id && group->getParameterValueByName("selectedversion").empty());
			});
			registerTest("SelectionSessions", "Keep the last clicked material local to each session", mandatory, [this]() {
				CLibraryFixture f;
				auto other = f.session();
				f.withEntry("selectentry", f.create());
				auto group = other->getLegacyParameterHandler(true)->findGroup("home.materials", true);
				assertTrue(group->getParameterValueByName("selectedentry").empty());
			});
			registerTest("NoChange", "Skip revision creation when saving an untouched entry", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				auto result = f.withEntry("commit", id);
				assertTrue(str(result, "status") == "nochanges" && member(f.browse(id), "versions").Size() == 1);
			});
			registerTest("Commit", "Read committed settings through a fresh SDK working copy", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				auto doc = f.withEntry("commit", id, R"(,"name":"Fast","parameters":{"Speed":"17"})");
				assertTrue(str(doc, "status") == "committed" && member(doc, "versionnumber") == 2 && member(doc, "reloaded") == false);
				auto material = own(f.kind->FindEntry(id));
				assertTrue(own(material->CreateWorkingCopy())->GetIntegerParameter("Speed") == 17);
			});
			registerTest("CustomValues", "Escape custom values and replace the old map on commit", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				f.withEntry("commit", id, R"(,"custom":{"grade":"A&B","supplier":"local"})");
				assertTrue(str(entry(f.withEntry("loadentry", id), "custom"), "value") == "A&B");
				f.withEntry("commit", id, R"(,"custom":{"supplier":"other"})");
				auto doc = f.withEntry("loadentry", id);
				assertTrue(member(doc, "custom").Size() == 1 && str(entry(doc, "custom"), "value") == "other");
			});
			registerTest("ClearCustom", "Distinguish omitted custom settings from an explicit empty map", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				f.withEntry("commit", id, R"(,"custom":{"grade":"B"})");
				f.withEntry("commit", id, R"(,"parameters":{"Speed":"20"})");
				assertTrue(member(f.withEntry("loadentry", id), "custom").Size() == 1);
				f.withEntry("commit", id, R"(,"custom":{})");
				assertTrue(member(f.withEntry("loadentry", id), "custom").Empty());
			});
			registerTest("StaleCommit", "Report the winning revision and preserve its settings", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				auto old = str(entry(f.browse(), "entries"), "currentuuid");
				auto winner = f.withEntry("commit", id, R"(,"custom":{"grade":"A"})");
				auto doc = f.withEntry("commit", id, R"(,"custom":{},"baseversionuuid":")" + old + "\"");
				assertTrue(str(doc, "status") == "conflict" && str(doc, "currentuuid") == str(winner, "versionuuid"));
				assertTrue(str(entry(f.withEntry("loadentry", id), "custom"), "value") == "A");
			});
			registerTest("History", "Read historical content without moving the head", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				auto old = str(entry(f.browse(), "entries"), "currentuuid");
				f.withEntry("commit", id, R"(,"custom":{"grade":"B"})");
				auto doc = f.withEntry("loadentry", id, R"(,"versionuuid":")" + old + "\"");
				assertTrue(member(member(doc, "version"), "iscurrent") == false && member(doc, "custom").Empty());
				assertTrue(member(f.browse(id), "versions").Size() == 2);
			});
			registerTest("Restore", "Restoring appends a new current revision with the original content", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				auto old = str(entry(f.browse(), "entries"), "currentuuid");
				f.withEntry("commit", id, R"(,"custom":{"grade":"B"})");
				auto doc = f.withEntry("restoreversion", id, R"(,"versionuuid":")" + old + "\"");
				auto current = f.withEntry("loadentry", id);
				assertTrue(str(doc, "versionuuid") == str(member(current, "version"), "uuid") && str(doc, "versionuuid") != old);
				assertTrue(member(current, "custom").Empty() && member(f.browse(id), "versions").Size() == 3);
			});
			registerTest("Duplicate", "Duplicate the latest content under a new identity", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				f.withEntry("commit", id, R"(,"custom":{"grade":"X"})");
				auto copy = str(f.withEntry("duplicateentry", id, R"(,"name":"Copy")"), "entryuuid");
				assertTrue(copy != id && str(entry(f.withEntry("loadentry", copy), "custom"), "value") == "X");
			});
			registerTest("Package", "Export an entry and import it into a separate database", mandatory, [this]() {
				AMC::CJSONWriter package;
				std::string id;
				{
					CLibraryFixture source;
					id = source.create();
					source.withEntry("commit", id, R"(,"custom":{"grade":"316L"})");
					package.addString("xml", str(source.withEntry("exportentry", id), "xml"));
				}
				CLibraryFixture target;
				assertTrue(str(target.post("importentry", package.saveToString()), "entryuuid") == id);
				assertTrue(str(entry(target.withEntry("loadentry", id), "custom"), "value") == "316L");
			});
			registerTest("VersionEnvelope", "Keep protocol metadata separate from the revision object", mandatory, [this]() {
				CLibraryFixture f;
				auto created = f.post("createentry", R"({"name":"Steel"})");
				auto doc = f.withEntry("loadentry", str(created, "entryuuid"));
				assertTrue(str(created, "version") == str(doc, "protocolversion"));
				unsigned count = 0;
				for (auto it = doc.MemberBegin(); it != doc.MemberEnd(); ++it)
					if (it->name == "version")
						++count;
				assertTrue(count == 1 && member(doc, "version").IsObject());
			});
			registerTest("MissingKind", "Require a library schema in XML", mandatory, [this]() {
				CUIFixture f;
				expectError(LIBMC_ERROR_MISSINGLIBRARYKIND, [&]() { f.configure(R"(<library name="materials"/>)"); });
			});
			registerTest("InvalidSelectEvent", "Reject an invalid selection event name", mandatory, [this]() {
				CUIFixture f;
				expectError(LIBMC_ERROR_INVALIDEVENTNAME, [&]() { f.configure(R"(<library name="materials" kind="test" selectevent="bad event"/>)"); });
			});
			registerTest("UnknownKind", "Report missing runtime registration at request time", mandatory, [this]() {
				CWidgetFixture f;
				f.open(R"(<library name="materials" kind="unknown"/>)");
				auto id = str(item(rootModule(f.render())), "uuid");
				auto doc = f.route(id + "/loadentry", "{}", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_LIBRARYKINDNOTREGISTERED);
			});
			registerTest("EditPermission", "Deny writes from a reader and keep the catalog empty", mandatory, [this]() {
				CLibraryFixture f(R"(editpermission="editmaterials")");
				auto doc = f.post("createentry", R"({"name":"Steel"})", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_LIBRARYEDITNOTPERMITTED);
				assertTrue(member(f.browse(), "entries").Empty());
			});
			registerTest("SelectPermission", "Reject selection without blocking the editor", mandatory, [this]() {
				CLibraryFixture f(R"(selectpermission="selectmaterials")");
				auto id = f.create();
				auto doc = f.withEntry("selectentry", id, "", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_LIBRARYSELECTNOTPERMITTED);
				assertTrue(f.group("materials")->getParameterValueByName("selectedentry").empty());
			});
			registerTest("CommitPermission", "Allow reading a protected entry while denying direct commits", mandatory, [this]() {
				CLibraryFixture f(R"(editpermission="editmaterials")");
				auto id = own(f.kind->CreateEntry("Steel", "", "", f.user->getUUID()))->GetUUID();
				auto doc = f.withEntry("commit", id, R"(,"custom":{"grade":"X"})", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_LIBRARYEDITNOTPERMITTED);
				assertTrue(member(f.withEntry("loadentry", id), "custom").Empty());
			});
			registerTest("UnknownCommand", "Reject unsupported actions on an existing entry", mandatory, [this]() {
				CLibraryFixture f;
				auto doc = f.withEntry("invent", f.create(), "", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_CUSTOMREQUESTNOTSUPPORTED);
			});
			registerTest("MissingEntry", "Report an unregistered entry ID", mandatory, [this]() {
				CLibraryFixture f;
				auto doc = f.withEntry("loadentry", Utils::createUUID(), "", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_INVALIDLIBRARYREQUEST);
			});
			registerTest("InvalidCustom", "Reject non-string metadata without committing a partial edit", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				auto doc = f.withEntry("commit", id, R"(,"parameters":{"Speed":"15"},"custom":{"grade":4})", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_INVALIDLIBRARYREQUEST);
				assertTrue(member(f.browse(id), "versions").Size() == 1);
			});
			registerTest("InvalidSequenceMap", "Require a slot map and preserve the original revision on failure", mandatory, [this]() {
				CLibraryFixture f;
				auto id = f.create();
				auto doc = f.withEntry("commit", id, R"(,"custom":{"grade":"X"},"sequences":[])", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_INVALIDLIBRARYREQUEST);
				assertTrue(member(f.withEntry("loadentry", id), "custom").Empty());
			});
			auto reject = [this, mandatory](const std::string& name, const std::string& command, const std::string& body) {
				registerTest(name, "Reject malformed " + command + " fields", mandatory, [this, command, body]() {
					CLibraryFixture f;
					auto doc = f.post(command, body, 400);
					assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_INVALIDLIBRARYREQUEST);
					assertTrue(member(f.browse(), "entries").Empty());
				});
			};
			reject("MissingName", "createentry", "{}");
			reject("InvalidGroupID", "createentry", R"({"name":"Steel","groupuuid":"invalid"})");
			reject("GroupOrderLimit", "creategroup", R"({"name":"Metals","sortorder":1000001})");
			reject("EmptyEntryID", "selectentry", R"({"entryuuid":""})");
			reject("MissingPackage", "importentry", R"({"xml":false})");
			reject("MissingSlot", "validatesequence", R"({"sequence":{}})");
			registerTest("ParameterDescriptor", "Expose the mapped integer path and default", mandatory, [this]() {
				CLibraryFixture f;
				auto doc = f.withEntry("loadentry", f.create());
				auto& param = entry(doc, "parameters");
				assertTrue(str(param, "path") == "Speed" && str(param, "type") == "integer" && str(param, "value") == "10");
			});
			registerTest("SlotCatalog", "Link optional slots to the matching machine catalog", mandatory, [this]() {
				CLibraryFixture f;
				f.registerSlot();
				auto doc = f.withEntry("loadentry", f.create());
				auto& slot = entry(doc, "slots");
				assertTrue(str(slot, "name") == "path" && member(slot, "required") == false && member(slot, "hasdefault") == false);
				assertTrue(str(entry(member(doc, "catalogs"), "cell"), "type") == "travel");
			});
			registerTest("DefaultSlot", "An optional slot with no resource has no factory sequence", mandatory, [this]() {
				CLibraryFixture f;
				f.registerSlot();
				auto doc = f.post("defaultsequence", R"({"slot":"path"})");
				assertTrue(member(member(doc, "slot"), "hassequence") == false);
			});
			registerTest("ValidateSlot", "Report an unregistered operation without saving it", mandatory, [this]() {
				CLibraryFixture f;
				f.registerSlot();
				auto doc = f.post("validatesequence", R"({"slot":"path","sequence":{"name":"path","operations":[{"type":"unknown"}]}})");
				assertTrue(member(member(doc, "validation"), "valid") == false);
			});
			registerTest("SaveSlot", "Persist a validated sequence and read its steps back", mandatory, [this]() {
				CLibraryFixture f;
				f.registerSlot();
				auto id = f.create();
				f.withEntry("commit", id, R"(,"sequences":{"path":{"name":"path","operations":[{"type":"travel"}]}})");
				auto doc = f.withEntry("loadentry", id);
				auto& slot = entry(doc, "slots");
				assertTrue(member(member(slot, "validation"), "valid") == true);
				assertTrue(str(entry(member(slot, "sequence"), "operations"), "type") == "travel");
			});
		}
	};

	class CUILayerViewTests : public CBehaviorTests {
	public:
		std::string getTestGroupName() override { return "UILayerView"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("MissingPlatform", "Require platform geometry", mandatory, [this]() {
				CUIFixture f;
				expectError(LIBMC_ERROR_PLATFORMINFORMATIONMISSING, [&]() { f.configure(R"(<layerview name="layers"/>)"); });
			});
			registerTest("EmptyBuild", "Render an empty platform without a selected build", mandatory, [this]() {
				CLayerFixture f;
				f.view();
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(member(a, "layercount") == 0 && member(a, "partstateversion") == 0);
				assertTrue(str(a, "builduuid") == Utils::createEmptyUUID() && Utils::stringIsNonEmptyUUIDString(f.platform));
			});
			registerTest("MissingJob", "Keep an unavailable job reference without inventing layers", mandatory, [this]() {
				CLayerFixture f;
				auto id = Utils::createUUID();
				f.view("", R"(<references builduuid=")" + id + R"("/>)");
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(str(a, "builduuid") == id && member(a, "layercount") == 0);
			});
			registerTest("Coordinates", "Expose plate dimensions, origin and padding", mandatory, [this]() {
				CLayerFixture f;
				f.view(R"(paddingx="4" paddingy="6")");
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(member(a, "sizex") == 200 && member(a, "sizey") == 100);
				assertTrue(member(a, "originx") == -5 && member(a, "originy") == 10);
				assertTrue(member(a, "paddingx") == 4 && member(a, "paddingy") == 6);
			});
			registerTest("Transform", "Serialize rotation, pivot and translation independently", mandatory, [this]() {
				CLayerFixture f;
				f.view(R"(transformangle="45" rotationcenterx="1" rotationcentery="2" translationx="-3" translationy="4" showcoordinatesystem="1")");
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(member(a, "transformangle") == 45 && member(a, "showcoordinatesystem") == true);
				assertTrue(member(a, "rotationcenterx") == 1 && member(a, "rotationcentery") == 2);
				assertTrue(member(a, "translationx") == -3 && member(a, "translationy") == 4);
			});
			registerTest("ColorFallback", "Use theme defaults for omitted toolpath colors", mandatory, [this]() {
				CLayerFixture f;
				f.view("", R"(<colors grid="#123456" dark_travel="#112233"/>)");
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(str(a, "color_grid") == "#123456" && str(a, "darkcolor_travel") == "#112233");
				assertTrue(str(a, "color_contour") == "#00aa88" && str(a, "darkcolor_grid") == "#333344");
			});
			registerTest("PointDisplay", "Round trip power range, point sizes and time slider", mandatory, [this]() {
				CLayerFixture f;
				f.view(R"(showtimeslider="1" pointsizebase="3" pointsizefactor="0.5" pointsizemin="1" pointsizemax="8" powerrangemin="low" powerrangemax="high")");
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(member(a, "showtimeslider") == true && member(a, "pointsizefactor") == 0.5);
				assertTrue(member(a, "pointsizebase") == 3 && member(a, "pointsizemin") == 1 && member(a, "pointsizemax") == 8);
				assertTrue(str(a, "powerrangemin") == "low" && str(a, "powerrangemax") == "high");
			});
			registerTest("LabelSlider", "Bind the slider event and platform label to the view", mandatory, [this]() {
				CLayerFixture f;
				f.view("", R"(<label caption="Plate" visible="1" icon="grid"/><slider fixed="1" changeevent="apply"/>)");
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(str(a, "labelcaption") == "Plate" && str(a, "labelicon") == "grid" && member(a, "labelvisible") == true);
				assertTrue(str(a, "sliderchangeevent") == "apply" && member(a, "sliderfixed") == true);
			});
			registerTest("CardVisibility", "Keep the card title and subtitle on a hidden layer view", mandatory, [this]() {
				CLayerFixture f;
				f.view("", "", R"(visible="0" cardstyle="flat" title="Build" subtitle="Preview")");
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(member(a, "visible") == false && str(a, "cardstyle") == "flat");
				assertTrue(str(a, "title") == "Build" && str(a, "subtitle") == "Preview");
			});
			registerTest("References", "Read explicit execution and fallback scatterplot references", mandatory, [this]() {
				CLayerFixture f;
				auto execution = Utils::createUUID();
				auto plot = Utils::createUUID();
				f.view(R"(scatterplotuuid=")" + plot + "\"", R"(<references executionuuid=")" + execution + R"("/>)");
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(str(a, "executionuuid") == execution && str(a, "scatterplotuuid") == plot);
			});
			registerTest("UnknownBaseImage", "Report missing platform artwork during UI setup", mandatory, [this]() {
				CUIFixture f;
				expectError(LIBMC_ERROR_RESOURCEENTRYNOTFOUND, [&]() {
					f.configure(R"(<layerview name="layers"><platform sizex="5" sizey="5" originx="0" originy="0" baseimage="unknown"/></layerview>)");
				});
			});
			registerTest("BuildLayers", "Derive the layer count from an uploaded 3MF", mandatory, [this]() {
				CLayerFixture f;
				auto build = f.showBuild();
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(str(a, "builduuid") == build->GetBuildUUID() && member(a, "layercount") == 3);
			});
			registerTest("PartState", "Reflect disabled parts in the platform version", mandatory, [this]() {
				CLayerFixture f;
				auto build = f.showBuild();
				auto path = own(build->CreateToolpathAccessor());
				auto before = numberField(attrs(rootModule(f.render())), "partstateversion");
				auto part = own(path->GetPart(0));
				build->DisablePart(part->GetUUID());
				assertTrue(numberField(attrs(rootModule(f.render())), "partstateversion") > before);
			});
			registerTest("Navigate", "Move between the first and last layers of a real build", mandatory, [this]() {
				CLayerFixture f;
				auto build = f.showBuild();
				f.change(2);
				assertTrue(f.current() == 2);
				f.change(0);
				assertTrue(f.current() == 0);
			});
			registerTest("SessionLayers", "Keep layer selection local to the initiating viewer", mandatory, [this]() {
				CLayerFixture f;
				auto build = f.showBuild();
				auto other = f.session();
				f.change(1);
				assertTrue(f.current() == 1);
				f.auth = other;
				assertTrue(f.current() == 0);
			});
			registerTest("LastIndex", "Reject the exclusive upper bound without moving the slider", mandatory, [this]() {
				CLayerFixture f;
				auto build = f.showBuild();
				f.change(1);
				auto error = f.route(f.platform + "/changelayer", R"({"targetlayer":3})", 400);
				assertTrue(numberField(error, "errorcode") == LIBMC_ERROR_INVALIDLAYERINDEX && f.current() == 1);
			});
			registerTest("NoBuildSelection", "Reject navigation before a build is available", mandatory, [this]() {
				CLayerFixture f;
				f.view();
				auto doc = f.route(f.platform + "/changelayer", R"({"targetlayer":0})", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_INVALIDLAYERINDEX);
			});
			registerTest("InvalidTarget", "Reject missing, negative, oversized and fractional indices", mandatory, [this]() {
				CLayerFixture f;
				auto build = f.showBuild();
				f.change(2);
				for (auto body : {"{}", R"({"targetlayer":-1})", R"({"targetlayer":4294967296})", R"({"targetlayer":1.5})"}) {
					auto doc = f.route(f.platform + "/changelayer", body, 400);
					assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_MISSINGCUSTOMREQUESTLAYER && f.current() == 2);
				}
			});
			registerTest("SyncedLayer", "Apply machine changes once and preserve manual navigation between changes", mandatory, [this]() {
				CLayerFixture f;
				auto group = f.parameters->addGroup("job", "Job");
				group->addNewIntParameter("layer", "Layer", 1);
				f.system()->stateMachineData()->registerParameterHandler("main", f.parameters, f.clock);
				auto build = f.build(3);
				build->LoadToolpath();
				f.view(R"(sync:layerindex="main.job.layer")", R"(<references builduuid=")" + build->GetBuildUUID() + R"("/>)");
				assertTrue(f.current() == 1);
				f.change(2);
				assertTrue(f.current() == 2);
				group->setIntParameterValueByName("layer", 0);
				assertTrue(f.current() == 0);
			});
		}
	};

	class CUISceneTests : public CBehaviorTests {
	public:
		std::string getTestGroupName() override { return "UIScene"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("EmptyScene", "Start a visible scene without instances", mandatory, [this]() {
				CSceneFixture f;
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(str(a, "caption") == "Parts" && member(a, "visible") == true && member(a, "instances").Empty());
			});
			registerTest("MissingSceneBuild", "Leave the scene usable when the job has disappeared", mandatory, [this]() {
				CSceneFixture f;
				f.select(Utils::createUUID());
				assertTrue(member(attrs(rootModule(f.render())), "instances").Empty());
				auto build = f.build();
				f.select(build->GetBuildUUID());
				assertTrue(Utils::stringIsNonEmptyUUIDString(f.mesh()));
			});
			registerTest("BuildMesh", "Register the tetrahedron from the uploaded toolpath in the mesh handler", mandatory, [this]() {
				CSceneFixture f;
				auto build = f.build();
				f.select(build->GetBuildUUID());
				auto id = f.mesh();
				auto mesh = f.system()->getMeshHandlerInstance()->findMeshEntity(id, true);
				assertTrue(mesh->getNodeCount() == 4 && mesh->getFaceCount() == 4 && mesh->getEdgeCount() == 6);
			});
			registerTest("ReuseMesh", "Repeated renders reuse the registered mesh and instance UUID", mandatory, [this]() {
				CSceneFixture f;
				auto build = f.build();
				f.select(build->GetBuildUUID());
				auto id = f.mesh();
				auto doc = f.render();
				auto& instance = entry(attrs(rootModule(doc)), "instances");
				assertTrue(str(instance, "uuid") == id && str(instance, "meshuuid") == id && str(instance, "type") == "glsceneinstance");
			});
			registerTest("ClearScene", "Remove displayed geometry when the build is cleared", mandatory, [this]() {
				CSceneFixture f;
				auto build = f.build();
				f.select(build->GetBuildUUID());
				assertTrue(Utils::stringIsNonEmptyUUIDString(f.mesh()));
				f.select(Utils::createEmptyUUID());
				assertTrue(member(attrs(rootModule(f.render())), "instances").Empty());
			});
			registerTest("SessionScene", "Share geometry without sharing the selected build", mandatory, [this]() {
				CSceneFixture f;
				auto build = f.build();
				f.select(build->GetBuildUUID());
				auto id = f.mesh();
				f.auth = f.session();
				assertTrue(member(attrs(rootModule(f.render())), "instances").Empty());
				f.select(build->GetBuildUUID());
				assertTrue(f.mesh() == id);
			});
			registerTest("ModelIdentity", "Keep the mesh, model and instance identifiers distinct", mandatory, [this]() {
				auto model = sceneModel();
				auto id = Utils::createUUID();
				AMC::CUIModule_GLSceneInstance instance(id, "first", model);
				assertTrue(instance.getModel() == model && instance.getUUID() == id && instance.getName() == "first");
				assertTrue(model->getName() == "part" && model->getResourceName() == "sample" && model->getUUID() != model->getMeshUUID());
			});
			registerTest("IdentityMatrix", "Initialize all nine components of the identity transform", mandatory, [this]() {
				CUIFixture f;
				AMC::CUIModule_GLSceneInstance instance(Utils::createUUID(), "first", sceneModel());
				for (unsigned row = 0; row < 3; ++row)
					for (unsigned col = 0; col < 3; ++col)
						assertTrue(instance.getMatrix(row, col).evaluateNumberValue(f.system->stateMachineData()) == (row == col ? 1 : 0));
			});
			registerTest("MatrixBounds", "Reject invalid matrix coordinates without changing adjacent values", mandatory, [this]() {
				CUIFixture f;
				AMC::CUIModule_GLSceneInstance instance(Utils::createUUID(), "first", sceneModel());
				AMC::CUIExpression value;
				value.setFixedValue("-2");
				instance.setMatrix(1, 2, value);
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { instance.setMatrix(3, 2, value); });
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { instance.getMatrix(0, 3); });
				assertTrue(instance.getMatrix(1, 2).evaluateNumberValue(f.system->stateMachineData()) == -2);
				assertTrue(instance.getMatrix(2, 1).evaluateNumberValue(f.system->stateMachineData()) == 0);
			});
			registerTest("Position", "Round trip independent XYZ expressions", mandatory, [this]() {
				CUIFixture f;
				AMC::CUIModule_GLSceneInstance instance(Utils::createUUID(), "first", sceneModel());
				AMC::CUIExpression x, y, z;
				x.setFixedValue("1.5");
				y.setFixedValue("-2");
				z.setFixedValue("7");
				instance.setPosition(x, y, z);
				instance.getPosition(z, x, y);
				auto data = f.system->stateMachineData();
				assertTrue(z.evaluateNumberValue(data) == 1.5 && x.evaluateNumberValue(data) == -2 && y.evaluateNumberValue(data) == 7);
			});
			registerTest("MissingModel", "An instance must own a model", mandatory, [this]() {
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { AMC::CUIModule_GLSceneInstance instance(Utils::createUUID(), "part", nullptr); });
			});
			auto reject = [this, mandatory](const std::string& name, const std::string& xml, LibMCResult error) {
				registerTest(name, "Reject invalid glscene configuration", mandatory, [this, xml, error]() {
					CWidgetFixture f;
					expectError(error, [&]() { f.open(R"(<glscene name="scene">)" + xml + "</glscene>"); });
				});
			};
			reject("UnnamedModel", R"(<models><model resource="piece"/></models>)", LIBMC_ERROR_EMPTYGLMODELNAME);
			reject("InvalidModelName", R"(<models><model name="bad name" resource="piece"/></models>)", LIBMC_ERROR_INVALIDGLMODELNAME);
			reject("UnknownResource", R"(<models><model name="part" resource="missing"/></models>)", LIBMC_ERROR_MODELGLRESOURCENOTFOUND);
			reject("UnnamedInstance", R"(<scene><instance model="part"/></scene>)", LIBMC_ERROR_EMPTYGLINSTANCENAME);
			reject("MissingReference", R"(<scene><instance name="first"/></scene>)", LIBMC_ERROR_EMPTYGLINSTANCEMODEL);
			reject("InvalidReference", R"(<scene><instance name="first" model="bad name"/></scene>)", LIBMC_ERROR_INVALIDGLINSTANCEMODEL);
			reject("UnknownReference", R"(<scene><instance name="first" model="missing"/></scene>)", LIBMC_ERROR_GLINSTANCEMODELNOTFOUND);
		}
	};

	class CUIGraphicsTests : public CBehaviorTests {
	public:
		std::string getTestGroupName() override { return "UIGraphics"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("DefaultViewport", "Use a hundred-unit viewport with the grid hidden", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<graphic name="bed"/>)");
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(member(a, "viewminx") == 0 && member(a, "viewmaxy") == 100 && member(a, "showgrid") == false);
			});
			registerTest("Viewport", "Serialize negative coordinates and grid visibility", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<graphic name="bed" caption="XY"><view minx="-10" miny="-20" maxx="5" maxy="8" showgrid="true"/></graphic>)");
				auto doc = f.render();
				auto& a = attrs(rootModule(doc));
				assertTrue(str(a, "caption") == "XY" && member(a, "showgrid") == true);
				assertTrue(member(a, "viewminx") == -10 && member(a, "viewminy") == -20 && member(a, "viewmaxx") == 5 && member(a, "viewmaxy") == 8);
			});
			registerTest("ImageStack", "Preserve raster size limits and SVG drawing order", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<graphic name="bed"><image resource="plate" x="1" y="2" maxwidth="30" maxheight="60"/><svgimage resource="head"/></graphic>)");
				auto doc = f.render();
				auto& image = attrs(child(rootModule(doc)));
				auto& svg = attrs(child(rootModule(doc), 1));
				assertTrue(str(image, "resource") == "plate" && member(image, "maxwidth") == 30 && member(image, "maxheight") == 60);
				assertTrue(str(svg, "resource") == "head" && member(svg, "z") == 50 && member(svg, "scalex") == 1);
			});
			registerTest("SVGTransform", "Preserve SVG scale, depth and rotation", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<graphic name="bed"><svgimage resource="laser" z="7" scalex="2" scaley="0.5" angle="90"/></graphic>)");
				auto doc = f.render();
				auto& a = attrs(child(rootModule(doc)));
				assertTrue(member(a, "z") == 7 && member(a, "angle") == 90 && member(a, "scalex") == 2 && member(a, "scaley") == 0.5);
			});
			registerTest("LinearMotion", "Interpolate both coordinates and clamp motion outside its interval", mandatory, [this]() {
				CMotionFixture f;
				f.motion(R"(from="0" to="10" deltax="20" deltay="-6")");
				assertTrue(f.at(13, 1));
				f.axis->setDoubleParameterValueByName("position", -1);
				assertTrue(f.at(3, 4));
				f.axis->setDoubleParameterValueByName("position", 12);
				assertTrue(f.at(23, -2));
			});
			registerTest("ReverseMotion", "Support descending parameter ranges", mandatory, [this]() {
				CMotionFixture f;
				f.motion(R"(from="10" to="0" deltax="10" deltay="0")");
				f.axis->setDoubleParameterValueByName("position", 8);
				assertTrue(f.at(5, 4));
			});
			registerTest("ComposeMotion", "Accumulate transforms against the original position", mandatory, [this]() {
				CMotionFixture f;
				f.motion(R"(from="0" to="10" deltax="4" deltay="6")",
					R"(<linearmotion parameter="main.stage.position" from="0" to="5" deltax="2" deltay="-3"/>)");
				assertTrue(f.at(7, 4));
			});
			registerTest("StationaryMotion", "Leave coordinates unchanged for a zero-width interval", mandatory, [this]() {
				CMotionFixture f;
				f.motion(R"(from="5" to="5" deltax="20" deltay="-6")");
				assertTrue(f.at(3, 4));
			});
			registerTest("InvalidMotion", "Require the interval and displacement for a mapped axis", mandatory, [this]() {
				expectError(LIBMC_ERROR_INVALIDTRANSFORMINTERVAL, [&]() { CMotionFixture().motion(R"(from="0")"); });
				expectError(LIBMC_ERROR_INVALIDTRANSFORMCOORDINATE, [&]() { CMotionFixture().motion(R"(from="0" to="5" deltax="1")"); });
			});
			auto reject = [this, mandatory](const std::string& name, const std::string& xml, LibMCResult error) {
				registerTest(name, "Reject invalid graphic configuration", mandatory, [this, xml, error]() {
					CUIFixture f;
					expectError(error, [&]() { f.configure(R"(<graphic name="bed">)" + xml + "</graphic>"); });
				});
			};
			reject("IncompleteView", R"(<view minx="0" miny="0" maxx="5"/>)", LIBMC_ERROR_VIEWPORTCOORDMISSING);
			reject("ReversedView", R"(<view minx="1" miny="2" maxx="0" maxy="5"/>)", LIBMC_ERROR_INVALIDVIEWPORTCOORD);
			reject("ExtremeView", R"(<view minx="0" miny="0" maxx="1" maxy="1000001"/>)", LIBMC_ERROR_INVALIDVIEWPORTCOORD);
			reject("InvalidImageName", R"(<svgimage name="bad name" resource="laser"/>)", LIBMC_ERROR_INVALIDITEMPATH);
			reject("MissingSVGResource", R"(<svgimage name="head"/>)", LIBMC_ERROR_EXPRESSIONVALUEMISSING);
			reject("MissingMotionParameter", R"(<svgimage resource="laser"><linearmotion/></svgimage>)", LIBMC_ERROR_INVALIDPARAMETERPATH);
		}
	};

	class CUIFormsTests : public CBehaviorTests {
	public:
		std::string getTestGroupName() override { return "UIForms"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("NumericValidation", "Send the validation message, limits, and units without rounding", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<form name="editor"><edit name="power" prefix="P" suffix="W" validation="double" validationmessage="Range" minvalue="-0.5" maxvalue="1.25"/></form>)");
				auto doc = f.render();
				auto& a = control(doc);
				assertTrue(str(a, "validation") == "double" && str(a, "validationmessage") == "Range");
				assertTrue(str(a, "prefix") == "P" && str(a, "suffix") == "W");
				assertTrue(str(a, "minvalue") == "-0.5" && str(a, "maxvalue") == "1.25");
			});
			registerTest("MemoOptions", "Allow a hundred visible rows with automatic scrolling", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<form name="editor"><memo name="log" rows="100" autoscroll="1" readonly="1"/></form>)");
				auto doc = f.render();
				auto& a = control(doc);
				assertTrue(member(a, "rows") == 100 && member(a, "autoscroll") == true && member(a, "readonly") == true);
			});
			registerTest("ActionDefaults", "Provide the built-in save and cancel captions", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<form name="editor"><actionbar/></form>)");
				auto doc = f.render();
				auto& a = control(doc);
				assertTrue(str(a, "submitcaption") == "Save" && str(a, "cancelcaption") == "Cancel" && member(a, "optimistic") == false);
			});
			registerTest("ActionEvents", "Keep submit, cancel and validate event destinations distinct", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<form name="editor"><actionbar submitevent="apply" cancelevent="close" validateevent="inspect" optimistic="1" submitcaption="Publish"/></form>)");
				auto doc = f.render();
				auto& a = control(doc);
				assertTrue(str(a, "submitevent") == "apply" && str(a, "cancelevent") == "close" && str(a, "validateevent") == "inspect");
				assertTrue(str(a, "submitcaption") == "Publish" && member(a, "optimistic") == true);
			});
			registerTest("IntegerCombo", "Serialize numeric choices as integers", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<form name="editor"><combobox name="count" value="2"><item value="2" text="Two"/></combobox></form>)");
				auto doc = f.render();
				assertTrue(member(control(doc), "value") == 2 && member(attrs(child(child(item(rootModule(doc))))), "value") == 2);
			});
			registerTest("EnumBinding", "Expose deprecated choices with notes and omit retired ones", mandatory, [this]() {
				CBoundFormFixture f;
				f.addEnum();
				f.form(R"(<combobox name="mode" sync:value="main.job.mode"/>)");
				auto doc = f.render();
				auto& combo = child(item(rootModule(doc)));
				assertTrue(str(attrs(combo), "value") == "run" && member(combo, "submodules").Size() == 2);
				auto& option = attrs(child(combo, 1));
				assertTrue(str(option, "value") == "slow" && str(option, "status") == "deprecated" && str(option, "note") == "Use run");
			});
			registerTest("EnumConflict", "Reject manual choices on a parameter-defined enumeration", mandatory, [this]() {
				CBoundFormFixture f;
				f.addEnum();
				expectError(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, [&]() {
					f.form(R"(<combobox name="mode" sync:value="main.job.mode"><item value="manual" text="Manual"/></combobox>)");
				});
			});
			registerTest("LiveControls", "Update a numeric input and its calculated readout together", mandatory, [this]() {
				CBoundFormFixture f;
				f.form(R"(<number name="copies" sync:value="main.job.count" sync:unit="main.job.unit" stepbuttons="1"/>)"
					R"(<calculated name="result" sync:value="main.job.count" format="integer" sync:unit="main.job.unit"/>)");
				auto first = f.render();
				assertTrue(str(control(first), "value") == "2" && member(control(first), "stepbuttons") == true);
				f.group->setIntParameterValueByName("count", 9);
				f.group->setParameterValueByName("unit", "cm");
				auto updated = f.render();
				assertTrue(str(control(updated), "value") == "9" && str(control(updated, 1), "value") == "9");
				assertTrue(str(control(updated, 1), "format") == "integer" && str(control(updated, 1), "unit") == "cm");
			});
			registerTest("ConditionalControls", "Reflect machine activity in both disabled and read-only flags", mandatory, [this]() {
				CBoundFormFixture f;
				f.form(R"(<edit name="label" sync:disabled="main.job.busy"/><slider name="speed" sync:readonly="main.job.busy"/>)");
				auto first = f.render();
				assertTrue(member(control(first), "disabled") == false && member(control(first, 1), "readonly") == false);
				f.group->setBoolParameterValueByName("busy", true);
				auto busy = f.render();
				assertTrue(member(control(busy), "disabled") == true && member(control(busy, 1), "readonly") == true);
			});
			registerTest("SessionPanel", "Toggle an editor and its enabled state independently across sessions", mandatory, [this]() {
				CUIFixture f;
				f.configure(R"(<content name="panel" sync:visible="session.open"><form name="editor"><edit name="title" sync:disabled="not session.open"/></form></content>)",
					R"(<sessionvariables><parameter name="open" type="bool" default="0"/></sessionvariables>)");
				auto other = f.session();
				f.auth->getFrontendState()->setSessionVariableAsBool("open", true);
				auto visible = f.render();
				assertTrue(member(attrs(rootModule(visible)), "visible") == true && member(attrs(child(item(child(rootModule(visible))))), "disabled") == false);
				f.auth = other;
				auto hidden = f.render();
				assertTrue(member(attrs(rootModule(hidden)), "visible") == false && member(attrs(child(item(child(rootModule(hidden))))), "disabled") == true);
			});
			registerTest("ScalarBinding", "Expose a scalar function editor for a mapped calibration", mandatory, [this]() {
				CBoundFormFixture f;
				auto curve = std::make_shared<AMC::CScalarFunctionDefinition>();
				curve->setDefaultPoints({{0, 0}, {100, 25}});
				f.group->addNewScalarFunctionParameter("power", "Power", curve);
				f.group->setParameterConfigurationMapping("power", "test.settings", "Laser/Power");
				f.form(R"(<scalarfunction name="curve" sync:value="main.job.power" changeevent="apply" showinverse="1"/>)");
				auto doc = f.render();
				assertTrue(str(control(doc), "changeevent") == "apply" && !str(control(doc), "value").empty());
			});
			registerTest("FileBinding", "Expose a mapped file input with an empty initial asset", mandatory, [this]() {
				CBoundFormFixture f;
				f.group->addNewAssetParameter("asset", "Correction", std::make_shared<AMC::CAssetDefinition>("correction", ".ct5", 4, ""));
				f.group->setParameterConfigurationMapping("asset", "test.settings", "Laser/File");
				f.form(R"(<file name="upload" sync:value="main.job.asset" changeevent="apply"/>)");
				auto doc = f.render();
				assertTrue(str(control(doc), "changeevent") == "apply" && !Utils::stringIsNonEmptyUUIDString(str(control(doc), "value")));
			});
			registerTest("UnmappedAsset", "Require a configuration mapping for an upload control", mandatory, [this]() {
				CBoundFormFixture f;
				f.group->addNewAssetParameter("asset", "Correction", std::make_shared<AMC::CAssetDefinition>("correction", ".ct5", 4, ""));
				expectError(LIBMC_ERROR_INVALIDASSETDEFINITION, [&]() { f.form(R"(<file name="upload" sync:value="main.job.asset"/>)"); });
			});
			registerTest("UUIDListBinding", "Bind a bounded UUID list and preserve its serialized value", mandatory, [this]() {
				CBoundFormFixture f;
				f.group->addNewUUIDListParameter("parts", "Parts", std::make_shared<AMC::CUUIDListDefinition>(true, 0, 5));
				f.form(R"(<uuidlist name="selected" sync:value="main.job.parts" changeevent="inspect"/>)");
				auto doc = f.render();
				assertTrue(str(control(doc), "changeevent") == "inspect" && str(control(doc), "value") == f.group->getParameterValueByName("parts"));
			});
			registerTest("InvalidLayout", "Reject unsupported form arrangements", mandatory, [this]() {
				CUIFixture f;
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { f.configure(R"(<form name="editor" layout="diagonal"/>)"); });
			});
			registerTest("RejectedEdit", "Keep the last accepted field and session value after a rejected post", mandatory, [this]() {
				CUIFixture f;
				f.configureForm();
				auto id = str(child(item(rootModule(f.render()))), "uuid");
				auto prefix = "{\"" + id + "\":";
				auto applied = f.ui->handleEvent("apply", id, prefix + R"("accepted"})", "", f.auth);
				assertTrue(applied.getErrorCode() == 0);
				auto rejected = f.ui->handleEvent("apply", id, prefix + "[]}", "", f.auth);
				assertTrue(rejected.getErrorCode() == LIBMC_ERROR_INVALIDEVENTPARAMETERS);
				assertTrue(f.auth->getFrontendState()->getSessionVariable("label") == "accepted");
				assertTrue(str(control(f.render()), "value") == "accepted");
			});
			auto reject = [this, mandatory](const std::string& name, const std::string& xml, LibMCResult error) {
				registerTest(name, "Reject invalid form configuration", mandatory, [this, xml, error]() {
					CBoundFormFixture f;
					expectError(error, [&]() { f.form(xml); });
				});
			};
			reject("MemoOverflow", R"(<memo name="log" rows="101"/>)", LIBMC_ERROR_INVALIDPARAM);
			reject("MissingControlName", R"(<number/>)", LIBMC_ERROR_FORMENTITYNAMEMISSING);
			reject("DuplicateNestedField", R"(<section name="group"><edit name="x"/><number name="x"/></section>)", LIBMC_ERROR_DUPLICATEPARAMETERGROUPNAME);
			reject("UnboundCurve", R"(<scalarfunction name="curve" value="constant"/>)", LIBMC_ERROR_INVALIDEXPRESSIONVALUE);
			reject("WrongCurveType", R"(<scalarfunction name="curve" sync:value="main.job.count"/>)", LIBMC_ERROR_PARAMETERISNOTASCALARFUNCTION);
			reject("WrongAssetType", R"(<file name="file" sync:value="main.job.count"/>)", LIBMC_ERROR_PARAMETERISNOTANASSET);
			reject("WrongListType", R"(<uuidlist name="parts" sync:value="main.job.count"/>)", LIBMC_ERROR_PARAMETERISNOTAUUIDLIST);
		}
	};

	class CUIRequestsTests : public CBehaviorTests {
	public:
		std::string getTestGroupName() override { return "UIRequests"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("WidgetMethod", "Restrict widget commands to POST", mandatory, [this]() {
				CLibraryFixture f;
				auto error = f.route(f.widget + "/createentry", "{}", 400, Request::rtGet);
				assertTrue(numberField(error, "errorcode") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("WidgetCommand", "Normalize mixed-case commands before dispatch", mandatory, [this]() {
				CLibraryFixture f;
				auto doc = f.post("CrEaTeEnTrY", R"({"name":"Steel"})");
				assertTrue(str(doc, "entryuuid") == str(entry(f.browse(), "entries"), "uuid"));
			});
			registerTest("WidgetPath", "Reject incomplete paths, missing separators and extra segments", mandatory, [this]() {
				CLibraryFixture f;
				for (const auto& path : {std::string("short"), f.widget + "/", f.widget + "-loadentry", f.widget + "/load/entry"}) {
					auto doc = f.route(path, "{}", 400);
					assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_INVALIDWIDGETREQUEST, path);
				}
			});
			registerTest("UnknownWidget", "Reject a well-formed UUID that belongs to no widget", mandatory, [this]() {
				CLibraryFixture f;
				auto doc = f.route(Utils::createUUID() + "/createentry", R"({"name":"Steel"})", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_MODULEITEMNOTFOUND && member(f.browse(), "entries").Empty());
			});
			registerTest("UnauthorizedWidget", "Reject an unauthorized write before attempting to decode the body", mandatory, [this]() {
				CLibraryFixture f;
				auto doc = f.request(Request::rtPost, "api/widget/" + f.widget + "/createentry", "[", 403, false);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_SESSIONNOTAUTHORIZED && member(f.browse(), "entries").Empty());
			});
			registerTest("MalformedWidget", "Reject truncated and non-object widget payloads before dispatch", mandatory, [this]() {
				CLibraryFixture f;
				for (auto body : {"{", "[]", "true", "null", "42", R"("text")"}) {
					auto doc = f.post("createentry", body, 400);
					assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_COULDNOTPARSEJSONREQUEST, body);
				}
				assertTrue(member(f.browse(), "entries").Empty());
			});
			registerTest("LegacyRoute", "Leave the unregistered UI endpoint inaccessible", mandatory, [this]() {
				CWidgetFixture f;
				auto doc = f.request(Request::rtGet, "api/ui", "", 404);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_URLNOTFOUND);
			});
			registerTest("SessionRequired", "Authorize frontend, event and validation requests before dispatch", mandatory, [this]() {
				CWidgetFixture f;
				for (auto path : {"api/frontend/metrics", "api/event", "api/validate"}) {
					auto doc = f.request(Request::rtPost, path, "{}", 403, false);
					assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_SESSIONNOTAUTHORIZED, path);
				}
			});
			registerTest("FrontendMetricsShape", "Reject non-object metrics at the shared JSON boundary", mandatory, [this]() {
				CWidgetFixture f;
				f.configureForm();
				auto doc = f.send("frontend/metrics", "[]", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_COULDNOTPARSEJSONREQUEST);
			});
			registerTest("StreamScopeShape", "Require a string for the active page scope", mandatory, [this]() {
				CWidgetFixture f;
				f.configureForm();
				auto body = R"({"client":")" + Utils::createUUID() + R"(","pages":["home"]})";
				auto doc = f.send("frontend/streamscope", body, 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("EventName", "Require an event name on both dispatch routes", mandatory, [this]() {
				CWidgetFixture f;
				f.configureForm();
				for (auto path : {"event", "validate"})
					assertTrue(numberField(f.send(path, "{}", 400), "errorcode") == LIBMC_ERROR_EVENTNAMENOTFOUND);
			});
			registerTest("EventValues", "Reject arrays in place of the form field map", mandatory, [this]() {
				CWidgetFixture f;
				f.configureForm();
				for (auto path : {"event", "validate"}) {
					auto doc = f.send(path, R"({"eventname":"apply","formvalues":[]})", 400);
					assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_INVALIDFORMVALUES, path);
				}
			});
			registerTest("EventParameters", "Reject scalar event parameter containers", mandatory, [this]() {
				CWidgetFixture f;
				f.configureForm();
				auto doc = f.send("event", R"({"eventname":"inspect","parameters":false})", 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_INVALIDFORMVALUES);
			});
			registerTest("ApplyForm", "Route a typed event field to the real UI plugin", mandatory, [this]() {
				CWidgetFixture f;
				f.configureForm();
				auto id = str(child(item(rootModule(f.render()))), "uuid");
				auto body = R"({"eventname":"apply","senderuuid":")" + id + R"(","formvalues":{")" + id + R"(":17}})";
				auto doc = f.send("event", body);
				assertTrue(member(doc, "actions").IsArray() && f.auth->getFrontendState()->getSessionVariable("label") == "17");
			});
			registerTest("EventError", "Expose dispatch errors without emitting actions", mandatory, [this]() {
				CWidgetFixture f;
				f.configureForm();
				auto body = R"({"eventname":"inspect","senderuuid":")" + Utils::createUUID() + R"("})";
				auto doc = f.send("event", body);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_COULDNOTFINDEVENTSENDERPAGE && !doc.HasMember("actions"));
			});
			registerTest("ValidationSuccess", "Accept a successful event from a registered form sender", mandatory, [this]() {
				CWidgetFixture f;
				f.configureForm();
				auto id = str(child(item(rootModule(f.render()))), "uuid");
				auto doc = f.send("validate", R"({"eventname":"inspect","senderuuid":")" + id + R"("})");
				assertTrue(member(doc, "valid") == true && !doc.HasMember("errors"));
			});
			registerTest("ValidationSender", "Prevent an unresolved sender from reporting successful validation", mandatory, [this]() {
				CWidgetFixture f;
				f.configureForm();
				auto body = R"({"eventname":"inspect","senderuuid":")" + Utils::createUUID() + R"("})";
				auto doc = f.send("validate", body, 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_COULDNOTFINDEVENTSENDERPAGE && !doc.HasMember("valid"));
			});
			registerTest("ValidationPayload", "Preserve session state when validation rejects a nested field", mandatory, [this]() {
				CWidgetFixture f;
				f.configureForm();
				auto id = str(child(item(rootModule(f.render()))), "uuid");
				auto body = R"({"eventname":"apply","senderuuid":")" + id + R"(","formvalues":{")" + id + R"(":{}}})";
				auto doc = f.send("validate", body, 400);
				assertTrue(numberField(doc, "errorcode") == LIBMC_ERROR_INVALIDEVENTPARAMETERS);
				assertTrue(f.auth->getFrontendState()->getSessionVariable("label") == "initial");
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerAdvancedUITests()
{
	registerTestGroup(std::make_shared<CUILibraryTests>());
	registerTestGroup(std::make_shared<CUILayerViewTests>());
	registerTestGroup(std::make_shared<CUISceneTests>());
	registerTestGroup(std::make_shared<CUIGraphicsTests>());
	registerTestGroup(std::make_shared<CUIFormsTests>());
	registerTestGroup(std::make_shared<CUIRequestsTests>());
}
