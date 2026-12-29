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
#include "amc_parameterhandler.hpp"
#include "amc_parametergroup.hpp"
#include "amc_resourcepackage.hpp"
#include "amc_statemachinedata.hpp"
#include "libmcenv_driverenvironment.hpp"
#include "libmcenv_interfaceexception.hpp"
#include "libmcenv_stateenvironment.hpp"
#include "libmcenv_uienvironment.hpp"

#include <cmath>

namespace AMCUnitTest {

	// SDK factories return an owning interface pointer to the plugin.
	template<class T>
	static std::unique_ptr<T> own(T* instance)
	{
		if (!instance)
			throw std::runtime_error("SDK factory returned an empty handle");
		return std::unique_ptr<T>(instance);
	}

	struct CEnvironmentFixture : CConfiguredAPI {
		AMCCommon::PChrono clock = system()->getGlobalChronoInstance();
		AMC::PParameterHandler parameters = std::make_shared<AMC::CParameterHandler>("main", clock,
			system()->stateMachineData()->getFrontendChangeCounter());
		LibMCEnv::Impl::CStateEnvironment state{system(), parameters, "main", clock->getStartTimeStampInMicrosecondsSince1970(), "idle"};

		std::unique_ptr<LibMCEnv::Impl::IBuild> build()
		{
			auto data = toolpath();
			auto id = textField(finish(upload(data, "build"), data, "build"), "contextuuid");
			if (!state.HasBuildJob(id))
				throw std::runtime_error("Uploaded job missing from state environment");
			auto job = own(state.GetBuildJob(id));
			if (job->GetStorageSHA256() != Utils::calculateSHA256FromData(data.data(), data.size()))
				throw std::runtime_error("SDK checksum differs from uploaded 3MF");
			return job;
		}
	};

	class CEnvironmentTests : public CBehaviorTests {
		template<class F>
		void expectSDKError(LibMCEnvResult code, F action)
		{
			try {
				action();
			}
			catch (ELibMCEnvInterfaceException& error) {
				assertTrue(error.getErrorCode() == code, "Expected SDK error " + std::to_string(code) + ", got " + error.what());
				return;
			}
			assertTrue(false, "Expected SDK error " + std::to_string(code));
		}

		void parameters()
		{
			CEnvironmentFixture f;
			auto group = f.parameters->addGroup("job", "Job");
			group->setJournal(nullptr, "main");
			group->addNewStringParameter("name", "Name", "untitled");
			group->addNewIntParameter("layers", "Layers", 1);
			group->addNewDoubleParameter("speed", "Speed", 0.0, 0.001);
			group->addNewBoolParameter("ready", "Ready", false);
			group->addNewUUIDParameter("id", "ID", Utils::createEmptyUUID());
			auto& state = f.state;
			assertTrue(state.GetPreviousState() == "idle");
			state.SetNextState("build");
			assertTrue(state.getNextState() == "build");
			assertTrue(state.HasParameterGroup("job") && state.HasParameter("job", "name"));
			assertFalse(state.HasParameter("missing", "name"));
			assertTrue(state.GetParameterGroupParameterCount("job") == 5);
			assertTrue(state.GetParameterGroupParameterType("job", "layers") == LibMCEnv::eParameterDataType::Integer);
			auto id = Utils::createUUID();
			state.SetUUIDParameter("job", "id", id);
			state.SetStringParameter("job", "name", "Sample");
			state.SetIntegerParameter("job", "layers", 123);
			state.SetDoubleParameter("job", "speed", 12.5);
			state.SetBoolParameter("job", "ready", true);
			assertTrue(state.GetUUIDParameter("job", "id") == id && state.GetStringParameter("job", "name") == "Sample");
			assertTrue(state.GetIntegerParameter("job", "layers") == 123 && state.GetDoubleParameter("job", "speed") == 12.5);
			assertTrue(state.GetBoolParameter("job", "ready"));
			expectSDKError(LIBMCENV_ERROR_PARAMETERNOTFOUND, [&]() { state.SetIntegerParameter("job", "missing", 2); });
			expectSDKError(LIBMCENV_ERROR_PARAMETERGROUPNOTFOUND, [&]() { state.GetStringParameter("missing", "name"); });
			assertTrue(state.GetParameterGroupParameterCount("job") == 5);
		}

		void jsonValues()
		{
			CEnvironmentFixture f;
			auto object = own(f.state.CreateJSONObject());
			auto id = Utils::createUUID();
			object->AddValue("id", id);
			object->AddBoolValue("ready", true);
			object->AddIntegerValue("count", 5000000000LL);
			object->AddDoubleValue("speed", 1.25);
			own(object->AddObjectValue("job"))->AddValue("name", "Part");
			auto json = object->SerializeToString();
			auto copy = own(f.state.ParseJSONData(json.size(), reinterpret_cast<const uint8_t*>(json.data())));
			assertTrue(copy->GetMemberCount() == 5 && copy->GetUUIDValue("id") == id);
			assertTrue(copy->GetBoolValue("ready") && copy->GetIntegerValue("count") == 5000000000LL);
			assertTrue(copy->GetDoubleValue("speed") == 1.25);
			assertTrue(own(copy->GetObjectValue("job"))->GetValue("name") == "Part");
			copy->RemoveMember("job");
			assertFalse(copy->HasMember("job"));
			expectSDKError(LIBMCENV_ERROR_JSONMEMBERNOTFOUND, [&]() { copy->GetValue("job"); });
			expectSDKError(LIBMCENV_ERROR_JSONMEMBERHASINVALIDTYPE, [&]() { copy->GetValue("speed"); });
			expectSDKError(LIBMCENV_ERROR_COULDNOTPARSEJSONSTRING, [&]() { own(f.state.ParseJSONString("{")); });
			expectSDKError(LIBMCENV_ERROR_JSONSTRINGISNOTOFTYPEOBJECT, [&]() { own(f.state.ParseJSONString("[]")); });
		}

		void jsonArray()
		{
			CEnvironmentFixture f;
			auto object = own(f.state.CreateJSONObject());
			auto array = own(object->AddArrayValue("data"));
			array->AddValue("first");
			array->AddIntegerValue(42);
			array->AddBoolValue(false);
			array->AddDoubleValue(2.5);
			own(array->AddArrayValue())->AddValue("nested");
			own(array->AddObjectValue())->AddValue("unit", "mm");
			auto copy = own(f.state.ParseJSONString(object->SerializeToString()));
			auto data = own(copy->GetArrayValue("data"));
			assertTrue(data->GetElementCount() == 6 && data->GetValue(0) == "first");
			assertTrue(data->GetIntegerValue(1) == 42 && data->GetDoubleValue(3) == 2.5);
			assertFalse(data->GetBoolValue(2));
			assertTrue(data->GetElementType(4) == LibMCEnv::eJSONObjectType::ArrayType);
			assertTrue(own(data->GetArrayValue(4))->GetValue(0) == "nested");
			assertTrue(own(data->GetObjectValue(5))->GetValue("unit") == "mm");
			data->RemoveElement(1);
			assertTrue(data->GetElementCount() == 5 && data->GetDoubleValue(2) == 2.5);
			assertFalse(data->GetBoolValue(1));
			expectSDKError(LIBMCENV_ERROR_INVALIDJSONMEMBERINDEX, [&]() { data->RemoveElement(5); });
			expectSDKError(LIBMCENV_ERROR_JSONMEMBERHASINVALIDTYPE, [&]() { data->GetValue(2); });
			expectSDKError(LIBMCENV_ERROR_JSONMEMBERISNOTARRAY, [&]() { own(data->GetArrayValue(0)); });
		}

		void uuidList()
		{
			CEnvironmentFixture f;
			auto list = own(f.state.CreateUUIDList());
			auto first = Utils::createUUID(), second = Utils::createUUID();
			list->Add(first);
			list->Add(second);
			expectSDKError(LIBMCENV_ERROR_INVALIDUUIDLIST, [&]() { list->Add(first); });
			assertTrue(list->GetCount() == 2 && list->GetUUID(1) == second);
			assertTrue(list->Remove(first) && !list->Contains(first));
			assertFalse(list->Remove(first));
			assertTrue(list->GetUUID(0) == second);
			expectSDKError(LIBMCENV_ERROR_INVALIDUUIDLISTINDEX, [&]() { list->GetUUID(1); });
			list->Clear();
			assertTrue(list->ToJSON() == "[]");
		}

		void dateTime()
		{
			CEnvironmentFixture f;
			auto leap = own(f.state.GetCustomDateTime(2024, 2, 29, 23, 59, 59, 999999));
			assertTrue(leap->IsLeapYear());
			auto next = own(leap->Duplicate());
			next->ShiftByMicroseconds(1);
			uint32_t year, month, day, hour, minute, second, micros;
			next->GetDate(year, month, day);
			next->GetTime(hour, minute, second, micros);
			assertTrue(year == 2024 && month == 3 && day == 1);
			assertTrue(hour == 0 && minute == 0 && second == 0 && micros == 0);
			assertTrue(leap->IsEarlierThan(next.get()) && next->IsLaterThan(leap.get()));
			auto delta = own(next->GetTimeDifference(leap.get()));
			assertTrue(delta->ToMicroseconds() == 1);
			next->SubtractDuration(delta.get());
			assertTrue(leap->IsEqualTo(next.get()));
			next->AddDuration(delta.get());
			auto epoch = own(f.state.GetCustomDateTime(1970, 1, 1, 0, 0, 0, 0));
			expectSDKError(LIBMCENV_ERROR_DATETIMEOUTOFBOUNDS, [&]() { epoch->SubtractDuration(delta.get()); });
			assertTrue(epoch->ToMicrosecondsSince1970() == 0);
			leap->RoundUpToMonth();
			assertTrue(leap->IsEqualTo(next.get()));
			next->ShiftByDays(-1);
			next->RoundDownToMonth();
			next->GetDate(year, month, day);
			assertTrue(month == 2 && day == 1);
			next->RoundDownToYear();
			assertTrue(next->ToUnixTimestamp() == 1704067200);
			expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { next->IsEqualTo(nullptr); });
		}

		void dataSeries()
		{
			CEnvironmentFixture f;
			auto series = own(f.state.CreateDataSeries("temperature"));
			auto id = series->GetUUID();
			assertTrue(f.state.HasDataSeries(id) && series->IsEmpty());
			LibMCEnv::sTimeStreamEntry entries[] = {{100, 1.5}, {200, -2.0}, {300, 10.0}};
			series->SetAllEntries(3, entries);
			auto view = own(f.state.FindDataSeries(id));
			assertTrue(view->GetName() == "temperature" && view->GetMinimum() == 100 && view->GetMaximum() == 300);
			auto version = view->GetVersion();
			LibMCEnv::sTimeStreamEntry invalid[] = {{10, 4.0}, {10, 5.0}};
			expectSDKError(LIBMCENV_ERROR_DATASERIESTIMESTAMPSNOTINCREMENTING, [&]() { series->SetAllEntries(2, invalid); });
			expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { series->SetAllEntries(1, nullptr); });
			assertTrue(view->GetVersion() == version, "Rejected samples must leave the published series unchanged");
			LibMCEnv::sTimeStreamEntry result[3]{};
			uint64_t needed = 0;
			expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { view->GetAllEntries(2, &needed, result); });
			view->GetAllEntries(3, &needed, result);
			assertTrue(needed == 3 && result[1].m_Value == -2.0 && result[2].m_TimestampInMicroSeconds == 300);
			series->Clear();
			assertTrue(view->IsEmpty());
			f.state.ReleaseDataSeries(id);
			assertFalse(f.state.HasDataSeries(id));
			expectError(LIBMC_ERROR_DATASERIESNOTFOUND, [&]() { f.state.ReleaseDataSeries(id); });
		}

		void fieldData()
		{
			CEnvironmentFixture f;
			auto data = own(f.state.CreateDiscreteField2D(3, 2, 25.4, 25.4, 5, 6, 0.0));
			data->SetPixel(1, 0, 4.5);
			data->SetPixel(2, 1, -3);
			auto copy = own(data->Duplicate());
			data->Clamp(0.0, 2.0);
			assertTrue(data->GetPixel(1, 0) == 2 && data->GetPixel(2, 1) == 0);
			assertTrue(copy->GetPixel(1, 0) == 4.5 && copy->GetPixel(2, 1) == -3);
			double x, y;
			copy->GetOriginInMM(x, y);
			assertTrue(x == 5 && y == 6);
			copy->GetSizeInMM(x, y);
			assertTrue(std::abs(x - 3.0) < 1e-6 && std::abs(y - 2.0) < 1e-6);
			copy->Clear(9.0);
			assertTrue(copy->GetPixel(1, 0) == 9.0 && data->GetPixel(1, 0) == 2.0);
		}

		void streams()
		{
			CEnvironmentFixture f;
			expectSDKError(LIBMCENV_ERROR_EMPTYJOURNALSTREAMNAME, [&]() { own(f.state.CreateTemporaryStream("", "text/plain")); });
			auto writer = own(f.state.CreateTemporaryStream("job.txt", "text/plain"));
			writer->WriteString("abc");
			assertTrue(writer->GetWritePosition() == 3 && !writer->IsFinished());
			writer->Finish();
			assertTrue(writer->IsFinished());
			auto reader = own(writer->GetStreamReader());
			assertTrue(reader->GetSize() == 3 && reader->GetUUID() == writer->GetUUID());
			Bytes bytes(3);
			uint64_t count = 0;
			reader->ReadData(2, 0, &count, nullptr);
			assertTrue(count == 2 && reader->GetReadPosition() == 0);
			reader->ReadData(2, bytes.size(), &count, bytes.data());
			assertTrue(bytes[0] == 'a' && bytes[1] == 'b' && reader->GetReadPosition() == 2);
			expectSDKError(LIBMCENV_ERROR_STREAMREADEXCEEDSSTREAMSIZE, [&]() { reader->ReadData(2, 3, nullptr, bytes.data()); });
			reader->ReadAllData(3, &count, bytes.data());
			assertTrue(count == 3 && std::string(bytes.begin(), bytes.end()) == "abc");
		}

		void users()
		{
			CEnvironmentFixture f;
			auto users = own(f.state.CreateUserManagement());
			auto create = [&](const std::string& role) {
				return users->CreateUser("worker", role, std::string(64, 'c'), std::string(64, 'd'), "Test Worker");
			};
			expectSDKError(LIBMCENV_ERROR_INVALIDUSERROLE, [&]() { create("unknown"); });
			assertFalse(users->UserExists("worker"));
			auto id = create("default");
			assertTrue(users->UserUUIDExists(id) && users->GetUserUUID("worker") == id);
			assertTrue(users->GetUsernameByUUID(id) == "worker" && users->GetUserRoleByUUID(id) == "default");
			users->SetUserDescriptionByUUID(id, "Updated");
			assertTrue(users->GetUserDescription("worker") == "Updated");
			users->SetUserDescription("worker", "Edited");
			assertTrue(users->GetUserDescriptionByUUID(id) == "Edited");
			auto active = own(users->GetActiveUsers());
			assertTrue(active->Count() == 2);
			auto index = active->GetUUID(0) == id ? 0u : 1u;
			assertTrue(active->GetUUID(index) == id && active->GetUsername(index) == "worker");
			assertTrue(active->GetRole(index) == "default" && active->GetDescription(index) == "Edited");
			expectSDKError(LIBMCENV_ERROR_INVALIDUSERROLE, [&]() { users->SetUserRole("worker", "unknown"); });
			expectSDKError(LIBMCENV_ERROR_EMPTYUSERLOGIN, [&]() { users->GetUserRole(""); });
			std::string name, description, role, language;
			f.model->CreateLoginHandler()->GetUserPropertiesByUUID(id, name, description, role, language);
			assertTrue(name == "worker" && description == "Edited" && role == "default");
		}

		void uiEvents()
		{
			CEnvironmentFixture f;
			auto session = Utils::createUUID(), sender = Utils::createUUID();
			auto auth = std::make_shared<AMC::CAPIAuth>(session, std::string(64, 'a'), f.user, true, nullptr);
			LibMCEnv::Impl::CUIEnvironment ui(f.system()->uiHandler(), sender, "main.controls.run", auth, "");
			assertTrue(ui.GetSessionUUID() == session && ui.GetCurrentUserUUID() == f.user->getUUID());
			assertTrue(ui.GetCurrentUserLogin() == "tester" && ui.GetCurrentUserDescription() == "Test User");
			assertTrue(ui.RetrieveEventSenderUUID() == sender && ui.RetrieveEventSenderPage() == "main");
			ui.setExternalEventParameters(R"({"mode":"run","count":42})");
			assertTrue(ui.HasExternalEventParameter("mode") && ui.GetExternalEventParameter("mode") == "run");
			expectSDKError(LIBMCENV_ERROR_EXTERNALEVENTPARAMETERISNOTSTRING, [&]() { ui.GetExternalEventParameter("count"); });
			expectSDKError(LIBMCENV_ERROR_COULDNOTFINDEXTERNALEVENTPARAMETER, [&]() { ui.GetExternalEventParameter("missing"); });
			ui.SetStringResult("phase", "ready");
			ui.SetIntegerResult("count", 42);
			ui.SetBoolResult("enabled", true);
			ui.SetDoubleResult("speed", 0.5);
			expectSDKError(LIBMCENV_ERROR_DUPLICATEEXTERNALEVENTRETURNKEY, [&]() { ui.SetIntegerResult("count", 0); });
			rapidjson::Document result;
			result.Parse(ui.getExternalEventReturnValues().c_str());
			assertTrue(textField(result, "phase") == "ready" && numberField(result, "count") == 42);
			field(result, "enabled", rapidjson::kTrueType);
			assertTrue(field(result, "speed", rapidjson::kNumberType).GetDouble() == 0.5);
			expectSDKError(LIBMCENV_ERROR_COULDNOTPARSEEVENTPARAMETERJSON, [&]() { ui.setExternalEventParameters("{"); });
		}

		void buildData()
		{
			CEnvironmentFixture f;
			auto build = f.build();
			assertTrue(build->GetName() == "test.3mf" && build->GetLayerCount() == 1);
			auto stored = f.model->CreateBuildJobHandler()->RetrieveJob(build->GetBuildUUID());
			assertTrue(build->GetStorageUUID() == stored->GetStorageStreamUUID());
			build->StoreMetaDataString("operator", "tester");
			auto reopened = own(f.state.GetBuildJob(build->GetBuildUUID()));
			assertTrue(reopened->HasMetaDataString("operator") && reopened->GetMetaDataString("operator") == "tester");
			Bytes content{0, 1, 255, 0};
			auto id = build->AddBinaryData("result", "Result", "application/octet-stream", f.user->getUUID(), content.size(), content.data());
			assertTrue(build->HasAttachment(id) && build->HasAttachmentIdentifier("result"));
			assertTrue(stored->RetrieveJobDataByIdentifier("result")->GetDataUUID() == id);
			auto reader = own(reopened->LoadStreamByIdentifier("result"));
			auto other = own(build->LoadStreamByUUID(id));
			assertTrue(reader->GetUUID() == other->GetUUID());
			Bytes bytes(content.size());
			reader->ReadAllData(bytes.size(), nullptr, bytes.data());
			assertTrue(bytes == content);
		}

		void buildLayers()
		{
			CEnvironmentFixture f;
			auto build = f.build();
			build->LoadToolpath();
			assertTrue(build->ToolpathIsLoaded());
			auto path = own(build->CreateToolpathAccessor());
			assertTrue(path->GetBuildUUID() == build->GetBuildUUID() && path->GetStorageUUID() == build->GetStorageUUID());
			assertTrue(path->GetLayerCount() == 1 && path->GetPartCount() == 1);
			auto layer = own(path->LoadLayer(0));
			assertTrue(layer->GetSegmentCount() == 1 && layer->SegmentIsPolyline(0) && !layer->SegmentIsHatchSegment(0));
			assertTrue(layer->GetZValueInMM() == build->GetZValueInMM(0) && layer->GetUnits() == path->GetUnits());
			auto part = own(path->GetPart(0));
			assertTrue(part->GetUUID() == layer->GetSegmentPartUUID(0));
			assertTrue(own(path->FindPartByUUID(part->GetUUID()))->GetUUID() == part->GetUUID());
			assertTrue(layer->GetSegmentProfileDoubleValueDef(0, "", "laserpower", 0) == 100);
			assertTrue(layer->GetSegmentProfileDoubleValueDef(0, "", "missing", -1) == -1);
			uint64_t count = 0;
			layer->GetSegmentPolylineDataInMM(0, 0, &count, nullptr);
			assertTrue(count == 3 && layer->GetSegmentPolylinePointCount(0) == count);
			LibMCEnv::sFloatPosition2D points[3]{};
			expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { layer->GetSegmentPolylineDataInMM(0, 2, nullptr, points); });
			layer->GetSegmentPolylineDataInMM(0, 3, nullptr, points);
			double minX, minY, maxX, maxY;
			layer->CalculateExtentsInMM(minX, minY, maxX, maxY);
			assertTrue(minX == 0 && minY == 0 && maxX > 0 && maxY > 0);
			assertTrue(maxX == points[1].m_Coordinates[0] && maxY == points[2].m_Coordinates[1]);
			build->DisablePart(part->GetUUID());
			assertTrue(build->PartIsDisabled(part->GetUUID()));
			build->EnableAllParts();
			assertFalse(build->PartIsDisabled(part->GetUUID()));
			build->UnloadToolpath();
			assertFalse(build->ToolpathIsLoaded());
		}

		std::unique_ptr<LibMCEnv::Impl::ILibraryKind> materialKind(CEnvironmentFixture& f)
		{
			auto library = own(f.state.CreateLibraryHandler());
			auto kind = own(library->RegisterKind("com.autodesk.unittest.material", "Materials"));
			const std::string xsd = R"(<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:element name="Configuration"/></xs:schema>)";
			const std::string xml = R"(<Configuration xmlns="com.autodesk.unittest.material"><Speed value="10"/></Configuration>)";
			assertTrue(kind->EnsureXSDVersion(xsd, 1, xml));
			assertFalse(kind->EnsureXSDVersion(xsd, 1, xml));
			assertTrue(kind->GetRuntimeSchemaVersion() == 1);
			assertTrue(own(library->FindKind(kind->GetSchemaType()))->GetUUID() == kind->GetUUID());
			return kind;
		}

		void libraryVersions()
		{
			CEnvironmentFixture f;
			auto kind = materialKind(f);
			auto group = kind->CreateGroup("Metals", 1);
			auto user = f.user->getUUID();
			auto entry = own(kind->CreateEntry("Ti64", "Titanium", group, user));
			assertTrue(entry->GetGroupUUID() == group);
			auto original = entry->GetCurrentVersionUUID();
			auto edit = own(entry->CreateWorkingCopy());
			auto stale = own(entry->CreateWorkingCopy());
			assertTrue(edit->GetBaseVersionUUID() == original && edit->GetIntegerParameter("Speed") == 10);
			edit->SetIntegerParameter("Speed", 15);
			edit->SetCustomParameter("supplier", "A");
			assertTrue(edit->HasChanges() && edit->GetCustomParameterCount() == 1);
			auto saved = own(edit->Commit(user, "Faster"));
			assertTrue(saved->GetParentUUID() == original && saved->GetVersionNumber() == 2);
			stale->SetIntegerParameter("Speed", 3);
			expectSDKError(LIBMCENV_ERROR_CONFIGURATIONVERSIONCONFLICT, [&]() { own(stale->Commit(user, "Stale")); });
			auto updated = own(entry->CreateWorkingCopy());
			assertTrue(updated->GetIntegerParameter("Speed") == 15 && updated->GetCustomParameter("supplier") == "A");
			auto restored = own(entry->RestoreVersion(original, user));
			assertTrue(restored->GetRestoredFromUUID() == original && restored->GetVersionNumber() == 3);
			assertTrue(own(entry->CreateWorkingCopy())->GetIntegerParameter("Speed") == 10);
			kind->SelectEntry(entry->GetUUID());
			auto list = f.request(Request::rtGet, "api/library");
			auto& kinds = field(list, "kinds", rapidjson::kArrayType);
			assertTrue(kinds.Size() == 1 && textField(kinds[0], "selectedentryuuid") == entry->GetUUID());
			AMC::CAPIFormFields query;
			query.addRequestParameter("kind", kind->GetSchemaType());
			auto entries = f.request(Request::rtGet, "api/library/entries", "", 200, true, query);
			assertTrue(field(entries, "groups", rapidjson::kArrayType).Size() == 1);
			auto& rows = field(entries, "entries", rapidjson::kArrayType);
			assertTrue(rows.Size() == 1 && textField(rows[0], "uuid") == entry->GetUUID());
			query.addRequestParameter("entry", entry->GetUUID());
			auto history = f.request(Request::rtGet, "api/library/versions", "", 200, true, query);
			assertTrue(field(history, "versions", rapidjson::kArrayType).Size() == 3);
			assertTrue(textField(history, "currentuuid") == restored->GetUUID());
			query.addRequestParameter("version", saved->GetUUID());
			auto version = f.request(Request::rtGet, "api/library/version", "", 200, true, query);
			assertTrue(textField(version, "settings") == saved->GetSettingsXML());
			assertTrue(numberField(version, "versionnumber") == 2);
		}

		void libraryPackage()
		{
			CEnvironmentFixture source;
			auto kind = materialKind(source);
			auto entry = own(kind->CreateEntry("Steel", "Steel grade", "", source.user->getUUID()));
			auto edit = own(entry->CreateWorkingCopy());
			edit->SetIntegerParameter("Speed", 45);
			edit->SetCustomParameter("grade", "316L");
			auto version = own(edit->Commit(source.user->getUUID(), "Calibrated"));
			auto package = entry->Export(version->GetUUID());
			CEnvironmentFixture target;
			auto destination = materialKind(target);
			auto user = target.user->getUUID();
			expectSDKError(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, [&]() { own(destination->ImportEntry("<broken>", user)); });
			auto imported = own(destination->ImportEntry(package, user));
			assertTrue(imported->GetName() == entry->GetName() && imported->GetUUID() == entry->GetUUID());
			auto copy = own(imported->CreateWorkingCopy());
			assertTrue(copy->GetCustomParameter("grade") == "316L" && copy->GetIntegerParameter("Speed") == 45);
			auto duplicate = own(destination->DuplicateEntry(imported->GetUUID(), "Second", user));
			assertTrue(duplicate->GetUUID() != imported->GetUUID());
			assertTrue(own(duplicate->CreateWorkingCopy())->GetIntegerParameter("Speed") == 45);
		}

		void executionData()
		{
			CEnvironmentFixture f;
			auto build = f.build();
			auto user = f.user->getUUID();
			auto execution = own(build->StartExecution("Trial", user));
			auto id = execution->GetUUID();
			assertTrue(build->HasExecution(id) && f.state.HasBuildExecution(id));
			assertTrue(execution->IsInProcess() && execution->GetBuildUUID() == build->GetBuildUUID());
			assertTrue(execution->HasAttachedUser() && execution->GetUserUUID() == user);
			Bytes bytes{0, 7, 42};
			auto dataID = execution->AddBinaryData("trace", "Trace", "application/octet-stream", user, bytes.size(), bytes.data());
			assertTrue(execution->HasAttachment(dataID) && execution->HasAttachmentIdentifier("trace"), "Expected the execution attachment ID");
			assertFalse(build->HasAttachment(dataID));
			auto reader = own(execution->LoadStreamByUUID(dataID));
			Bytes copy(bytes.size());
			reader->ReadAllData(copy.size(), nullptr, copy.data());
			assertTrue(copy == bytes);
			execution->SetStatusToFinished();
			expectSDKError(LIBMCENV_ERROR_CANNOTCHANGESTATUSOFBUILDEXECUTION, [&]() { execution->SetStatusToFinished(); });
			auto saved = own(f.state.GetBuildExecution(id));
			assertTrue(saved->IsFinished() && saved->GetDescription() == "Trial");
			assertTrue(saved->GetEndTimeStampInMicroseconds() >= saved->GetStartTimeStampInMicroseconds());
		}

		std::unique_ptr<LibMCEnv::Impl::CDriverEnvironment> makeDriver(CEnvironmentFixture& f)
		{
			auto group = f.parameters->addGroup("drive", "Drive");
			group->setJournal(nullptr, "main");
			auto system = f.system();
			return std::make_unique<LibMCEnv::Impl::CDriverEnvironment>(group,
				std::make_shared<AMC::CResourcePackage>("driver"), std::make_shared<AMC::CResourcePackage>("machine"),
				system->getToolpathHandlerInstance(), system->getMeshHandlerInstance(), f.database.path().string(),
				system->getLoggerInstance(), f.model, f.clock, "drive", system->getStateJournalInstance(),
				system->getTelemetryHandlerInstance(), system->getStreamRegistryInstance());
		}

		void driverStatus()
		{
			CEnvironmentFixture f;
			auto driver = makeDriver(f);
			assertTrue(driver->ParameterNameIsValid("speed"));
			assertFalse(driver->ParameterNameIsValid("bad name"));
			driver->setIsInitializing(true);
			driver->RegisterIntegerParameter("position", "Position", 0);
			driver->RegisterStringParameter("mode", "Mode", "idle");
			driver->RegisterBoolParameter("ready", "Ready", false);
			driver->RegisterDoubleParameterWithUnits("speed", "Speed", 0, 0.001);
			driver->RegisterUUIDParameter("job", "Job", Utils::createEmptyUUID());
			driver->setIsInitializing(false);
			expectSDKError(LIBMCENV_ERROR_DRIVERISNOTINITIALISING, [&]() { driver->RegisterBoolParameter("late", "Late", false); });
			assertFalse(f.state.HasParameter("drive", "late"));
			auto session = own(driver->CreateStatusUpdateSession());
			assertTrue(session->GetIntegerParameter("position") == 0 && !session->GetBoolParameter("ready"));
			driver->SetIntegerParameter("position", 8);
			driver->SetStringParameter("mode", "running");
			driver->SetDoubleParameter("speed", 0.5);
			driver->SetBoolParameter("ready", true);
			auto job = Utils::createUUID();
			driver->SetUUIDParameter("job", job);
			assertTrue(session->GetIntegerParameter("position") == 8 && session->GetStringParameter("mode") == "running");
			assertTrue(session->GetDoubleParameter("speed") == 0.5 && session->GetBoolParameter("ready"));
			assertTrue(session->GetUUIDParameter("job") == job);
			session->SetIntegerParameter("position", 12);
			session->SetStringParameter("mode", "holding");
			session->SetDoubleParameter("speed", 0.0);
			session->SetBoolParameter("ready", false);
			assertTrue(f.state.GetIntegerParameter("drive", "position") == 12 && f.state.GetStringParameter("drive", "mode") == "holding");
			assertTrue(f.state.GetDoubleParameter("drive", "speed") == 0.0 && !f.state.GetBoolParameter("drive", "ready"));
		}

		void telemetryLookup()
		{
			CEnvironmentFixture f;
			auto driver = makeDriver(f);
			auto session = own(driver->CreateStatusUpdateSession());
			auto checkMissing = [&](auto& owner) {
				std::unique_ptr<LibMCEnv::Impl::ITelemetryChannel> missing(owner.FindTelemetryChannel("cycle", false));
				assertTrue(missing == nullptr);
				expectError(LIBMC_ERROR_TELEMETRYCHANNELNOTFOUND, [&]() { own(owner.FindTelemetryChannel("cycle", true)); });
			};
			checkMissing(f.state);
			checkMissing(*driver);
			checkMissing(*session);
			const auto marker = LibMCEnv::eTelemetryChannelType::CustomMarker;
			auto stateChannel = own(f.state.RegisterTelemetryChannel("cycle", "Cycle", marker));
			auto driverChannel = own(driver->RegisterTelemetryChannel("cycle", "Cycle", marker));
			assertTrue(stateChannel->GetGlobalIdentifier() == "main.cycle");
			assertTrue(driverChannel->GetGlobalIdentifier() == "drive.cycle");
			assertTrue(own(session->FindTelemetryChannel("cycle", false))->GetGlobalIdentifier() == "drive.cycle");
			assertTrue(own(f.state.FindTelemetryChannel("cycle", true))->GetParent() == "main");
			assertTrue(own(driver->FindTelemetryChannel("cycle", true))->GetIdentifier() == "cycle");
		}

	public:
		std::string getTestGroupName() override { return "EnvironmentSDK"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("Parameters", "Typed state parameters and transition identity", mandatory, [this]() { parameters(); });
			registerTest("JSONValues", "Typed SDK JSON values survive binary serialization", mandatory, [this]() { jsonValues(); });
			registerTest("JSONArray", "Nested JSON arrays preserve order on removal", mandatory, [this]() { jsonArray(); });
			registerTest("UUIDList", "UUID lists enforce uniqueness and bounds", mandatory, [this]() { uuidList(); });
			registerTest("DateTime", "Leap day rollover and absolute duration arithmetic", mandatory, [this]() { dateTime(); });
			registerTest("DataSeries", "Rejected sample updates preserve published data", mandatory, [this]() { dataSeries(); });
			registerTest("FieldData", "Clamped fields and duplicates retain independent values", mandatory, [this]() { fieldData(); });
			registerTest("Streams", "Temporary stream cursor and read limits", mandatory, [this]() { streams(); });
			registerTest("Users", "SDK user edits persist through login storage", mandatory, [this]() { users(); });
			registerTest("UIEvents", "External UI event arguments and typed replies", mandatory, [this]() { uiEvents(); });
			registerTest("BuildData", "Job attachments and metadata persist on reopen", mandatory, [this]() { buildData(); });
			registerTest("BuildLayers", "Layer geometry, profile values and part selection", mandatory, [this]() { buildLayers(); });
			registerTest("LibraryVersions", "Version edits, stale commits and restores agree with the API history", mandatory, [this]() { libraryVersions(); });
			registerTest("LibraryPackage", "Export and import preserve settings across independent databases", mandatory, [this]() { libraryPackage(); });
			registerTest("ExecutionData", "Execution attachments and terminal status survive reopening the job", mandatory, [this]() { executionData(); });
			registerTest("DriverStatus", "Driver status updates are visible to state code after initialization", mandatory, [this]() { driverStatus(); });
			registerTest("TelemetryLookup", "Optional and mandatory telemetry lookups honor owner namespaces", mandatory, [this]() { telemetryLookup(); });
		}
	};
}

void AMCUnitTest::CUnitTests::registerEnvironmentTests()
{
	registerTestGroup(std::make_shared<CEnvironmentTests>());
}
