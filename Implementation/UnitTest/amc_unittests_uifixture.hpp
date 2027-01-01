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

		struct CUIContext {
			explicit CUIContext(AMC::CUIHandler* handler) : ui(handler) {}

			AMC::CUIHandler* ui;
			AMC::PResourcePackage resources = std::make_shared<AMC::CResourcePackage>("test");
			AMC::PAPIAuth auth;

			void load(const std::string& config)
			{
				pugi::xml_document xml;
				if (!xml.load_string(config.c_str()))
					throw std::runtime_error("Invalid UI test XML");
				auto root = xml.document_element();
				ui->setCoreResourcePackage(resources);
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
				auto counter = ui->getFrontendDefinition()->getFrontendChangeCounter();
				ui->frontendWriteStatusToJSON(writer, auth.get(), pages, dialogs, {counter->get(), 1});
				return parseJSON(writer.saveToString());
			}
		};

		struct CUIFixture : CSystemFixture, CUIContext {
			CUIFixture() : CUIContext(system->uiHandler()) {}
		};
	}
}
