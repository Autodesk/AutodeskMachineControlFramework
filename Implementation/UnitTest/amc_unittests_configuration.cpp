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
#include "amc_ui_handler.hpp"
#include "amc_driverhandler.hpp"
#include <fstream>
#include "common_importstream_native.hpp"

namespace AMCUnitTest {
	namespace {
		struct CResourceConfiguration : CConfigurationFixture {
			CResourceConfiguration()
			{
				AMCCommon::CImportStream_Native stream(AMC_TEST_RECIPE_PACKAGE);
				auto resources = AMC::CResourcePackage::makeFromStream(&stream, "laser", "http://schemas.autodesk.com/amc/resourcepackage/2020/07");
				system()->uiHandler()->setCoreResourcePackage(resources);
				handler = own(state.CreateMachineConfigurationHandler());
				type = own(handler->FindConfigurationTypeBySchema(schema));
			}
		};
	}

	class CConfigurationSDKTests : public CEnvironmentChecks {
		template<class F> void expectDataError(LibMCDataResult code, F action)
		{
			try {
				action();
			}
			catch (const LibMCData::ELibMCDataException& error) {
				assertTrue(error.getErrorCode() == code, error.what());
				return;
			}
			assertTrue(false, "Expected a data model error");
		}

	public:
		std::string getTestGroupName() override { return "ConfigurationSDK"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("InvalidSchemaResource", "Reject an XML document supplied as the schema resource", mandatory, [this]() {
				CResourceConfiguration f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(f.type->RegisterXSDFromResource("laser", "laser", 1, true)); });
				assertTrue(f.type->GetLatestXSDNumericVersion() == 0);
			});
			registerTest("WrongDefaultNamespace", "Fail before writing a schema when the default resource has another namespace", mandatory, [this]() {
				CResourceConfiguration f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(f.type->RegisterXSDFromResource("laser_schema", "route", 1, true)); });
				assertTrue(f.type->GetLatestXSDNumericVersion() == 0 && !f.type->GetLatestConfigurationVersion());
			});
			registerTest("TypeIterator", "Count rewind and independently clone Type snapshots", mandatory, [this]() {
				CConfigurationFixture f;
				own(f.handler->RegisterMachineConfigurationType("com.autodesk.other", "Other"));
				auto list = own(f.handler->ListRegisteredTypes());
				assertTrue(list->Count() == 2 && list->MoveNext());
				auto first = own(list->GetCurrent())->GetUUID();
				assertTrue(list->MoveNext() && own(list->GetCurrent())->GetUUID() != first);
				auto copy = own(list->Clone());
				auto typed = dynamic_cast<LibMCEnv::Impl::IMachineConfigurationTypeIterator*>(copy.get());
				assertTrue(typed && typed->Count() == 2 && typed->MoveNext() && own(typed->GetCurrent())->GetUUID() == first);
				assertTrue(list->MovePrevious() && own(list->GetCurrent())->GetUUID() == first && !list->MovePrevious());
				assertTrue(typed->MoveNext() && !typed->MoveNext() && list->MoveNext());
			});
			registerTest("XSDIterator", "Count rewind and independently clone XSD snapshots", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.ensure(2);
				auto list = own(f.type->ListXSDVersions());
				assertTrue(list->Count() == 2 && list->MoveNext());
				auto first = own(list->GetCurrent())->GetUUID();
				assertTrue(list->MoveNext() && own(list->GetCurrent())->GetUUID() != first);
				auto copy = own(list->Clone());
				auto typed = dynamic_cast<LibMCEnv::Impl::IMachineConfigurationXSDIterator*>(copy.get());
				assertTrue(typed && typed->Count() == 2 && typed->MoveNext() && own(typed->GetCurrent())->GetUUID() == first);
				assertTrue(list->MovePrevious() && own(list->GetCurrent())->GetUUID() == first && !list->MovePrevious());
				assertTrue(typed->MoveNext() && !typed->MoveNext() && list->MoveNext());
			});
			registerTest("VersionIterator", "Count rewind and independently clone Version snapshots", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.calibrate();
				auto list = own(f.type->ListAllConfigurationVersions());
				assertTrue(list->Count() == 2 && list->MoveNext());
				auto first = own(list->GetCurrent())->GetVersionUUID();
				assertTrue(list->MoveNext() && own(list->GetCurrent())->GetVersionUUID() != first);
				auto copy = own(list->Clone());
				auto typed = dynamic_cast<LibMCEnv::Impl::IMachineConfigurationVersionIterator*>(copy.get());
				assertTrue(typed && typed->Count() == 2 && typed->MoveNext() && own(typed->GetCurrent())->GetVersionUUID() == first);
				assertTrue(list->MovePrevious() && own(list->GetCurrent())->GetVersionUUID() == first && !list->MovePrevious());
				assertTrue(typed->MoveNext() && !typed->MoveNext() && list->MoveNext());
			});
			registerTest("RegisterResources", "Register a schema and its default configuration from the packaged resources", mandatory, [this]() {
				CResourceConfiguration f;
				auto xsd = own(f.type->RegisterXSDFromResource("laser_schema", "laser", 1, true));
				assertTrue(xsd->GetXSDString().find("xs:integer") != std::string::npos);
				assertTrue(own(f.type->EnsureActiveConfiguration())->GetIntegerParameter("Power", 0, 500) == 180);
			});
			registerTest("ResourceVersionPolicy", "Enforce strict and optional registration for an existing XSD", mandatory, [this]() {
				CResourceConfiguration f;
				own(f.type->RegisterXSDFromResource("laser_schema", "laser", 2, true));
				assertTrue(!f.type->RegisterXSDFromResource("laser_schema", "laser", 1, false));
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(f.type->RegisterXSDFromResource("laser_schema", "laser", 2, true)); });
				assertTrue(f.type->GetLatestXSDNumericVersion() == 2);
			});
			registerTest("MissingResources", "Fail before registering a partial schema if either resource is missing", mandatory, [this]() {
				CResourceConfiguration f;
				expectSDKError(LIBMCENV_ERROR_RESOURCEENTRYNOTFOUND, [&]() { own(f.type->RegisterXSDFromResource("missing", "laser", 1, true)); });
				expectSDKError(LIBMCENV_ERROR_RESOURCEENTRYNOTFOUND, [&]() { own(f.type->RegisterXSDFromResource("laser_schema", "missing", 1, true)); });
				assertTrue(f.type->GetLatestXSDNumericVersion() == 0);
			});
			registerTest("ForeignSchema", "Reject schema IDs owned by another configuration type", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto other = own(f.handler->RegisterMachineConfigurationType("com.autodesk.second", "Second"));
				own(other->EnsureXSDVersion(f.xsd, 1, R"(<Configuration xmlns="com.autodesk.second"/>)"));
				auto xsd = f.active()->GetXSDUUID();
				expectDataError(LIBMCDATA_ERROR_MACHINECONFIGURATIONTYPEMISMATCH, [&]() { own(other->FindXSDByUUID(xsd)); });
				expectDataError(LIBMCDATA_ERROR_MACHINECONFIGURATIONTYPEMISMATCH, [&]() { own(other->ListConfigurationVersionsForXSD(xsd)); });
			});
			registerTest("ForeignVersion", "Prevent access to versions of another type through history or restore", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto other = own(f.handler->RegisterMachineConfigurationType("com.autodesk.second", "Second"));
				own(other->EnsureXSDVersion(f.xsd, 1, R"(<Configuration xmlns="com.autodesk.second"/>)"));
				auto xsd = f.active()->GetXSDUUID();
				auto version = f.active()->GetVersionUUID();
				assertTrue(!other->FindConfigurationVersionByUUID(version));
				expectSDKError(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, [&]() { own(other->RestoreVersion(version, f.operatorID)); });
				assertTrue(configurationCount(own(other->ListAllConfigurationVersions())) == 1);
			});
			registerTest("ForeignDefault", "Reject creating a default for another type's XSD", mandatory, [this]() {
				CConfigurationFixture f;
				auto xsd = own(f.type->RegisterNewXSD(f.xsd, 1));
				auto other = own(f.handler->RegisterMachineConfigurationType("com.autodesk.second", "Second"));
				expectDataError(LIBMCDATA_ERROR_MACHINECONFIGURATIONTYPEMISMATCH, [&]() { own(other->CreateDefaultConfiguration(xsd->GetUUID(), f.xml(1), xsd->GetTimestamp())); });
				assertTrue(!f.type->GetLatestConfigurationVersion());
			});
			registerTest("TypeIdentity", "Return persistent name schema UUID and timestamp", mandatory, [this]() {
				CConfigurationFixture f;
				assertTrue(f.type->GetName() == "Laser" && f.type->GetSchemaType() == f.schema);
				assertTrue(!f.type->GetTimestamp().empty() && f.type->GetUUID() != Utils::createEmptyUUID());
			});
			registerTest("RepeatRegistration", "Reuse a matching type without duplicating it", mandatory, [this]() {
				CConfigurationFixture f;
				auto again = own(f.handler->RegisterMachineConfigurationType(f.schema, "Laser"));
				assertTrue(again->GetUUID() == f.type->GetUUID() && configurationCount(own(f.handler->ListRegisteredTypes())) == 1);
			});
			registerTest("ConflictingName", "Reject a second name for the same schema", mandatory, [this]() {
				CConfigurationFixture f;
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONSCHEMATYPEALREADYREGISTERED, [&]() { own(f.handler->RegisterMachineConfigurationType(f.schema, "Other")); });
				assertTrue(own(f.handler->FindConfigurationTypeBySchema(f.schema))->GetName() == "Laser");
			});
			registerTest("TypeLookup", "Resolve the registered type by UUID and schema", mandatory, [this]() {
				CConfigurationFixture f;
				assertTrue(f.handler->HasMachineConfigurationType(f.schema) && !f.handler->HasMachineConfigurationType("unregistered"));
				assertTrue(own(f.handler->FindConfigurationTypeByUUID(f.type->GetUUID()))->GetSchemaType() == f.schema);
			});
			registerTest("MissingType", "Return no handle for unknown type references", mandatory, [this]() {
				CConfigurationFixture f;
				assertTrue(!f.handler->FindConfigurationTypeByUUID(Utils::createUUID()) && !f.handler->FindConfigurationTypeBySchema("missing"));
			});
			registerTest("TypeIsolation", "Keep schemas and documents independent between types", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto other = own(f.handler->RegisterMachineConfigurationType("com.autodesk.other", "Other"));
				assertTrue(other->GetUUID() != f.type->GetUUID() && other->GetRuntimeSchemaVersion() == 0);
				assertTrue(!other->GetActiveConfigurationVersion() && other->GetLatestXSDNumericVersion() == 0);
			});
			registerTest("TypeSnapshot", "Enumerate a stable type list after another registration", mandatory, [this]() {
				CConfigurationFixture f;
				auto list = own(f.handler->ListRegisteredTypes());
				own(f.handler->RegisterMachineConfigurationType("com.autodesk.second", "Second"));
				assertTrue(list->MoveNext() && own(list->GetCurrent())->GetUUID() == f.type->GetUUID() && !list->MoveNext());
				assertTrue(configurationCount(own(f.handler->ListRegisteredTypes())) == 2);
			});
			registerTest("NoActiveVersion", "Reject editing when no version exists", mandatory, [this]() {
				CConfigurationFixture f;
				expectSDKError(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONACTIVE, [&]() { own(f.type->GetActiveConfiguration()); });
				expectSDKError(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, [&]() { own(f.type->EnsureActiveConfiguration()); });
			});
			registerTest("EmptyXML", "Reject XML access for a type without versions", mandatory, [this]() {
				CConfigurationFixture f;
				expectSDKError(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONACTIVE, [&]() { own(f.type->GetActiveConfigurationXML()); });
				expectSDKError(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, [&]() { own(f.type->GetLatestConfigurationXML()); });
			});
			registerTest("ZeroSchema", "Reject schema zero before changing runtime or storage", mandatory, [this]() {
				CConfigurationFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.ensure(0); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(f.type->EnsureXSDVersionFromParameterDefaults(f.xsd, 0)); });
				assertTrue(f.type->GetRuntimeSchemaVersion() == 0 && f.type->GetLatestXSDNumericVersion() == 0);
			});
			registerTest("NewSchema", "Return the registered schema text and owning type", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto xsd = own(f.type->GetLatestXSD());
				assertTrue(xsd->GetXSDVersion() == 1 && xsd->GetXSDString() == f.xsd);
				assertTrue(xsd->GetTypeUUID() == f.type->GetUUID() && !xsd->GetTimestamp().empty());
			});
			registerTest("SchemaLookup", "Resolve schema IDs and numbers after an upgrade", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto id = own(f.type->GetLatestXSD())->GetUUID();
				f.ensure(2);
				assertTrue(own(f.type->FindXSDByNumericVersion(1))->GetUUID() == id);
				assertTrue(own(f.type->FindXSDByUUID(id))->GetXSDVersion() == 1 && f.type->GetLatestXSDNumericVersion() == 2);
			});
			registerTest("MissingSchema", "Distinguish unknown schema IDs from registered schemas", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				expectDataError(LIBMCDATA_ERROR_INVALIDPARAM, [&]() { own(f.type->FindXSDByNumericVersion(17)); });
				expectDataError(LIBMCDATA_ERROR_COULDNOTFINDMACHINECONFIGURATIONXSDBYUUID, [&]() { own(f.type->FindXSDByUUID(Utils::createUUID())); });
			});
			registerTest("RepeatSchema", "Ignore new defaults for an already registered version", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto id = f.active()->GetVersionUUID();
				assertTrue(!f.type->EnsureXSDVersion(f.xsd, 1, f.xml(2)));
				assertTrue(f.active()->GetVersionUUID() == id && !f.edit()->HasParameter("Flow"));
			});
			registerTest("SchemaHistory", "Enumerate each installed schema once", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.ensure(3);
				auto list = own(f.type->ListXSDVersions());
				std::set<uint32_t> versions;
				while (list->MoveNext())
					versions.insert(own(list->GetCurrent())->GetXSDVersion());
				assertTrue(versions == std::set<uint32_t>({1, 3}));
			});
			registerTest("ManualDefault", "Create a default version through the explicit XSD API", mandatory, [this]() {
				CConfigurationFixture f;
				auto xsd = own(f.type->RegisterNewXSD(f.xsd, 1));
				auto initial = own(f.type->CreateDefaultConfiguration(xsd->GetUUID(), f.xml(1), xsd->GetTimestamp()));
				assertTrue(initial->GetXSDUUID() == xsd->GetUUID() && initial->GetSchemaVersion() == 1);
				assertTrue(initial->GetConfigurationXMLString() == f.xml(1));
			});
			registerTest("ManualActivation", "Activate the latest default when no runtime schema is registered", mandatory, [this]() {
				CConfigurationFixture f;
				auto xsd = own(f.type->RegisterNewXSD(f.xsd, 1));
				auto initial = own(f.type->CreateDefaultConfiguration(xsd->GetUUID(), f.xml(1), xsd->GetTimestamp()));
				auto doc = own(f.type->EnsureActiveConfiguration());
				assertTrue(doc->GetVersionUUID() == initial->GetVersionUUID() && f.active()->GetVersionUUID() == doc->GetVersionUUID());
			});
			registerTest("CommitOnly", "Commit a child without replacing the explicitly active version in manual mode", mandatory, [this]() {
				CConfigurationFixture f;
				auto xsd = own(f.type->RegisterNewXSD(f.xsd, 1));
				auto initial = own(f.type->CreateDefaultConfiguration(xsd->GetUUID(), f.xml(1), xsd->GetTimestamp()));
				f.type->SetActiveConfigurationVersion(initial->GetVersionUUID());
				auto edit = f.edit();
				edit->SetIntegerParameter("Power", 175);
				auto saved = own(edit->Commit(f.operatorID, "Draft"));
				assertTrue(f.active()->GetVersionUUID() == initial->GetVersionUUID());
				assertTrue(own(f.type->GetLatestConfigurationVersion())->GetVersionUUID() == saved->GetVersionUUID());
			});
			registerTest("ExplicitVersion", "Create a child from XML while keeping the parent immutable", mandatory, [this]() {
				CConfigurationFixture f;
				auto xsd = own(f.type->RegisterNewXSD(f.xsd, 1));
				auto initial = own(f.type->CreateDefaultConfiguration(xsd->GetUUID(), f.xml(1), xsd->GetTimestamp()));
				auto child = own(initial->CreateNewVersion(f.xml(2), f.operatorID, "Changed"));
				assertTrue(child->GetParentUUID() == initial->GetVersionUUID() && child->GetXSDUUID() == initial->GetXSDUUID());
				assertTrue(child->GetConfigurationXMLString() == f.xml(2) && initial->GetConfigurationXMLString() == f.xml(1));
			});
			registerTest("ManualMigration", "Create an explicit version under the specified target XSD", mandatory, [this]() {
				CConfigurationFixture f;
				auto xsd = own(f.type->RegisterNewXSD(f.xsd, 1));
				auto initial = own(f.type->CreateDefaultConfiguration(xsd->GetUUID(), f.xml(1), xsd->GetTimestamp()));
				auto next = own(f.type->RegisterNewXSD(f.xsd, 2));
				auto child = own(initial->MigrateToNewXSD(next.get(), f.xml(2), f.operatorID, "Converted"));
				assertTrue(child->GetSchemaVersion() == 2 && child->GetParentUUID() == initial->GetVersionUUID());
			});
			registerTest("XMLViews", "Open active latest and historical XML documents", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto v = f.active();
				auto a = own(f.type->GetActiveConfigurationXML());
				auto b = own(f.type->GetLatestConfigurationXML());
				auto c = own(v->GetConfigurationXML());
				for (auto doc : {a.get(), b.get(), c.get()})
					assertTrue(own(doc->GetRootNode())->GetName() == "Configuration");
			});
			registerTest("DocumentIdentity", "Match document history and schema metadata", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				auto v = f.active();
				assertTrue(edit->GetVersionUUID() == v->GetVersionUUID() && edit->GetNumericVersion() == v->GetNumericVersion());
				assertTrue(edit->GetXSDUUID() == v->GetXSDUUID() && !edit->HasChanges());
			});
			registerTest("Activation", "Record author parent and trimmed name on activation", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto parent = f.active();
				auto child = own(f.edit()->CommitAndActivate(f.operatorID, "  Test run  "));
				assertTrue(child->GetUserUUID() == f.operatorID && child->GetName() == "Test run" && !child->GetTimestamp().empty());
				assertTrue(child->GetParentUUID() == parent->GetVersionUUID() && child->GetNumericVersion() > parent->GetNumericVersion());
				assertTrue(f.active()->GetVersionUUID() == child->GetVersionUUID());
			});
			registerTest("FindVersion", "Retrieve a historical version after an edit", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto first = f.active();
				f.calibrate();
				auto old = own(f.type->FindConfigurationVersionByUUID(first->GetVersionUUID()));
				assertTrue(old->GetConfigurationXMLString() == first->GetConfigurationXMLString());
			});
			registerTest("MissingVersion", "Reject activation of an unknown version and keep the active ID", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto id = Utils::createUUID();
				auto before = f.active()->GetVersionUUID();
				assertTrue(!f.type->FindConfigurationVersionByUUID(id));
				expectSDKError(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, [&]() { f.type->SetActiveConfigurationVersion(id); });
				assertTrue(f.active()->GetVersionUUID() == before);
			});
			registerTest("VersionFilter", "Limit the history to the requested schema", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto xsd = f.active()->GetXSDUUID();
				f.calibrate();
				f.ensure(2);
				auto list = own(f.type->ListConfigurationVersionsForXSD(xsd));
				size_t count = 0;
				while (list->MoveNext()) {
					assertTrue(own(list->GetCurrent())->GetXSDUUID() == xsd);
					++count;
				}
				assertTrue(count == 2 && configurationCount(own(f.type->ListAllConfigurationVersions())) > count);
			});
			registerTest("VersionSnapshot", "Keep an open history iterator independent of subsequent commits", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto list = own(f.type->ListAllConfigurationVersions());
				f.calibrate();
				assertTrue(configurationCount(std::move(list)) == 1 && configurationCount(own(f.type->ListAllConfigurationVersions())) == 2);
			});
			registerTest("EmptyName", "Keep a rejected edit dirty without creating a new version", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetBoolParameter("Ready", true);
				expectSDKError(LIBMCENV_ERROR_INVALIDCONFIGURATIONVERSIONNAME, [&]() { own(edit->CommitAndActivate(f.operatorID, "  ")); });
				assertTrue(edit->HasChanges() && configurationCount(own(f.type->ListAllConfigurationVersions())) == 1);
			});
			registerTest("NameLimit", "Accept exactly 256 characters and reject longer names", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				expectSDKError(LIBMCENV_ERROR_INVALIDCONFIGURATIONVERSIONNAME, [&]() { own(edit->Commit(f.operatorID, std::string(257, 'x'))); });
				assertTrue(own(edit->Commit(f.operatorID, std::string(256, 'x')))->GetName().size() == 256);
			});
			registerTest("Rebase", "Continue editing the committed child without losing the parent link", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetIntegerParameter("Power", 120);
				auto one = own(edit->CommitAndActivate(f.operatorID, "One"));
				assertTrue(!edit->HasChanges() && edit->GetVersionUUID() == one->GetVersionUUID());
				edit->SetIntegerParameter("Power", 125);
				auto two = own(edit->CommitAndActivate(f.operatorID, "Two"));
				assertTrue(two->GetParentUUID() == one->GetVersionUUID() && f.edit()->GetIntegerParameter("Power", 0, 500) == 125);
			});
			registerTest("StaleCommit", "Do not overwrite a newer calibration from a stale document", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				auto fresh = f.calibrate();
				edit->SetIntegerParameter("Power", 999);
				expectSDKError(LIBMCENV_ERROR_CONFIGURATIONVERSIONCONFLICT, [&]() { own(edit->CommitAndActivate(f.operatorID, "Stale")); });
				assertTrue(f.active()->GetVersionUUID() == fresh->GetVersionUUID() && edit->HasChanges());
			});
			registerTest("SameSelection", "Selecting the active version twice leaves history unchanged", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto id = f.calibrate()->GetVersionUUID();
				f.type->SetActiveConfigurationVersion(id);
				assertTrue(configurationCount(own(f.type->ListAllConfigurationVersions())) == 2);
			});
		}
	};

	class CConfigurationValuesTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ConfigurationValues"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("MappedDefaults", "Generate a document from machine parameter defaults", mandatory, [this]() {
				CConfigurationFixture f;
				auto group = f.mapParameters();
				own(f.type->EnsureXSDVersionFromParameterDefaults(f.xsd, 1));
				auto edit = f.edit();
				assertTrue(edit->GetIntegerParameter("Power", 0, 500) == 200 && edit->GetDoubleParameter("Speed", 0, 2) == 0.5);
			});
			registerTest("MappedTypes", "Synchronize strings booleans and numeric settings together", mandatory, [this]() {
				CConfigurationFixture f;
				auto group = f.mapParameters();
				group->addNewStringParameter("gas", "Gas", "argon");
				group->addNewBoolParameter("ready", "Ready", false);
				group->setParameterConfigurationMapping("gas", f.schema, "Gas");
				group->setParameterConfigurationMapping("ready", f.schema, "Ready");
				own(f.type->EnsureXSDVersionFromParameterDefaults(f.xsd, 1));
				auto edit = f.edit();
				edit->SetStringParameter("Gas", "nitrogen");
				edit->SetBoolParameter("Ready", true);
				own(edit->CommitAndActivate(f.operatorID, "Gas"));
				assertTrue(f.type->SynchronizeParameters() == 4);
				assertTrue(f.state.GetStringParameter("laser", "gas") == "nitrogen" && f.state.GetBoolParameter("laser", "ready"));
			});
			registerTest("NoMapping", "Reject generating defaults with no parameter mappings", mandatory, [this]() {
				CConfigurationFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(f.type->EnsureXSDVersionFromParameterDefaults(f.xsd, 1)); });
				assertTrue(f.type->GetLatestXSDNumericVersion() == 0);
			});
			registerTest("DuplicateMapping", "Reject two parameters mapped to the same document path", mandatory, [this]() {
				CConfigurationFixture f;
				auto group = f.mapParameters();
				group->addNewIntParameter("extra", "Extra", 1);
				group->setParameterConfigurationMapping("extra", f.schema, "Power");
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(f.type->EnsureXSDVersionFromParameterDefaults(f.xsd, 1)); });
			});
			registerTest("ParentMapping", "Reject using a value as the parent of another parameter", mandatory, [this]() {
				CConfigurationFixture f;
				auto group = f.mapParameters();
				group->addNewIntParameter("extra", "Extra", 1);
				group->setParameterConfigurationMapping("extra", f.schema, "Power/Scale");
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(f.type->EnsureXSDVersionFromParameterDefaults(f.xsd, 1)); });
			});
			registerTest("ReadDefaults", "Default getters return stored values for existing paths", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				assertTrue(edit->GetIntegerParameterDef("Power", 0, 500, -1) == 200);
				assertTrue(edit->GetDoubleParameterDef("Speed", 0, 2, -1) == 0.5);
				assertTrue(edit->GetStringParameterDef("Power", "none") == "200");
			});
			registerTest("MissingDefaults", "Fallback values leave the working document untouched", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				assertTrue(edit->GetIntegerParameterDef("Ghost", 0, 20, 7) == 7 && edit->GetDoubleParameterDef("Ghost", 0, 10, 4.5) == 4.5);
				assertTrue(edit->GetBoolParameterDef("Ghost", true) && edit->GetStringParameterDef("Ghost", "abc") == "abc");
				assertTrue(!edit->HasParameter("Ghost") && !edit->HasChanges());
			});
			registerTest("MissingTypedValues", "Require an existing leaf for strict reads", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { edit->GetStringParameter("Unknown"); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { edit->GetIntegerParameter("Unknown", 0, 10); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { edit->GetDoubleParameter("Unknown", 0, 10); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { edit->GetBoolParameter("Unknown"); });
			});
			registerTest("EmptyPath", "Reject empty read and write paths without dirtying the copy", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { edit->HasParameter(""); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { edit->SetStringParameter("", "value"); });
				assertTrue(!edit->HasChanges());
			});
			registerTest("NestedValues", "Create nested paths and keep siblings independent", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetIntegerParameter("Scan/Start", 3);
				edit->SetIntegerParameter("Scan/Stop", 6);
				assertTrue(edit->HasParameter("Scan/Start") && edit->GetIntegerParameter("Scan/Stop", 0, 10) == 6);
				assertTrue(edit->GetIntegerParameter("Scan/Start", 0, 10) == 3 && !edit->HasParameter("Start"));
			});
			registerTest("StringEscaping", "Round-trip XML metacharacters and UTF-8 bytes", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				std::string value = "Ti & Al <test> \"grade\" \xc2\xb5m";
				edit->SetStringParameter("Material", value);
				own(edit->CommitAndActivate(f.operatorID, "Label"));
				assertTrue(f.edit()->GetStringParameter("Material") == value);
			});
			registerTest("IntegerBounds", "Accept both ends of a signed integer interval", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				for (int value : {-42, 42}) {
					edit->SetIntegerParameter("Offset", value);
					assertTrue(edit->GetIntegerParameter("Offset", -42, 42) == value);
				}
			});
			registerTest("IntegerRange", "Reject values on either side of the integer interval", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				expectError(LIBMCENV_ERROR_INTEGERVALUEATTRIBUTEOUTOFRANGE, [&]() { edit->GetIntegerParameter("Power", 201, 300); });
				expectError(LIBMCENV_ERROR_INTEGERVALUEATTRIBUTEOUTOFRANGE, [&]() { edit->GetIntegerParameter("Power", 0, 199); });
			});
			registerTest("InvalidInteger", "Reject nonnumeric integer text without returning a default", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetStringParameter("Power", "high");
				expectError(LIBMCENV_ERROR_INVALIDINTEGERVALUEATTRIBUTE, [&]() { edit->GetIntegerParameter("Power", 0, 500); });
			});
			registerTest("DoubleBounds", "Include the exact endpoints of a floating point range", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				for (double value : {-2.25, 4.75}) {
					edit->SetDoubleParameter("Offset", value);
					assertTrue(edit->GetDoubleParameter("Offset", -2.25, 4.75) == value);
				}
			});
			registerTest("DoubleRange", "Report upper and lower floating point range errors", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				expectError(LIBMCENV_ERROR_DOUBLEVALUEATTRIBUTEOUTOFRANGE, [&]() { edit->GetDoubleParameter("Speed", 0.6, 1); });
				expectError(LIBMCENV_ERROR_DOUBLEVALUEATTRIBUTEOUTOFRANGE, [&]() { edit->GetDoubleParameter("Speed", 0, 0.4); });
			});
			registerTest("InvalidDouble", "Reject invalid floating point text", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetStringParameter("Speed", "fast");
				expectError(LIBMCENV_ERROR_INVALIDDOUBLEVALUEATTRIBUTE, [&]() { edit->GetDoubleParameter("Speed", 0, 500); });
			});
			registerTest("BooleanRoundTrip", "Create update and reload a boolean leaf", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetBoolParameter("Ready", true);
				assertTrue(edit->GetBoolParameter("Ready"));
				edit->SetBoolParameter("Ready", false);
				own(edit->CommitAndActivate(f.operatorID, "Off"));
				assertTrue(!f.edit()->GetBoolParameterDef("Ready", true));
			});
			registerTest("BooleanText", "Accept numeric flags and case insensitive boolean strings", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetStringParameter("Flag", "1");
				assertTrue(edit->GetBoolParameter("Flag"));
				edit->SetStringParameter("Flag", " False ");
				assertTrue(!edit->GetBoolParameter("Flag"));
			});
			registerTest("InvalidBoolean", "Reject unrecognized boolean text", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetStringParameter("Ready", "maybe");
				expectError(LIBMCENV_ERROR_INVALIDINTEGERVALUEATTRIBUTE, [&]() { edit->GetBoolParameter("Ready"); });
			});
			registerTest("ReadIsolation", "Separate the working copy from the active document", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetDoubleParameter("Speed", 3.25);
				assertTrue(edit->HasChanges() && f.edit()->GetDoubleParameter("Speed", 0, 10) == 0.5);
			});
			registerTest("LargeInteger", "Preserve integer values above the exact range of a double", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				const int64_t value = 9007199254740993LL;
				edit->SetIntegerParameter("Counter", value);
				own(edit->CommitAndActivate(f.operatorID, "Counter"));
				assertTrue(f.edit()->GetIntegerParameter("Counter", 0, INT64_MAX) == value);
			});
			registerTest("ListOrder", "Persist UUID list order and detach the input list", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				auto list = own(f.state.CreateUUIDList());
				auto id = Utils::createUUID();
				list->Add(id);
				list->Add(f.operatorID);
				edit->SetUUIDList("Parts", list.get());
				list->Clear();
				own(edit->CommitAndActivate(f.operatorID, "Parts"));
				auto saved = own(f.edit()->GetUUIDList("Parts"));
				assertTrue(saved->GetCount() == 2 && saved->GetUUID(0) == id && saved->GetUUID(1) == f.operatorID);
			});
			registerTest("EmptyList", "Distinguish an empty UUID list from a missing one", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				auto list = own(f.state.CreateUUIDList());
				edit->SetUUIDList("Parts", list.get());
				assertTrue(edit->HasUUIDList("Parts") && own(edit->GetUUIDList("Parts"))->GetCount() == 0);
			});
			registerTest("ReplaceList", "Replace a UUID list without retaining stale elements", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				auto list = own(f.state.CreateUUIDList());
				list->Add(f.operatorID);
				edit->SetUUIDList("Parts", list.get());
				list->Clear();
				edit->SetUUIDList("Parts", list.get());
				assertTrue(!own(edit->GetUUIDList("Parts"))->Contains(f.operatorID));
			});
			registerTest("MissingList", "Reject a missing list and an invalid list object", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				assertTrue(!edit->HasUUIDList("Unknown"));
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(edit->GetUUIDList("Unknown")); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { edit->SetUUIDList("Parts", nullptr); });
			});
			registerTest("CurveValues", "Preserve calibration points and interpolation after committing", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetScalarFunction("Lens/Curve", f.curve().get());
				own(edit->CommitAndActivate(f.operatorID, "Lens"));
				auto curve = own(f.edit()->GetScalarFunction("Lens/Curve"));
				assertTrue(curve->GetPointCount() == 3 && curve->Evaluate(1.5) == 10);
			});
			registerTest("ReplaceCurve", "Updating a calibration curve replaces old points", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetScalarFunction("Curve", f.curve().get());
				const double x[] = {0, 1}, y[] = {2, 4};
				auto updated = own(f.state.CreateScalarFunction(2, x, 2, y));
				edit->SetScalarFunction("Curve", updated.get());
				auto curve = own(edit->GetScalarFunction("Curve"));
				assertTrue(curve->GetPointCount() == 2 && curve->Evaluate(0.5) == 3);
			});
			registerTest("MissingCurve", "Reject absent scalar functions and null objects", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				assertTrue(!edit->HasScalarFunction("Unknown"));
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(edit->GetScalarFunction("Unknown")); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { edit->SetScalarFunction("Curve", nullptr); });
			});
			registerTest("Synchronization", "Copy calibrated values to state parameters and track the source", mandatory, [this]() {
				CConfigurationFixture f;
				auto group = f.mapParameters();
				f.ensure();
				auto id = f.calibrate()->GetVersionUUID();
				assertTrue(f.type->SynchronizeParameters() == 2 && f.type->GetSynchronizedVersionUUID() == id);
				assertTrue(f.state.GetIntegerParameter("laser", "power") == 225 && std::abs(f.state.GetDoubleParameter("laser", "speed") - 0.8) < 1e-6);
			});
			registerTest("Resynchronize", "Reapply stored values after a runtime change", mandatory, [this]() {
				CConfigurationFixture f;
				auto group = f.mapParameters();
				f.ensure();
				f.type->SynchronizeParameters();
				f.state.SetIntegerParameter("laser", "power", 99);
				f.type->SynchronizeParameters();
				assertTrue(f.state.GetIntegerParameter("laser", "power") == 200);
			});
			registerTest("FactoryReset", "Restore mapped parameter defaults while preserving calibration history", mandatory, [this]() {
				CConfigurationFixture f;
				auto group = f.mapParameters();
				own(f.type->EnsureXSDVersionFromParameterDefaults(f.xsd, 1));
				auto old = f.calibrate();
				f.type->SynchronizeParameters();
				auto reset = own(f.type->ResetToParameterDefaults(f.operatorID, "Reset"));
				f.type->SynchronizeParameters();
				assertTrue(f.state.GetIntegerParameter("laser", "power") == 200 && f.active()->GetVersionUUID() == reset->GetVersionUUID());
				assertTrue(reset->GetParentUUID() == old->GetVersionUUID());
			});
			registerTest("UnregisteredReset", "Reject factory reset without a schema", mandatory, [this]() {
				CConfigurationFixture f;
				auto group = f.mapParameters();
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(f.type->ResetToParameterDefaults(f.operatorID, "Reset")); });
			});
		}
	};

	class CConfigurationMigrationTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ConfigurationMigration"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ScaleUnits", "Convert a calibrated speed from meters to millimeters per second", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(2);
				assertTrue(f.edit()->GetDoubleParameter("Speed", 0, 1000) == 800);
			});
			registerTest("AffineConversion", "Apply both scale and offset during a version change", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.type->AddLinearConversionMigrationStep(2, "Power", 2, -10);
				f.calibrate();
				f.ensure(2);
				assertTrue(f.edit()->GetDoubleParameter("Power", 0, 500) == 440);
			});
			registerTest("UnchangedValues", "Preserve values whose paths did not change", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(2);
				assertTrue(f.edit()->GetIntegerParameter("Power", 0, 500) == 225);
			});
			registerTest("NewDefaults", "Fill introduced fields from the new schema defaults", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(3);
				auto current = f.edit();
				assertTrue(current->GetIntegerParameter("Heat", 0, 500) == 150 && current->GetIntegerParameter("Flow", 0, 50) == 15);
			});
			registerTest("DirectUpgrade", "Apply both conversion and move when skipping schema two", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(3);
				auto current = f.edit();
				assertTrue(current->GetDoubleParameter("Scan/Velocity", 0, 1000) == 800 && !current->HasParameter("Speed"));
				assertTrue(f.type->GetRuntimeSchemaVersion() == 3 && !f.type->FindConfigurationVersionByUUID(Utils::createUUID()));
			});
			registerTest("StagedUpgrade", "Carry a second generation edit into the moved path", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(2);
				auto middle = f.edit();
				middle->SetDoubleParameter("Speed", 625);
				middle->SetIntegerParameter("Flow", 20);
				own(middle->CommitAndActivate(f.operatorID, "Tune"));
				f.ensure(3);
				auto current = f.edit();
				assertTrue(current->GetDoubleParameter("Scan/Velocity", 0, 1000) == 625 && current->GetIntegerParameter("Flow", 0, 50) == 20);
			});
			registerTest("OrderByVersion", "Execute migration steps in schema order across registration order", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.type->AddMoveMigrationStep(3, "Speed", "Scan/Velocity");
				f.type->AddLinearConversionMigrationStep(2, "Speed", 1000, 0);
				f.calibrate();
				f.ensure(3);
				assertTrue(f.edit()->GetDoubleParameter("Scan/Velocity", 0, 1000) == 800);
			});
			registerTest("RepeatRules", "Registering an identical migration twice does not double scale", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.migrations();
				f.ensure(2);
				assertTrue(f.edit()->GetDoubleParameter("Speed", 0, 1000) == 800);
			});
			registerTest("FutureRule", "Ignore conversion steps intended for a later version", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.type->AddLinearConversionMigrationStep(3, "Power", 10, 0);
				f.calibrate();
				f.ensure(2);
				assertTrue(f.edit()->GetIntegerParameter("Power", 0, 500) == 225);
			});
			registerTest("NoSource", "A move from a missing path leaves the target default intact", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.type->AddMoveMigrationStep(2, "OldFlow", "Flow");
				f.calibrate();
				f.ensure(2);
				assertTrue(f.edit()->GetIntegerParameter("Flow", 0, 50) == 15);
			});
			registerTest("RemovedField", "Do not resurrect a removed parameter in the new schema", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				edit->SetStringParameter("Retired", "legacy");
				own(edit->CommitAndActivate(f.operatorID, "Legacy"));
				f.ensure(2);
				assertTrue(!f.edit()->HasParameter("Retired"));
			});
			registerTest("DefaultUpgrade", "An unedited installation opens the new default without migration noise", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.ensure(2);
				assertTrue(f.edit()->GetDoubleParameter("Speed", 0, 1000) == 500);
				assertTrue(configurationCount(own(f.type->ListAllConfigurationVersions())) == 2);
			});
			registerTest("Lineage", "Retain the source parent and target schema on the migrated child", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(2);
				auto migrated = f.active();
				assertTrue(migrated->GetParentUUID() == original->GetVersionUUID() && migrated->GetSchemaVersion() == 2);
				assertTrue(migrated->GetXSDUUID() == own(f.type->FindXSDByNumericVersion(2))->GetUUID());
			});
			registerTest("ImmutableHistory", "Read original settings and units after migration", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				auto before = original->GetConfigurationXMLString();
				f.ensure(3);
				auto old = own(f.type->FindConfigurationVersionByUUID(original->GetVersionUUID()));
				assertTrue(old->GetConfigurationXMLString() == before && old->GetSchemaVersion() == 1);
			});
			registerTest("RepeatedUpgrade", "Reopening the same schema creates no extra versions or conversions", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(3);
				auto id = f.active()->GetVersionUUID();
				auto count = configurationCount(own(f.type->ListAllConfigurationVersions()));
				f.ensure(3);
				assertTrue(f.active()->GetVersionUUID() == id && configurationCount(own(f.type->ListAllConfigurationVersions())) == count);
				assertTrue(f.edit()->GetDoubleParameter("Scan/Velocity", 0, 1000) == 800);
			});
			registerTest("OldEditor", "Prevent an old schema working copy from activating after upgrade", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				f.ensure(2);
				auto id = f.active()->GetVersionUUID();
				expectSDKError(LIBMCENV_ERROR_CONFIGURATIONSCHEMAMISMATCH, [&]() { own(edit->CommitAndActivate(f.operatorID, "Late")); });
				assertTrue(f.active()->GetVersionUUID() == id);
			});
			registerTest("RestoreSameSchema", "Create a new head linked to both the source and previous head", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto initial = f.active();
				auto edited = f.calibrate();
				auto restored = own(f.type->RestoreVersion(initial->GetVersionUUID(), f.operatorID));
				assertTrue(restored->GetRestoredFromUUID() == initial->GetVersionUUID() && restored->GetParentUUID() == edited->GetVersionUUID());
				assertTrue(restored->GetConfigurationXMLString() == initial->GetConfigurationXMLString() && f.active()->GetVersionUUID() == restored->GetVersionUUID());
			});
			registerTest("RestoreAcrossSchemas", "Convert historical values and retain newer fields on restore", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(3);
				auto current = f.edit();
				current->SetIntegerParameter("Heat", 175);
				current->SetDoubleParameter("Scan/Velocity", 400);
				own(current->CommitAndActivate(f.operatorID, "Retune"));
				auto restored = own(f.type->RestoreVersion(original->GetVersionUUID(), f.operatorID));
				assertTrue(restored->GetSchemaVersion() == 3 && restored->GetRestoredFromUUID() == original->GetVersionUUID());
				assertTrue(f.edit()->GetIntegerParameter("Heat", 0, 500) == 175 && f.edit()->GetDoubleParameter("Scan/Velocity", 0, 1000) == 800);
			});
			registerTest("ActivateOld", "Promote a historical selection to a new version on the runtime schema", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(2);
				f.type->SetActiveConfigurationVersion(original->GetVersionUUID());
				auto selected = f.active();
				assertTrue(selected->GetRestoredFromUUID() == original->GetVersionUUID() && selected->GetSchemaVersion() == 2);
			});
			registerTest("MissingRestore", "Reject a missing restore source and preserve the current version", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				expectSDKError(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, [&]() { own(f.type->RestoreVersion(Utils::createUUID(), f.operatorID)); });
				assertTrue(f.active()->GetVersionUUID() == original->GetVersionUUID());
			});
			registerTest("UnregisteredRestore", "Require a registered runtime schema for restoration", mandatory, [this]() {
				CConfigurationFixture f;
				auto xsd = own(f.type->RegisterNewXSD(f.xsd, 1));
				auto initial = own(f.type->CreateDefaultConfiguration(xsd->GetUUID(), f.xml(1), xsd->GetTimestamp()));
				expectSDKError(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREGISTERED, [&]() { own(f.type->RestoreVersion(initial->GetVersionUUID(), f.operatorID)); });
			});
			registerTest("Downgrade", "Open the most recent readable version under older software", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(3);
				f.ensure(1);
				assertTrue(f.active()->GetVersionUUID() == original->GetVersionUUID() && f.type->GetLatestXSDNumericVersion() == 3);
				assertTrue(std::abs(f.edit()->GetDoubleParameter("Speed", 0, 1) - 0.8) < 1e-6);
			});
			registerTest("NewerRestore", "Do not restore newer data under an older runtime schema", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(3);
				auto newer = f.active()->GetVersionUUID();
				f.ensure(1);
				expectSDKError(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREADABLE, [&]() { own(f.type->RestoreVersion(newer, f.operatorID)); });
				assertTrue(f.active()->GetVersionUUID() == original->GetVersionUUID());
			});
			registerTest("OldSoftwareEdit", "Merge only legacy values differing from their defaults after an edit on older software", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				auto original = f.calibrate();
				f.ensure(3);
				auto modern = f.edit();
				modern->SetIntegerParameter("Heat", 177);
				modern->SetDoubleParameter("Scan/Velocity", 620);
				own(modern->CommitAndActivate(f.operatorID, "Modern"));
				f.ensure(1);
				auto legacy = f.edit();
				legacy->SetIntegerParameter("Power", 202);
				own(legacy->CommitAndActivate(f.operatorID, "Legacy"));
				f.ensure(3);
				auto result = f.edit();
				assertTrue(result->GetIntegerParameter("Power", 0, 500) == 202 && result->GetIntegerParameter("Heat", 0, 500) == 177);
				assertTrue(result->GetDoubleParameter("Scan/Velocity", 0, 1000) == 800);
			});
			registerTest("LegacyDefaults", "Merge only changed legacy leaves after an edit on older software", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				f.migrations();
				f.ensure(3);
				auto modern = f.edit();
				modern->SetIntegerParameter("Heat", 177);
				modern->SetDoubleParameter("Scan/Velocity", 620);
				own(modern->CommitAndActivate(f.operatorID, "Modern"));
				f.ensure(1);
				auto legacy = f.edit();
				legacy->SetIntegerParameter("Power", 202);
				own(legacy->CommitAndActivate(f.operatorID, "Legacy"));
				f.ensure(3);
				auto result = f.edit();
				assertTrue(result->GetIntegerParameter("Power", 0, 500) == 202 && result->GetIntegerParameter("Heat", 0, 500) == 177);
				assertTrue(result->GetDoubleParameter("Scan/Velocity", 0, 1000) == 620);
			});
			registerTest("InvalidInitialCharacter", "Reject a path beginning with a digit but allow suffix punctuation", mandatory, [this]() {
				CConfigurationFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.type->AddMoveMigrationStep(2, "1speed", "Speed"); });
				f.type->AddMoveMigrationStep(2, "old-speed.1", "Scan/_speed");
				f.ensure();
				assertTrue(f.type->GetRuntimeSchemaVersion() == 1);
			});
			registerTest("InvalidMove", "Reject malformed path segments before registering a move", mandatory, [this]() {
				CConfigurationFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.type->AddMoveMigrationStep(2, "Speed", "Scan//Speed"); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.type->AddMoveMigrationStep(2, "Invalid Path", "Speed"); });
			});
			registerTest("InvalidConversion", "Reject conversion with an invalid XML path", mandatory, [this]() {
				CConfigurationFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.type->AddLinearConversionMigrationStep(2, "Invalid Path", 2, 0); });
			});
			registerTest("InvalidTarget", "Require migration target schemas after the first version", mandatory, [this]() {
				CConfigurationFixture f;
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { f.type->AddMoveMigrationStep(1, "Speed", "Velocity"); });
			});
			registerTest("MappedUpgrade", "Synchronize converted values after migrating to parameter defaults", mandatory, [this]() {
				CConfigurationFixture f;
				auto group = f.mapParameters();
				f.ensure();
				f.migrations();
				f.calibrate();
				own(f.type->EnsureXSDVersionFromParameterDefaults(f.xsd, 2));
				f.type->SynchronizeParameters();
				assertTrue(f.state.GetDoubleParameter("laser", "speed") == 800 && f.state.GetIntegerParameter("laser", "power") == 225);
			});
			registerTest("InvalidLegacyValue", "Reset invalid migrated content without losing valid calibration", mandatory, [this]() {
				CConfigurationFixture f;
				auto group = f.mapParameters();
				f.ensure();
				auto edit = f.edit();
				edit->SetStringParameter("Power", "invalid");
				edit->SetDoubleParameter("Speed", 0.75);
				own(edit->CommitAndActivate(f.operatorID, "Legacy"));
				own(f.type->EnsureXSDVersionFromParameterDefaults(f.xsd, 2));
				f.type->SynchronizeParameters();
				assertTrue(f.state.GetIntegerParameter("laser", "power") == 200 && f.state.GetDoubleParameter("laser", "speed") == 0.75);
			});
			registerTest("MappingMismatch", "Reject synchronization if a required mapped path is absent", mandatory, [this]() {
				CConfigurationFixture f;
				f.mapParameters("Scan/Velocity");
				f.ensure();
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.type->SynchronizeParameters(); });
			});
		}
	};

	class CConfigurationAssetsTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ConfigurationAssets"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("AssetIterator", "Count rewind and independently clone Asset snapshots", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				f.asset(Bytes{1, 2, 3});
				auto list = own(f.type->ListAssets("correction"));
				assertTrue(list->Count() == 2 && list->MoveNext());
				auto first = own(list->GetCurrent())->GetUUID();
				assertTrue(list->MoveNext() && own(list->GetCurrent())->GetUUID() != first);
				auto copy = own(list->Clone());
				auto typed = dynamic_cast<LibMCEnv::Impl::IMachineConfigurationAssetIterator*>(copy.get());
				assertTrue(typed && typed->Count() == 2 && typed->MoveNext() && own(typed->GetCurrent())->GetUUID() == first);
				assertTrue(list->MovePrevious() && own(list->GetCurrent())->GetUUID() == first && !list->MovePrevious());
				assertTrue(typed->MoveNext() && !typed->MoveNext() && list->MoveNext());
			});
			registerTest("Identity", "Keep the owning type operator and import origin", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				assertTrue(asset->GetTypeUUID() == f.type->GetUUID() && asset->GetUserUUID() == f.operatorID);
				assertTrue(asset->GetOrigin() == "import" && !asset->GetTimestamp().empty());
			});
			registerTest("FileMetadata", "Preserve asset class filename MIME type and payload length", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				assertTrue(asset->GetFileName() == "lens.ct5" && asset->GetMimeType() == "application/octet-stream");
				assertTrue(asset->GetAssetClass() == "correction" && asset->GetSize() == f.payload().size());
			});
			registerTest("Digest", "Link the recorded SHA-256 to the stored stream and input bytes", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				auto data = f.payload();
				assertTrue(asset->GetSHA256() == Utils::calculateSHA256FromData(data.data(), data.size()));
				assertTrue(f.storage->RetrieveStream(asset->GetStreamUUID())->GetSHA2() == asset->GetSHA256());
			});
			registerTest("ReadBuffer", "Report exact buffer requirements and read embedded zeros", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				uint64_t needed = 0;
				asset->ReadData(0, &needed, nullptr);
				assertTrue(needed == f.payload().size());
				Bytes bytes(needed);
				asset->ReadData(needed, nullptr, bytes.data());
				assertTrue(bytes == f.payload());
			});
			registerTest("SmallBuffer", "Leave a short destination untouched and return the required size", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				uint8_t sentinel = 42;
				uint64_t needed = 0;
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { asset->ReadData(1, &needed, &sentinel); });
				assertTrue(sentinel == 42 && needed == f.payload().size());
			});
			registerTest("EmptyData", "Reject empty content without creating a stored asset", mandatory, [this]() {
				CConfigurationFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.asset(Bytes{}); });
				assertTrue(own(f.type->ListAssets(""))->Count() == 0);
			});
			registerTest("InvalidClass", "Reject malformed asset class identifiers", mandatory, [this]() {
				CConfigurationFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.asset(f.payload(), "bad class"); });
			});
			registerTest("DefaultMime", "Use binary content type when the caller provides none", mandatory, [this]() {
				CConfigurationFixture f;
				auto data = f.payload();
				auto item = own(f.type->ImportAssetFromBuffer("lens", "a.ct5", "", data.size(), data.data(), f.operatorID));
				assertTrue(item->GetMimeType() == "application/octet-stream");
			});
			registerTest("Deduplicate", "Reuse the same asset and stream on repeated import", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				auto again = f.asset();
				assertTrue(again->GetUUID() == asset->GetUUID() && again->GetStreamUUID() == asset->GetStreamUUID());
				assertTrue(own(f.type->ListAssets("correction"))->Count() == 1);
			});
			registerTest("ConflictingClass", "Reject reuse of identical bytes under a different class", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETMISMATCH, [&]() { f.asset(f.payload(), "mask"); });
				assertTrue(own(f.type->ListAssets("mask"))->Count() == 0);
			});
			registerTest("FilterClass", "Distinguish a class filter from the complete inventory", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				auto mask = f.asset(Bytes{2, 3}, "mask");
				auto list = own(f.type->ListAssets("mask"));
				assertTrue(list->Count() == 1 && list->MoveNext() && own(list->GetCurrent())->GetUUID() == mask->GetUUID());
				assertTrue(own(f.type->ListAssets(""))->Count() == 2);
			});
			registerTest("Lookup", "Return the asset by UUID and isolate it from other types", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				auto other = own(f.handler->RegisterMachineConfigurationType("com.autodesk.other", "Other"));
				assertTrue(own(f.type->FindAssetByUUID(asset->GetUUID()))->GetStreamUUID() == asset->GetStreamUUID());
				assertTrue(!other->FindAssetByUUID(asset->GetUUID()) && !f.type->FindAssetByUUID(Utils::createUUID()));
			});
			registerTest("FromStream", "Import the name and contents of an existing storage stream", mandatory, [this]() {
				CConfigurationFixture f;
				auto id = Utils::createUUID();
				f.storage->StoreNewStream(id, "raw.bin", "application/octet-stream", f.payload(), f.operatorID, 1700000000000000ULL);
				auto item = own(f.type->ImportAssetFromStream("lens", id, f.operatorID));
				assertTrue(item->GetOrigin() == "stream" && item->GetFileName() == "raw.bin");
				assertTrue(item->GetSHA256() == f.storage->RetrieveStream(id)->GetSHA2());
			});
			registerTest("FromResource", "Read a packaged asset and preserve resource provenance", mandatory, [this]() {
				CResourceConfiguration f;
				auto item = own(f.type->ImportAssetFromResource("layout", "laser"));
				assertTrue(item->GetOrigin() == "resource:laser" && item->GetSize() > 0);
				assertTrue(own(f.type->ImportAssetFromResource("layout", "laser"))->GetUUID() == item->GetUUID());
			});
			registerTest("AssignAsset", "Resolve a stored asset through a saved document", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				auto asset = f.asset();
				edit->SetAsset("Lens/File", asset->GetUUID());
				assertTrue(edit->HasAsset("Lens/File") && edit->HasChanges());
				own(edit->CommitAndActivate(f.operatorID, "Lens"));
				assertTrue(own(f.edit()->GetAsset("Lens/File"))->GetUUID() == asset->GetUUID());
			});
			registerTest("MissingAsset", "Reject missing and unassigned assets without changing the document", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				assertTrue(!edit->HasAsset("Lens"));
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(edit->GetAsset("Lens")); });
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTSET, [&]() { own(edit->GetAsset("Power")); });
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, [&]() { edit->SetAsset("Lens", Utils::createUUID()); });
				assertTrue(!edit->HasChanges());
			});
			registerTest("ClassMapping", "Validate an assigned asset against the runtime mapping", mandatory, [this]() {
				CConfigurationFixture f;
				auto group = f.mapParameters();
				group->addNewAssetParameter("lens", "Lens", std::make_shared<AMC::CAssetDefinition>("correction", ".ct5", 4, ""));
				group->setParameterConfigurationMapping("lens", f.schema, "Lens");
				f.ensure();
				auto item = f.asset(f.payload(), "mask");
				auto edit = f.edit();
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETMISMATCH, [&]() { edit->SetAsset("Lens", item->GetUUID()); });
				assertTrue(!edit->HasAsset("Lens"));
			});
			registerTest("ReferenceHistory", "Keep the old asset reference after replacing it in a later revision", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				auto a = f.asset();
				auto b = f.asset(Bytes{4, 5});
				edit->SetAsset("Lens", a->GetUUID());
				auto first = own(edit->CommitAndActivate(f.operatorID, "First"));
				edit->SetAsset("Lens", b->GetUUID());
				own(edit->CommitAndActivate(f.operatorID, "Second"));
				auto list = own(f.type->ListVersionsReferencingAsset(a->GetUUID()));
				assertTrue(list->Count() == 1 && list->MoveNext() && own(list->GetCurrent())->GetVersionUUID() == first->GetVersionUUID());
				assertTrue(own(f.edit()->GetAsset("Lens"))->GetUUID() == b->GetUUID());
			});
			registerTest("RestoredReference", "Record a new asset reference when restoring a version", mandatory, [this]() {
				CConfigurationFixture f;
				f.ensure();
				auto edit = f.edit();
				auto a = f.asset();
				edit->SetAsset("Lens", a->GetUUID());
				auto saved = own(edit->CommitAndActivate(f.operatorID, "Lens"));
				own(f.type->RestoreVersion(saved->GetVersionUUID(), f.operatorID));
				assertTrue(own(f.type->ListVersionsReferencingAsset(a->GetUUID()))->Count() == 2);
			});
			registerTest("WorkingFile", "Export a verified file using its original filename", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				f.system()->driverHandler()->setTempBasePath(f.database.path().string());
				auto dir = own(f.state.CreateWorkingDirectory());
				auto file = own(asset->WriteToWorkingDirectory(dir.get(), ""));
				assertTrue(file->CalculateSHA2() == asset->GetSHA256() && file->GetSize() == asset->GetSize());
				assertTrue(std::filesystem::path(file->GetAbsoluteFileName()).filename() == "lens.ct5");
			});
			registerTest("RenameFile", "Read back all bytes of an explicitly named export", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				f.system()->driverHandler()->setTempBasePath(f.database.path().string());
				auto dir = own(f.state.CreateWorkingDirectory());
				auto file = own(asset->WriteToWorkingDirectory(dir.get(), "copy.ct5"));
				Bytes data(asset->GetSize());
				file->ReadContent(data.size(), nullptr, data.data());
				assertTrue(data == f.payload() && std::filesystem::path(file->GetAbsoluteFileName()).filename() == "copy.ct5");
			});
			registerTest("NoDirectory", "Reject export to a null working directory", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(asset->WriteToWorkingDirectory(nullptr, "copy.ct5")); });
			});
			registerTest("CorruptContent", "Do not deliver modified asset bytes to the caller", mandatory, [this]() {
				CConfigurationFixture f;
				auto asset = f.asset();
				auto path = f.database.path() / (asset->GetStreamUUID() + ".stream");
				std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
				file.put('X');
				file.close();
				assertTrue(file.good());
				Bytes data(asset->GetSize(), 42);
				expectSDKError(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETCHECKSUMMISMATCH, [&]() { asset->ReadData(data.size(), nullptr, data.data()); });
				assertTrue(data == Bytes(asset->GetSize(), 42));
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerConfigurationSDKTests()
{
	registerTestGroup(std::make_shared<CConfigurationSDKTests>());
	registerTestGroup(std::make_shared<CConfigurationValuesTests>());
	registerTestGroup(std::make_shared<CConfigurationMigrationTests>());
	registerTestGroup(std::make_shared<CConfigurationAssetsTests>());
}
