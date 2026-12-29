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
#include "amc_ui_frontendsnapshot.hpp"
#include "amc_jsonwriter.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_parameterhandler.hpp"
#ifndef __AMCIMPL_UI_MODULE
#define __AMCIMPL_UI_MODULE
#endif
#include "amc_ui_module_contentitem_form.hpp"

namespace AMCUnitTest {

	class CBoundaryTests : public CBehaviorTests {
		void formSnapshot()
		{
			using Form = AMC::CUIModule_ContentForm;
			auto machine = std::make_shared<AMC::CStateMachineData>();
			Form form(machine, "settings", "main.controls", true);
			pugi::xml_document xml;
			if (!xml.load_string(R"(<form>
				<edit name="power" caption="Power" value="10" validation="double" minvalue="0" maxvalue="100" changeevent="changed"/>
				<edit name="label" caption="Name" value="sample"/>
			</form>)"))
				throw std::runtime_error("Invalid form fixture");
			auto parse = [&]() {
				Form::parseXmlFormNode(xml.child("form"), form.getItemPath(), machine,
					[&](auto entity) { form.addEntity(entity); });
			};
			parse();
			auto clock = std::make_shared<AMCCommon::CChrono>();
			AMC::CParameterHandler variables("client", clock, std::make_shared<AMC::CFrontendChangeCounter>());
			form.populateClientVariables(&variables);
			auto power = form.findEntityByName("power");
			auto id = power->getUUID();
			auto snapshot = [&]() {
				AMC::CJSONWriter writer;
				AMC::CJSONWriterArray modules(writer), pages(writer);
				for (auto entity : form.getEntities()) {
					AMC::CJSONWriterObject attrs(writer), module(writer);
					entity->addContentToJSON(writer, attrs, &variables);
					module.addString("uuid", entity->getUUID());
					module.addObject("attributes", attrs);
					modules.addObject(module);
				}
				AMC::CJSONWriterObject page(writer);
				page.addString("uuid", "main");
				page.addArray("modules", modules);
				pages.addObject(page);
				writer.addArray("pages", pages);
				rapidjson::Document json;
				json.Parse(writer.saveToString().c_str());
				AMC::CUIFrontendSnapshot result;
				result.readFromFrontendJSON(json);
				return result;
			};

			auto initial = snapshot();
			assertTrue(initial.getValue(id, "value") == "\"10\"");
			assertTrue(initial.getValue(id, "validation") == "\"double\"");
			assertTrue(initial.getValue(id, "changeevent") == "\"changed\"");
			assertTrue(std::stod(initial.getValue(id, "maxvalue")) == 100);
			expectError(LIBMC_ERROR_FORMENTITYNOTFOUND, [&]() {
				form.setEventPayloadValue("changed", Utils::createUUID(), "ignored", &variables);
			});
			assertTrue(initial.equals(snapshot()));

			form.setEventPayloadValue("changed", id, "42", &variables);
			auto changed = snapshot();
			auto patch = AMC::CUIFrontendPatch::createDiff(initial, changed);
			assertTrue(patch.getChanges().size() == 1 && patch.getChanges().at(id).size() == 1);
			assertTrue(changed.getValue(id, "value") == "\"42\"");
			AMC::CUIFrontendRevisionLog revisions;
			auto first = revisions.publish(changed, "main", 0);
			form.setEventPayloadValue("changed", id, "42", &variables);
			auto repeat = revisions.publish(snapshot(), "main", first.m_nRevision);
			assertTrue(repeat.m_nRevision == first.m_nRevision && repeat.m_Patch.isEmpty());
			xml.load_string("<form><edit/></form>");
			expectError(LIBMC_ERROR_FORMENTITYNAMEMISSING, parse);
		}

	public:
		std::string getTestGroupName() override { return "ComponentBoundaries"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("FormEventSnapshot", "Parsed form events produce a minimal frontend patch", mandatory, [this]() { formSnapshot(); });
			registerTest("FileUpload", "A missing checksum leaves the file pending until a valid finish", mandatory, [this]() {
				CConfiguredAPI f;
				Bytes data{1, 2, 3};
				auto stream = f.upload(data, "file");
				auto bad = f.request(Request::rtPost, "api/upload/finish", R"({"context":"file","streamuuid":")" + stream + R"("})", 400);
				assertTrue(numberField(bad, "errorcode") == LIBMC_ERROR_INVALIDSHA256SUM);
				assertFalse(f.storage->StreamIsReady(stream));
				auto file = f.finish(stream, data, "file");
				assertTrue(textField(file, "contextuuid") == stream);
				Bytes saved;
				f.storage->RetrieveStream(stream)->GetContent(saved);
				assertTrue(saved == data);
				assertTrue(field(f.request(Request::rtGet, "api/build"), "buildjobs", rapidjson::kArrayType).Empty());
			});
			registerTest("UnsupportedContext", "Reject unknown upload contexts without creating a job", mandatory, [this]() {
				CConfiguredAPI f;
				Bytes data{4, 5};
				auto stream = f.upload(data, "unknown");
				auto bad = f.finish(stream, data, "unknown", 400);
				assertTrue(numberField(bad, "errorcode") == LIBMC_ERROR_INVALIDUPLOADCONTEXT);
				// The API finalizes storage before dispatching the context.
				assertTrue(f.storage->StreamIsReady(stream));
				assertTrue(field(f.request(Request::rtGet, "api/build"), "buildjobs", rapidjson::kArrayType).Empty());
			});
			registerTest("BuildLifecycle", "Configure, upload, validate and retrieve a one-layer job", mandatory, [this]() {
				CConfiguredAPI f;
				auto data = f.toolpath();
				auto stream = f.upload(data, "build");
				auto finish = f.finish(stream, data, "build");
				auto id = textField(finish, "contextuuid");
				auto list = f.request(Request::rtGet, "api/build");
				auto& jobs = field(list, "buildjobs", rapidjson::kArrayType);
				assertTrue(jobs.Size() == 1 && textField(jobs[0], "uuid") == id);
				auto job = f.model->CreateBuildJobHandler()->RetrieveJob(id);
				auto uri = "api/build/" + id;
				auto details = f.request(Request::rtGet, uri);
				assertTrue(textField(details, "uuid") == job->GetUUID());
				assertTrue(textField(details, "storagestream") == stream && job->GetStorageStreamUUID() == stream);
				assertTrue(numberField(details, "layercount") == 1 && job->GetLayerCount() == 1);
				assertTrue(textField(details, "status") == job->GetStatusString());
				assertTrue(textField(details, "name") == job->GetName() && job->GetName() == "test.3mf");
				auto response = f.request(Request::rtGet, "api/build/listbuilddata/" + id);
				auto& items = field(response, "builddata", rapidjson::kArrayType);
				auto stored = job->ListJobData();
				assertTrue(items.Size() == 1 && stored->MoveNext());
				auto item = stored->GetCurrentJobData();
				assertTrue(textField(items[0], "uuid") == item->GetDataUUID());
				assertTrue(textField(items[0], "sha256") == Utils::calculateSHA256FromData(data.data(), data.size()));
				assertTrue(item->GetStorageStream()->GetUUID() == stream);
				auto denied = f.request(Request::rtPost, uri, R"({"name":"denied"})", 403, false);
				assertTrue(numberField(denied, "errorcode") == LIBMC_ERROR_SESSIONNOTAUTHORIZED);
				assertTrue(f.model->CreateBuildJobHandler()->RetrieveJob(id)->GetName() == "test.3mf");
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerBoundaryTests()
{
	registerTestGroup(std::make_shared<CBoundaryTests>());
}
