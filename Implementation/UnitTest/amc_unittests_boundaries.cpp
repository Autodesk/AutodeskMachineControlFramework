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
#include "amc_unittests_toolpathfixture.hpp"
#include "libmc_mccontext.hpp"
#include "amc_api.hpp"
#include "amc_api_auth.hpp"
#include "amc_api_response.hpp"
#include "amc_userinformation.hpp"
#include "amc_toolpathhandler.hpp"
#include "amc_ui_frontendsnapshot.hpp"
#include "amc_jsonwriter.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_parameterhandler.hpp"
#ifndef __AMCIMPL_UI_MODULE
#define __AMCIMPL_UI_MODULE
#endif
#include "amc_ui_module_contentitem_form.hpp"
#include "RapidJSON/document.h"

#define AMC_STRINGIFY_IMPL(x) #x
#define AMC_STRINGIFY(x) AMC_STRINGIFY_IMPL(x)

namespace AMCUnitTest {

	using Request = AMC::eAPIRequestType;
	using Utils = AMCCommon::CUtils;
	using Bytes = std::vector<uint8_t>;

	// Report a contract change as a failed case instead of hitting a RapidJSON assertion.
	static const rapidjson::Value& field(const rapidjson::Value& object, const char* name, rapidjson::Type type)
	{
		if (!object.IsObject() || !object.HasMember(name) || object[name].GetType() != type)
			throw std::runtime_error(std::string("Missing or mistyped API field ") + name);
		return object[name];
	}

	static std::string textField(const rapidjson::Value& object, const char* name)
	{
		return field(object, name, rapidjson::kStringType).GetString();
	}

	static uint32_t numberField(const rapidjson::Value& object, const char* name)
	{
		auto& value = field(object, name, rapidjson::kNumberType);
		if (!value.IsUint())
			throw std::runtime_error(std::string("Expected unsigned API field ") + name);
		return value.GetUint();
	}

	struct CConfiguredAPI {
		CTemporaryDatabase database;
		LibMCData::PDataModel model = database.open();
		LibMC::Impl::CMCContext context{model};
		AMC::PUserInformation user;
		LibMCData::PStorage storage = model->CreateStorage();

		CConfiguredAPI()
		{
			const auto id = model->CreateLoginHandler()->CreateUser("tester", "operator", std::string(64, 'a'), std::string(64, 'b'), "Test User");
			user = std::make_shared<AMC::CUserInformation>(id, "tester", "Test User", "operator", "");
			std::string prefix = AMC_STRINGIFY(__GITHASH) "_core";
			prefix = (Utils::fileOrPathExistsOnDisk("Output/" + prefix + ".data") ? "Output/" : "./") + prefix;
#ifdef _WIN32
			const std::string extension = ".dll";
#else
			const std::string extension = ".so";
#endif
			context.RegisterLibraryPath("core", prefix + "_libmc" + extension, prefix + ".data");
			context.RegisterLibraryPath("lib3mf", prefix + "_lib3mf" + extension, "");
			context.ParseConfiguration(R"(<testdefinition xmlns="http://schemas.autodesk.com/amc/testdefinitions/2020/02"/>)");
		}

		Bytes toolpath()
		{
			return writeTestToolpath(context.m_pSystemState->toolpathHandler()->getLib3MFWrapper(),
				[](auto) {}, [](auto layer, uint32_t profile, uint32_t part) {
					layer->WritePolylineInModelUnits(profile, part, toolpathPoints());
				});
		}

		rapidjson::Document request(Request method, const std::string& path, const std::string& body = "",
			uint32_t expected = 200, bool authorized = true, AMC::CAPIFormFields fields = {})
		{
			auto auth = std::make_shared<AMC::CAPIAuth>(Utils::createUUID(), std::string(64, 'a'), user, authorized, nullptr);
			auto result = context.m_pAPI->handleRequest(path, method, reinterpret_cast<const uint8_t*>(body.data()),
				body.size(), fields, auth, nullptr);
			std::string json(reinterpret_cast<const char*>(result->getStreamData()), result->getStreamSize());
			rapidjson::Document doc;
			doc.Parse(json.c_str());
			if (result->getHTTPCode() != expected || doc.HasParseError() || !doc.IsObject())
				throw std::runtime_error(path + " returned " + std::to_string(result->getHTTPCode()) + " " + json);
			return doc;
		}

		std::string upload(const Bytes& data, const std::string& kind)
		{
			auto init = request(Request::rtPost, "api/upload",
				R"({"name":"test.3mf","mimetype":"application/3mf","context":")" + kind + R"(","size":)" + std::to_string(data.size()) + "}");
			auto stream = textField(init, "streamuuid");
			AMC::CAPIFormFields fields;
			fields.addDataField("data", std::make_shared<Bytes>(data));
			fields.addStringField("size", std::to_string(data.size()));
			request(Request::rtPut, "api/upload/" + stream, "", 200, true, fields);
			return stream;
		}

		rapidjson::Document finish(const std::string& stream, const Bytes& data, const std::string& kind, uint32_t status = 200)
		{
			auto checksum = Utils::calculateSHA256FromData(data.data(), data.size());
			return request(Request::rtPost, "api/upload/finish", R"({"streamuuid":")" + stream +
				R"(","context":")" + kind + R"(","sha256":")" + checksum + R"("})", status);
		}
	};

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
