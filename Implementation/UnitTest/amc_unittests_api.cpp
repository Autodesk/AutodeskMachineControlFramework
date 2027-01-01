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
#include "amc_accessrole.hpp"
#include "amc_api_sessionhandler.hpp"
#include "amc_jsoneventstreaminstance.hpp"
#include "amc_streamregistry.hpp"

#include "amc_assetdefinition.hpp"
#include "amc_parameterhandler.hpp"
#include "amc_parametergroup.hpp"
#include "amc_scalarfunction.hpp"
#include "amc_statemachinedata.hpp"

#include "amc_api_handler_setup.hpp"
#include "amc_api_handler_status.hpp"
#include "amc_statemachineinstance.hpp"
#include "amc_statemachinestate.hpp"

namespace AMCUnitTest {

	// Drive the same request and bearer-session path used by the server.
	struct CAPIClient : CConfiguredAPI {
		std::string authorization;
		std::string session;

		CAPIClient()
		{
			auto access = system()->accessControl();
			AMC::CLanguageString label("", "Test");
			auto manage = access->addPermission("manage", label, label);
			access->addRole("operator", label, label)->addPermission(manage);
			auto policy = access->getUserManagementPolicy();
			for (auto capability : AMC::CUserManagementPolicy::getAllCapabilities())
				policy->setCapability(capability, true, "manage");
			policy->setCapability(AMC::eUserManagementCapability::EditOwnProfile, true, "");
		}

		using Parameters = std::map<std::string, std::string>;
		using Handler = std::unique_ptr<LibMC::Impl::IAPIRequestHandler>;

		Handler open(const std::string& path, const std::string& method)
		{
			return Handler(context.CreateAPIRequestHandler("/api/" + path, method, authorization));
		}

		rapidjson::Document send(const std::string& path, const std::string& body = "",
			uint32_t expected = 200, const Parameters& parameters = {})
		{
			auto handler = open(path, body.empty() ? "GET" : "POST");
			for (auto& pair : parameters)
				handler->SetRequestParameter(pair.first, pair.second);
			std::string type;
			uint32_t code = 0;
			handler->Handle(body.size(), reinterpret_cast<const uint8_t*>(body.data()), type, code);
			uint64_t size = 0;
			handler->GetResultData(0, &size, nullptr);
			Bytes bytes(size);
			handler->GetResultData(size, nullptr, bytes.data());
			rapidjson::Document doc;
			if (size)
				doc.Parse(reinterpret_cast<const char*>(bytes.data()), bytes.size());
			if (code != expected || !doc.IsObject())
				throw std::runtime_error(path + " returned " + std::to_string(code) + " " + std::string(bytes.begin(), bytes.end()));
			return doc;
		}

		void login(const std::string& name = "tester")
		{
			authorization.clear();
			auto challenge = send("auth", R"({"username":")" + name + R"("})");
			session = textField(challenge, "sessionuuid");
			const std::string clientKey(64, 'c');
			auto hash = Utils::calculateSHA256FromString(clientKey + std::string(64, 'b'));
			auto proof = Utils::calculateSHA256FromString(textField(challenge, "sessionkey") + hash);
			auto token = send("auth/" + session, R"({"password":")" + proof + R"(","clientkey":")" + clientKey + R"("})");
			if (textField(token, "userlogin") != name)
				throw std::runtime_error("Login returned the wrong user");
			authorization = "Bearer " + textField(token, "token");
		}

		std::string createAccount()
		{
			std::string body = R"({"login":"worker","role":"default","description":"Worker","salt":")" +
				std::string(64, 'a') + R"(","passwordhash":")" + std::string(64, 'b') + R"("})";
			return textField(send("users", body), "uuid");
		}

		std::string createBuild()
		{
			auto data = toolpath();
			return textField(finish(upload(data, "build"), data, "build"), "contextuuid");
		}
	};

	class CAPITests : public CBehaviorTests {
		void error(const rapidjson::Value& reply, uint32_t expected)
		{
			auto code = numberField(reply, "errorcode");
			assertTrue(code == expected, "Expected API error " + std::to_string(expected) + ", got " + std::to_string(code));
		}

		void sessionLifecycle()
		{
			CAPIClient f;
			expectError(LIBMC_ERROR_INVALIDAUTHORIZATION, [&]() { f.open("users/me", "GET"); });
			f.login();
			auto me = f.send("users/me");
			auto& account = field(me, "user", rapidjson::kObjectType);
			assertTrue(textField(account, "uuid") == f.user->getUUID());
			assertTrue(textField(account, "role") == "operator");
			assertTrue(numberField(account, "sessioncount") == 1);
			error(f.send("auth/" + Utils::createUUID() + "/logout", "{}", 400), LIBMC_ERROR_SESSIONNOTAUTHORIZED);
			assertTrue(f.system()->getSessionHandler()->sessionIsAuthenticated(f.session));
			field(f.send("auth/" + f.session + "/logout", "{}"), "success", rapidjson::kTrueType);
			error(f.send("users/me", "", 403), LIBMC_ERROR_INVALIDAUTHORIZATION);
		}

		void userLifecycle()
		{
			CAPIClient f;
			f.login();
			auto meta = f.send("users/meta");
			assertTrue(field(meta, "roles", rapidjson::kArrayType).Size() == 2);
			assertTrue(field(meta, "permissions", rapidjson::kArrayType).Size() == 1);
			auto id = f.createAccount();
			auto path = "users/" + id;
			auto login = f.model->CreateLoginHandler();
			assertTrue(login->UserExists("worker"));
			assertTrue(field(f.send("users"), "users", rapidjson::kArrayType).Size() == 2);
			error(f.send(path, R"({"description":"partial","language":"!!!"})", 400), LIBMC_ERROR_INVALIDLANGUAGEIDENTIFIER);
			auto readName = [&]() { return textField(field(f.send(path), "user", rapidjson::kObjectType), "description"); };
			assertTrue(readName() == "Worker");
			field(f.send(path, R"({"description":"Revised"})"), "success", rapidjson::kTrueType);
			assertTrue(readName() == "Revised");
			field(f.send(path + "/delete", "{}"), "success", rapidjson::kTrueType);
			assertFalse(login->UserExists("worker"));
			assertTrue(field(f.send("users"), "users", rapidjson::kArrayType).Size() == 1);
		}

		void permissionBoundary()
		{
			CAPIClient f;
			f.login();
			auto worker = f.createAccount();
			f.login("worker");
			error(f.send("users", "", 403), LIBMC_ERROR_USERMANAGEMENTNOTPERMITTED);
			auto manager = "users/" + f.user->getUUID();
			error(f.send(manager + "/delete", "{}", 403), LIBMC_ERROR_USERMANAGEMENTNOTPERMITTED);
			assertTrue(f.model->CreateLoginHandler()->UserExists("tester"));
			field(f.send("users/me", R"({"description":"My profile"})"), "success", rapidjson::kTrueType);
			auto me = f.send("users/me");
			auto& account = field(me, "user", rapidjson::kObjectType);
			assertTrue(textField(account, "uuid") == worker && textField(account, "description") == "My profile");
			assertTrue(textField(account, "role") == "default");
		}

		void revoke()
		{
			CAPIClient f;
			f.login();
			auto manager = f.authorization;
			auto path = "users/" + f.createAccount() + "/sessions";
			f.login("worker");
			auto worker = f.authorization;
			f.authorization = manager;
			auto list = f.send(path);
			auto& sessions = field(list, "sessions", rapidjson::kArrayType);
			assertTrue(sessions.Size() == 1 && sessions[0].IsObject() && !sessions[0].HasMember("sessionuuid"));
			field(sessions[0], "isself", rapidjson::kFalseType);
			assertTrue(numberField(f.send(path + "/revoke", "{}"), "revoked") == 1);
			assertTrue(field(f.send(path), "sessions", rapidjson::kArrayType).Empty());
			f.authorization = worker;
			error(f.send("users/me", "", 403), LIBMC_ERROR_INVALIDAUTHORIZATION);
		}

		void preferences()
		{
			CAPIClient f;
			f.login();
			f.createAccount();
			auto manager = f.authorization;
			CAPIClient::Parameters keys{{"domain", "main"}, {"key", "theme"}};
			auto read = [&]() { return f.send("userpreferences", "", 200, keys); };
			field(read(), "exists", rapidjson::kFalseType);
			f.send("userpreferences", R"({"domain":"main","key":"theme","value":"dark"})");
			f.login("worker");
			field(read(), "exists", rapidjson::kFalseType);
			f.authorization = manager;
			assertTrue(textField(read(), "value") == "dark");
			field(f.send("userpreferences/delete", R"({"domain":"main","key":"theme"})"), "exists", rapidjson::kTrueType);
			field(read(), "exists", rapidjson::kFalseType);
		}

		void configurationHistory()
		{
			CAPIClient f;
			f.login();
			const std::string schema = "com.autodesk.unittest.history";
			CAPIClient::Parameters parameters{{"schema", schema}};
			auto type = f.model->CreateConfigurationType(schema, "History");
			auto xsd = type->RegisterNewXSD(R"(<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:element name="count" type="xs:integer"/></xs:schema>)", 1);
			auto version = type->CreateDefaultConfiguration(xsd->GetUUID(), "<count>12</count>", "2025-01-15T12:00:00Z");
			type->SetActiveConfigurationVersion(version->GetVersionUUID());
			auto result = f.send("configurations/", "", 200, parameters);
			auto& entries = field(result, "configurations", rapidjson::kArrayType);
			assertTrue(entries.Size() == 1 && textField(entries[0], "configurationuuid") == version->GetVersionUUID());
			assertTrue(numberField(entries[0], "schemaversion") == 1 && textField(entries[0], "username") == "system");
			field(entries[0], "configurationactive", rapidjson::kTrueType);
			field(entries[0], "configurationapplied", rapidjson::kFalseType);
			assertTrue(field(f.send("configurations"), "configurations", rapidjson::kArrayType).Empty());
			parameters["asset"] = "invalid";
			error(f.send("configurations/assetdownload", "", 400, parameters), LIBMC_ERROR_INVALIDPARAM);
			assertTrue(type->GetActiveConfigurationVersion()->GetVersionUUID() == version->GetVersionUUID());
		}

		void rejectedBuildUpdate()
		{
			CAPIClient f;
			f.login();
			auto id = f.createBuild();
			auto jobs = f.model->CreateBuildJobHandler();
			auto name = jobs->RetrieveJob(id)->GetName();
			error(f.send("build/" + id, R"({"name":"partial","status":"unknown"})", 400), LIBMC_ERROR_INVALIDNEWBUILDSTATUS);
			assertTrue(jobs->RetrieveJob(id)->GetName() == name, "A rejected status must not persist a rename");
		}

		void buildArchive()
		{
			CAPIClient f;
			f.login();
			auto id = f.createBuild();
			auto path = "build/" + id;
			auto jobs = f.model->CreateBuildJobHandler();
			auto original = f.send("build");
			auto head = numberField(original, "buildlistheadid");
			auto updated = f.send(path, R"({"name":"Part 42","status":"archived"})");
			assertTrue(textField(updated, "status") == "archived" && jobs->RetrieveJob(id)->GetName() == "Part 42");
			auto changes = f.send("build", "", 200, {{"since", std::to_string(head)}});
			assertTrue(numberField(changes, "buildlistheadid") > head);
			field(changes, "delta", rapidjson::kTrueType);
			assertTrue(textField(f.send(path, R"({"status":"validated"})"), "status") == "validated");
			assertTrue(jobs->RetrieveJob(id)->GetStatusString() == "validated");
		}

		void layerGeometry()
		{
			CAPIClient f;
			f.login();
			auto id = f.createBuild();
			auto prefix = R"({"builduuid":")" + id + R"(","layerindex":)";
			auto result = f.send("build/toolpath", prefix + "0}");
			assertTrue(field(result, "segments", rapidjson::kArrayType).Size() == 1);
			assertTrue(field(result, "parts", rapidjson::kArrayType).Size() == 1);
			error(f.send("build/toolpath", prefix + "2}", 400), LIBMC_ERROR_INVALIDLAYERINDEX);
		}

		void frontendUpdates()
		{
			CAPIClient f;
			f.login();
			auto initial = f.send("frontend");
			auto revision = numberField(initial, "revision");
			assertTrue(revision > 0);
			auto next = f.send("frontend", "", 200, {{"since", std::to_string(revision)}});
			assertTrue(numberField(next, "base") == revision);
			assertTrue(field(next, "changed", rapidjson::kObjectType).ObjectEmpty());
			auto full = f.send("frontend", "", 200, {{"since", "invalid"}});
			assertFalse(full.HasMember("base"));
			error(f.send("event", R"({"eventname":"clicked","formvalues":1})", 400), LIBMC_ERROR_INVALIDFORMVALUES);
			error(f.send("event", "invalid", 400), LIBMC_ERROR_COULDNOTPARSEJSONREQUEST);
		}

		void streamTickets()
		{
			CAPIClient f;
			f.login();
			auto client = Utils::createUUID();
			auto body = R"({"client":")" + client + R"(","pages":"build,build,home","dialogs":"settings"})";
			auto response = f.send("frontend/streamticket", body);
			assertTrue(numberField(response, "lifetime") > 0);
			auto ticket = textField(response, "ticket");
			f.send("frontend/streamscope", body);
			error(f.send("frontend/streamscope", "{}", 400), LIBMC_ERROR_INVALIDPARAM);
			auto system = f.system();
			auto streams = system->getStreamRegistryInstance();
			auto now = system->globalChrono()->getUTCTimeStampInMicrosecondsSince1970();
			std::string redeemed;
			auto stream = streams->redeemStreamTicket(ticket, now, redeemed);
			assertTrue(stream && redeemed == client);
			AMC::sJSONEventStreamCursor cursor;
			cursor.m_sClientID = redeemed;
			assertFalse(bool(streams->redeemStreamTicket(ticket, now, redeemed)));
			auto events = std::dynamic_pointer_cast<AMC::CJSONEventStreamInstance>(stream);
			assertTrue(events != nullptr);
			auto first = events->waitForNextEvent(cursor);
			auto revision = cursor.m_nLastEventID;
			assertTrue(revision != 0 && first.find("event: snapshot\nid: " + std::to_string(revision) + "\n") == 0);
			events->notifyChange();
			assertTrue(events->waitForNextEvent(cursor).empty(), "An unchanged snapshot must not be sent twice");
			f.send("frontend/streamscope", R"({"client":")" + client + R"(","pages":"settings"})");
			events->notifyChange();
			auto changed = events->waitForNextEvent(cursor);
			assertTrue(changed.find("event: snapshot\n") == 0 && cursor.m_nLastEventID != revision);
			events->endStream();
			assertFalse(events->isActive());
		}

		void frontendMetrics()
		{
			CAPIClient f;
			f.login();
			error(f.send("frontend/metrics", "{}", 400), LIBMC_ERROR_INVALIDPARAM);
			auto response = f.send("frontend/metrics", R"({"label":"poll","intervalstart":100,"intervalend":200,
				"requestcount":2,"sumduration":5.0,"minduration":2.0,"maxduration":3.0,"sumsqduration":13.0,
				"payloadsum":400,"payloadmax":250,"serverbuildsum":1.0})");
			field(response, "recorded", rapidjson::kTrueType);
		}

		void changePassword()
		{
			CAPIClient f;
			f.login();
			auto oldSession = f.authorization;
			f.login();
			auto challenge = f.send("users/me/passwordchallenge", "{}");
			auto proof = Utils::calculateSHA256FromString(textField(challenge, "nonce") + std::string(64, 'b'));
			auto body = R"({"challengeuuid":")" + textField(challenge, "challengeuuid") + R"(","proof":")" + proof +
				R"(","salt":")" + std::string(64, 'd') + R"(","passwordhash":")" + std::string(64, 'e') + R"("})";
			field(f.send("users/me/password", body), "success", rapidjson::kTrueType);
			error(f.send("users/me/password", body, 400), LIBMC_ERROR_PASSWORDCHALLENGENOTFOUND);
			std::string salt, hash;
			f.model->CreateLoginHandler()->GetUserDetails("tester", salt, hash);
			assertTrue(salt == std::string(64, 'd') && hash == std::string(64, 'e'));
			assertTrue(numberField(field(f.send("users/me"), "user", rapidjson::kObjectType), "sessioncount") == 1);
			f.authorization = oldSession;
			error(f.send("users/me", "", 403), LIBMC_ERROR_INVALIDAUTHORIZATION);
		}

		void publicSetup()
		{
			CAPIClient f;
			auto info = f.send("firstrun");
			field(info, "firstrun", rapidjson::kFalseType);
			assertFalse(info.HasMember("adminrole"));
			error(f.send("firstrun/admin", "{}", 400), LIBMC_ERROR_FIRSTRUNALREADYCOMPLETED);
			f.login();
			field(f.send("config"), "firstrun", rapidjson::kFalseType);
			assertTrue(textField(f.send("setup"), "protocol") == "com.autodesk.machinecontrol.setup");
			assertTrue(field(f.send("statemachines"), "instances", rapidjson::kArrayType).Empty());
			assertTrue(field(f.send("alerts"), "alerts", rapidjson::kArrayType).Empty());
			error(f.send("statemachines/bad name", "", 400), LIBMC_ERROR_INVALIDSTATEMACHINENAME);
			error(f.send("validate", "{}", 400), LIBMC_ERROR_EVENTNAMENOTFOUND);
		}

		void journal()
		{
			CAPIClient f;
			f.login();
			auto current = f.send("journal/current");
			assertFalse(textField(current, "starttime").empty());
			field(current, "currenttime", rapidjson::kNumberType);
			field(f.send("journal/variables"), "variables", rapidjson::kArrayType);
			auto result = f.send("journal/envelope", "", 200, {{"starttimestamp", "20"}, {"endtimestamp", "10"},
				{"variables", "missing, absent"}, {"count", "bad"}});
			assertTrue(numberField(result, "starttimestamp") == 20 && numberField(result, "endtimestamp") == 21);
			auto& series = field(result, "series", rapidjson::kArrayType);
			assertTrue(series.Size() == 2 && textField(series[1], "name") == "absent");
			for (const auto& entry : series.GetArray()) {
				field(entry, "available", rapidjson::kFalseType);
				assertTrue(field(entry, "buckets", rapidjson::kArrayType).Empty());
			}
			error(f.send("journal/unknown", "", 404), LIBMC_ERROR_URLNOTFOUND);
		}

		void executionHistory()
		{
			CAPIClient f;
			f.login();
			auto initial = f.send("executions");
			assertTrue(field(initial, "executions", rapidjson::kArrayType).Empty());
			auto job = f.model->CreateBuildJobHandler()->RetrieveJob(f.createBuild());
			auto now = f.system()->globalChrono()->getUTCTimeStampInMicrosecondsSince1970();
			auto execution = job->CreateBuildJobExecution("Test", f.user->getUUID(), now);
			execution->StoreMetaDataString("configurationsnapshot", "snapshot1", now);
			auto delta = f.send("executions", "", 200, {{"since", std::to_string(numberField(initial, "executionlistheadid"))}});
			field(delta, "delta", rapidjson::kTrueType);
			assertTrue(field(delta, "executions", rapidjson::kArrayType).Size() == 1);
			assertTrue(field(delta, "removed", rapidjson::kArrayType).Empty());
			auto id = execution->GetExecutionUUID();
			auto snapshot = f.send("executions/configurationsnapshot", "", 200, {{"execution", id}});
			assertTrue(textField(snapshot, "executionuuid") == id && textField(snapshot, "snapshot") == "snapshot1");
			assertTrue(textField(snapshot, "overrides").empty());
		}

		void buildDownload()
		{
			CAPIClient f;
			f.login();
			auto data = f.toolpath();
			auto job = textField(f.finish(f.upload(data, "build"), data, "build"), "contextuuid");
			auto items = f.model->CreateBuildJobHandler()->RetrieveJob(job)->ListJobData();
			assertTrue(items->MoveNext());
			auto handler = f.open("build/data/" + items->GetCurrentJobData()->GetDataUUID(), "GET");
			uint64_t size = 0;
			expectError(LIBMC_ERROR_APIREQUESTNOTHANDLED, [&]() { handler->GetResultData(0, &size, nullptr); });
			std::string type;
			uint32_t code = 0;
			handler->Handle(0, nullptr, type, code);
			assertTrue(code == 200 && !handler->HasStreamResult());
			handler->GetResultData(0, &size, nullptr);
			assertTrue(size == data.size());
			Bytes copy(size);
			expectError(LIBMC_ERROR_BUFFERTOOSMALL, [&]() { handler->GetResultData(size - 1, nullptr, copy.data()); });
			handler->GetResultData(size, nullptr, copy.data());
			assertTrue(copy == data);
			expectError(LIBMC_ERROR_APIREQUESTALREADYHANDLED, [&]() { handler->Handle(0, nullptr, type, code); });
		}

		void downloadTickets()
		{
			CAPIClient f;
			f.login();
			Bytes data{1, 2, 0, 4};
			auto id = f.upload(data, "file");
			f.finish(id, data, "file");
			auto ticket = Utils::createUUID();
			f.storage->CreateDownloadTicket(ticket, id, "job.bin", f.session, f.user->getUUID(),
				f.system()->globalChrono()->getUTCTimeStampInMicrosecondsSince1970());
			for (const std::string method : {"HEAD", "GET"}) {
				auto handler = f.open("download/" + ticket, method);
				std::string type, tag, modified;
				uint32_t code = 0;
				handler->SetClientAddress("127.0.0.1");
				handler->Handle(0, nullptr, type, code);
				assertTrue(code == 200 && handler->HasStreamResult() && handler->GetContentDispositionName() == "job.bin");
				uint64_t size = 0, count = 0;
				handler->GetResultStreamInfo(size, tag, modified);
				assertTrue(size == data.size() && !tag.empty());
				auto query = [&]() { handler->ReadResultStreamChunk(1, 2, 0, &count, nullptr); };
				if (method == "HEAD") {
					expectError(LIBMC_ERROR_INVALIDSTREAMCHUNK, query);
				} else {
					query();
					assertTrue(count == 2);
					Bytes chunk(count);
					handler->ReadResultStreamChunk(1, 2, count, nullptr, chunk.data());
					assertTrue(chunk[0] == 2 && chunk[1] == 0);
					expectError(LIBMC_ERROR_INVALIDSTREAMCHUNK, [&]() { handler->ReadResultStreamChunk(size, 1, 0, &count, nullptr); });
				}
				handler->FinishStreamResult(true);
			}
			assertTrue(f.storage->RevokeDownloadTicketsOfStream(id) == 1);
			error(f.send("download/" + ticket, "", 410), LIBMC_ERROR_DOWNLOADTICKETEXPIRED);
		}

		void configurationAssets()
		{
			CAPIClient f;
			f.login();
			const std::string schema = "com.autodesk.unittest.calibration";
			auto model = f.system()->getStateMachineData();
			auto clock = f.system()->getGlobalChronoInstance();
			auto parameters = std::make_shared<AMC::CParameterHandler>("laser", clock, model->getFrontendChangeCounter());
			auto group = parameters->addGroup("calibration", "Calibration");
			group->setJournal(nullptr, "laser");
			group->addNewAssetParameter("file", "Correction", std::make_shared<AMC::CAssetDefinition>("correction", ".ct5", 4, ""));
			group->setParameterConfigurationMapping("file", schema, "Laser/File");
			model->registerParameterHandler("laser", parameters, clock);
			auto kind = f.model->CreateConfigurationType(schema, "Calibration");

			const Bytes bytes{0, 1, 2, 3};
			auto info = R"("context":"machineconfigurationasset","schema":")" + schema + R"(","path":"Laser/File")";
			auto start = [&](const std::string& name, uint32_t size, uint32_t code) {
				return f.send("upload", "{" + info + R"(,"name":")" + name + R"(","mimetype":"application/octet-stream","size":)" +
					std::to_string(size) + "}", code);
			};
			error(start("table.xml", 4, 400), LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD);
			error(start("table.ct5", 5, 400), LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD);
			auto checksum = Utils::calculateSHA256FromData(bytes.data(), bytes.size());
			auto upload = [&]() {
				auto stream = textField(start("table.ct5", 4, 200), "streamuuid");
				auto handler = f.open("upload/" + stream, "PUT");
				uint32_t count = 0, code = 0;
				assertTrue(handler->ExpectsFormData(count) && count == 3);
				handler->SetFormStringField("size", "4");
				handler->SetFormDataField("data", bytes.size(), bytes.data());
				std::string type;
				handler->Handle(0, nullptr, type, code);
				assertTrue(code == 200);
				return f.send("upload/finish", "{" + info + R"(,"streamuuid":")" + stream + R"(","sha256":")" + checksum + R"("})");
			};
			auto initial = upload();
			auto id = textField(initial, "assetuuid");
			field(initial, "deduplicated", rapidjson::kFalseType);
			auto again = upload();
			field(again, "deduplicated", rapidjson::kTrueType);
			assertTrue(textField(again, "assetuuid") == id);
			auto stored = kind->FindAssetBySHA256(checksum);
			assertTrue(stored && stored->GetUUID() == id);
			auto result = f.send("configurations/assets", "", 200, {{"schema", schema}, {"path", "Laser/File"}});
			auto& assets = field(result, "assets", rapidjson::kArrayType);
			assertTrue(assets.Size() == 1 && textField(assets[0], "uuid") == id);
			auto link = f.send("configurations/assetdownload", "", 200, {{"schema", schema}, {"asset", id}});
			assertTrue(textField(link, "filename") == "table.ct5" && Utils::stringIsUUIDString(textField(link, "downloadticket")));
		}

		void scalarHistory()
		{
			CAPIClient f;
			f.login();
			const std::string schema = "com.autodesk.unittest.power";
			auto model = f.system()->getStateMachineData();
			auto clock = f.system()->getGlobalChronoInstance();
			auto parameters = std::make_shared<AMC::CParameterHandler>("laser", clock, model->getFrontendChangeCounter());
			auto group = parameters->addGroup("calibration", "Calibration");
			group->setJournal(nullptr, "laser");
			auto definition = std::make_shared<AMC::CScalarFunctionDefinition>();
			definition->setDefaultPoints({{0, 0}, {100, 25}});
			group->addNewScalarFunctionParameter("power", "Power", definition);
			group->setParameterConfigurationMapping("power", schema, "Laser/Power");
			model->registerParameterHandler("laser", parameters, clock);
			auto kind = f.model->CreateConfigurationType(schema, "Power");
			auto xsd = kind->RegisterNewXSD(R"(<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:element name="Configuration"/></xs:schema>)", 1);
			auto version = kind->CreateDefaultConfiguration(xsd->GetUUID(),
				R"(<Configuration xmlns="com.autodesk.unittest.power"><Laser><Power><Point x="0" y="0"/><Point x="100" y="45"/></Power></Laser></Configuration>)", "2025-01-15T12:00:00Z");
			kind->SetActiveConfigurationVersion(version->GetVersionUUID());
			auto result = f.send("configurations/scalarfunction", "", 200, {{"schema", schema}, {"path", "Laser/Power"}});
			auto& versions = field(result, "versions", rapidjson::kArrayType);
			assertTrue(versions.Size() == 1 && textField(versions[0], "uuid") == version->GetVersionUUID(), "Expected the active scalar function version");
			auto& points = field(versions[0], "points", rapidjson::kArrayType);
			assertTrue(points.Size() == 2 && points[1].IsArray() && points[1].Size() == 2 && points[1][1].IsNumber());
			assertTrue(points[1][1].GetDouble() == 45);
			error(f.send("configurations/scalarfunction", "", 400, {{"schema", schema}, {"path", "Missing"}}),
				LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION);
		}

		void machineStatus()
		{
			CSystemFixture f;
			auto machine = std::make_shared<AMC::CStateMachineInstance>("controller", "Controller", f.environment, f.system, f.journal);
			auto idle = machine->addState("idle", 1);
			auto run = machine->addState("run", 1);
			idle->addOutState(run);
			machine->setInitState("idle");
			auto group = machine->getParameterHandler()->addGroup("job", "Job");
			group->setJournal(nullptr, "controller");
			group->addNewIntParameter("count", "Count", 3);
			std::vector<AMC::PStateMachineInstance> instances{machine};
			AMC::CAPI api(f.clock, f.model);
			api.registerHandler(std::make_shared<AMC::CAPIHandler_Setup>(instances, "test"));
			api.registerHandler(std::make_shared<AMC::CAPIHandler_Status>(instances, f.system->getStateMachineData(), "test"));
			auto user = std::make_shared<AMC::CUserInformation>(Utils::createUUID(), "test", "Test", "default", "");
			auto auth = std::make_shared<AMC::CAPIAuth>(Utils::createUUID(), std::string(64, 'a'), user, true, nullptr);
			auto get = [&](const std::string& path) {
				AMC::CAPIFormFields fields;
				auto response = api.handleRequest(path, Request::rtGet, nullptr, 0, fields, auth, nullptr);
				assertTrue(response->getHTTPCode() == 200, path);
				rapidjson::Document json;
				json.Parse(reinterpret_cast<const char*>(response->getStreamData()), response->getStreamSize());
				return json;
			};
			auto setup = get("api/setup");
			auto& definitions = field(setup, "instances", rapidjson::kArrayType);
			assertTrue(definitions.Size() == 1 && textField(definitions[0], "name") == "controller");
			auto& states = field(definitions[0], "states", rapidjson::kArrayType);
			assertTrue(states.Size() == 2 && textField(states[0], "name") == "idle");
			auto& out = field(states[0], "outstates", rapidjson::kArrayType);
			assertTrue(out.Size() == 1 && out[0].IsString() && std::string(out[0].GetString()) == "run");
			auto summary = get("api/statemachines");
			auto& machines = field(summary, "instances", rapidjson::kArrayType);
			assertTrue(machines.Size() == 1 && textField(machines[0], "state") == "idle");
			group->setIntParameterValueByName("count", 7);
			auto detail = get("api/statemachines/controller/");
			auto& groups = field(field(detail, "instance", rapidjson::kObjectType), "parametergroups", rapidjson::kArrayType);
			assertTrue(groups.Size() == 1 && textField(groups[0], "name") == "job");
			auto& values = field(groups[0], "parameters", rapidjson::kArrayType);
			assertTrue(values.Size() == 1 && textField(values[0], "name") == "count" && textField(values[0], "value") == "7");
		}

	public:
		std::string getTestGroupName() override { return "APIContracts"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("SessionLifecycle", "Bearer login, session ownership and logout", mandatory, [this]() { sessionLifecycle(); });
			registerTest("UserLifecycle", "Create, validate, edit and deactivate an account", mandatory, [this]() { userLifecycle(); });
			registerTest("PermissionBoundary", "An ordinary user may only edit their own profile", mandatory, [this]() { permissionBoundary(); });
			registerTest("RevokeSessions", "Revoke another account without exposing session IDs", mandatory, [this]() { revoke(); });
			registerTest("Preferences", "Preferences are isolated by user and can be removed", mandatory, [this]() { preferences(); });
			registerTest("ConfigurationHistory", "Distinguish active and applied configuration versions", mandatory, [this]() { configurationHistory(); });
			registerTest("RejectedBuildUpdate", "Invalid status leaves the original job name intact", mandatory, [this]() { rejectedBuildUpdate(); });
			registerTest("BuildArchive", "Rename, archive and restore a job with list deltas", mandatory, [this]() { buildArchive(); });
			registerTest("LayerGeometry", "Retrieve 3MF layer geometry and reject out of range requests", mandatory, [this]() { layerGeometry(); });
			registerTest("FrontendUpdates", "Snapshot revisions, empty patches and invalid events", mandatory, [this]() { frontendUpdates(); });
			registerTest("StreamTickets", "Scoped frontend tickets are single use", mandatory, [this]() { streamTickets(); });
			registerTest("FrontendMetrics", "Validate polling metrics before recording them", mandatory, [this]() { frontendMetrics(); });
			registerTest("ChangePassword", "A single-use password challenge revokes other sessions", mandatory, [this]() { changePassword(); });
			registerTest("PublicSetup", "A configured machine does not expose first-run setup", mandatory, [this]() { publicSetup(); });
			registerTest("Journal", "Journal queries preserve unavailable series and normalize time windows", mandatory, [this]() { journal(); });
			registerTest("ExecutionHistory", "Execution deltas resolve the stored configuration snapshot", mandatory, [this]() { executionHistory(); });
			registerTest("BuildDownload", "Fixed responses preserve uploaded build bytes and enforce buffer sizes", mandatory, [this]() { buildDownload(); });
			registerTest("DownloadTickets", "HEAD, ranged reads and ticket revocation", mandatory, [this]() { downloadTickets(); });
			registerTest("ConfigurationAssets", "Check mapped file limits, deduplication and download tickets", mandatory, [this]() { configurationAssets(); });
			registerTest("ScalarHistory", "Read active calibration points from persisted version XML", mandatory, [this]() { scalarHistory(); });
			registerTest("MachineStatus", "Setup declares transitions and status reports current parameter values", mandatory, [this]() { machineStatus(); });
		}
	};
}

void AMCUnitTest::CUnitTests::registerAPITests()
{
	registerTestGroup(std::make_shared<CAPITests>());
}
