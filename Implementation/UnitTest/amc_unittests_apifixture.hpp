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

#pragma once

#include "amc_unittests_systemfixture.hpp"
#include "amc_unittests_toolpathfixture.hpp"
#include "libmc_mccontext.hpp"
#include "amc_api.hpp"
#include "amc_api_auth.hpp"
#include "amc_api_response.hpp"
#include "amc_userinformation.hpp"
#include "amc_toolpathhandler.hpp"
#include "RapidJSON/document.h"

#define AMC_STRINGIFY_IMPL(x) #x
#define AMC_STRINGIFY(x) AMC_STRINGIFY_IMPL(x)

namespace AMCUnitTest {

	using Request = AMC::eAPIRequestType;
	using Utils = AMCCommon::CUtils;
	using Bytes = std::vector<uint8_t>;

	// Report a contract change as a failed case instead of hitting a RapidJSON assertion.
	inline const rapidjson::Value& field(const rapidjson::Value& object, const char* name, rapidjson::Type type)
	{
		if (!object.IsObject() || !object.HasMember(name) || object[name].GetType() != type)
			throw std::runtime_error(std::string("Missing or mistyped API field ") + name);
		return object[name];
	}

	inline std::string textField(const rapidjson::Value& object, const char* name)
	{
		return field(object, name, rapidjson::kStringType).GetString();
	}

	inline uint32_t numberField(const rapidjson::Value& object, const char* name)
	{
		auto& value = field(object, name, rapidjson::kNumberType);
		if (!value.IsUint())
			throw std::runtime_error(std::string("Expected unsigned API field ") + name);
		return value.GetUint();
	}

	struct CMachineContextFixture {
		CTemporaryDatabase database;
		LibMCData::PDataModel model = database.open();
		LibMC::Impl::CMCContext context{model};

		static void registerCoreLibraries(LibMC::Impl::CMCContext& context)
		{
			std::string prefix = AMC_STRINGIFY(__GITHASH) "_core";
			prefix = (Utils::fileOrPathExistsOnDisk("Output/" + prefix + ".data") ? "Output/" : "./") + prefix;
#ifdef _WIN32
			const std::string extension = ".dll";
#else
			const std::string extension = ".so";
#endif
			context.RegisterLibraryPath("core", prefix + "_libmc" + extension, prefix + ".data");
			context.RegisterLibraryPath("lib3mf", prefix + "_lib3mf" + extension, "");
		}

		CMachineContextFixture()
		{
			registerCoreLibraries(context);
		}

		explicit CMachineContextFixture(CTemporaryDatabase& backing) : model(backing.open())
		{
			registerCoreLibraries(context);
		}

		AMC::PSystemState system() const
		{
			return context.m_pSystemState;
		}

		AMC::PAPI api() const
		{
			return context.m_pAPI;
		}
	};

	struct CConfiguredAPI : CMachineContextFixture {
		AMC::PUserInformation user;
		LibMCData::PStorage storage = model->CreateStorage();

		CConfiguredAPI() { configureUser(); }
		explicit CConfiguredAPI(CTemporaryDatabase& backing) : CMachineContextFixture(backing) { configureUser(); }

		void configureUser()
		{
			auto login = model->CreateLoginHandler();
			auto id = login->UserExists("tester") ? login->GetUserUUID("tester") :
				login->CreateUser("tester", "operator", std::string(64, 'a'), std::string(64, 'b'), "Test User");
			user = std::make_shared<AMC::CUserInformation>(id, "tester", "Test User", "operator", "");
			context.ParseConfiguration(R"(<testdefinition xmlns="http://schemas.autodesk.com/amc/testdefinitions/2020/02"/>)");
		}

		Bytes toolpath(uint32_t layerCount = 1)
		{
			return writeTestToolpath(system()->toolpathHandler()->getLib3MFWrapper(),
				[](auto) {}, [](auto layer, uint32_t profile, uint32_t part) {
					layer->WritePolylineInModelUnits(profile, part, toolpathPoints());
				}, layerCount);
		}

		rapidjson::Document request(Request method, const std::string& path, const std::string& body = "",
			uint32_t expected = 200, bool authorized = true, AMC::CAPIFormFields fields = {})
		{
			auto auth = std::make_shared<AMC::CAPIAuth>(Utils::createUUID(), std::string(64, 'a'), user, authorized, nullptr);
			auto result = api()->handleRequest(path, method, reinterpret_cast<const uint8_t*>(body.data()),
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
}

#undef AMC_STRINGIFY
#undef AMC_STRINGIFY_IMPL
