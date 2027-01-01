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

#include "amc_operationsequencehandler.hpp"

namespace AMCUnitTest {
	namespace {
		struct CRecipeFixture : CConfigurationFixture {
			static constexpr const char* material = "com.autodesk.unittest.material";
			static constexpr const char* sequence = R"(<operationsequence xmlns="http://schemas.autodesk.com/amc/operationsequence/2026/11" name="path"><operation type="travel"/></operationsequence>)";
			std::unique_ptr<LibMCEnv::Impl::ILibraryHandler> library = own(state.CreateLibraryHandler());
			std::unique_ptr<LibMCEnv::Impl::ILibraryKind> kind = own(library->RegisterKind(material, "Materials"));

			CRecipeFixture() { configure(); }
			explicit CRecipeFixture(CTemporaryDatabase& db, unsigned version = 1) : CConfigurationFixture(db) { configure(version); }

			void configure(unsigned version = 1)
			{
				auto group = parameters->addGroup("recipe", "Recipe");
				group->setJournal(nullptr, "main");
				group->addNewIntParameter("passes", "Passes", 1);
				group->addNewDoubleParameter("speed", "Speed", 0.1, 0.001);
				group->addNewStringParameter("gas", "Gas", "argon");
				group->addNewBoolParameter("purge", "Purge", false);
				group->setParameterConfigurationMapping("passes", material, "Passes");
				group->setParameterConfigurationMapping("speed", material, version == 1 ? "Speed" : "Velocity");
				group->setParameterConfigurationMapping("gas", material, "Gas");
				group->setParameterConfigurationMapping("purge", material, "Purge");
				mapParameters(version == 3 ? "Scan/Velocity" : "Speed");
				kind->AddLinearConversionMigrationStep(2, "Speed", 1000, 0);
				kind->AddMoveMigrationStep(2, "Speed", "Velocity");
				kind->EnsureXSDVersionFromParameterDefaults(xsd, version);
			}

			auto create(const std::string& name = "Steel")
			{
				return own(kind->CreateEntry(name, "Powder", "", operatorID));
			}

			auto tune(LibMCEnv::Impl::ILibraryEntry* entry)
			{
				auto edit = own(entry->CreateWorkingCopy());
				edit->SetDoubleParameter("Speed", 0.7);
				edit->SetIntegerParameter("Passes", 3);
				edit->SetStringParameter("Gas", "nitrogen");
				edit->SetBoolParameter("Purge", true);
				edit->SetCustomParameter("grade", "316L");
				return own(edit->Commit(operatorID, "Production"));
			}

			auto slot(bool required)
			{
				auto registry = system()->operationSequenceHandler()->createRegistry("cell");
				registry->registerState("move", {});
				registry->registerOperationType("travel", "move");
				kind->RegisterSlot("path", "cell", required, "");
				return registry;
			}

			rapidjson::Document snapshot()
			{
				rapidjson::Document doc;
				doc.Parse(library->CreateConfigurationSnapshot().c_str());
				if (doc.HasParseError() || !doc.IsObject())
					throw std::runtime_error("Invalid configuration snapshot");
				return doc;
			}
		};

		// The first installation owns no handles after construction. A second
		// fixture opens the same database with an independently registered schema.
		struct CInstallation {
			CTemporaryDatabase database;
			std::string typeID, configID, recipeID, versionID, assetID, snapshot;

			CInstallation()
			{
				CRecipeFixture first(database);
				first.ensure();
				typeID = first.type->GetUUID();
				auto asset = first.asset();
				assetID = asset->GetUUID();
				auto ids = own(first.state.CreateUUIDList());
				ids->Add(assetID);
				ids->Add(typeID);
				auto edit = first.edit();
				edit->SetAsset("Lens", assetID);
				edit->SetScalarFunction("Curve", first.curve().get());
				edit->SetUUIDList("CalibrationIDs", ids.get());
				edit->SetDoubleParameter("Speed", 0.8);
				edit->SetIntegerParameter("Power", 225);
				configID = own(edit->CommitAndActivate(first.operatorID, "Calibration"))->GetVersionUUID();
				first.type->SynchronizeParameters();
				auto entry = first.create();
				recipeID = entry->GetUUID();
				versionID = first.tune(entry.get())->GetUUID();
				first.kind->SelectEntry(recipeID);
				first.kind->LoadEntry(recipeID);
				snapshot = first.library->CreateConfigurationSnapshot();
			}
		};

		std::string replaceAttribute(std::string xml, const std::string& key, const std::string& value)
		{
			auto start = xml.find(key + "=\"");
			if (start == std::string::npos)
				throw std::runtime_error("Missing export attribute " + key);
			start += key.size() + 2;
			xml.replace(start, xml.find('"', start) - start, value);
			return xml;
		}
	}

	class CRecipeSDKTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "RecipeSDK"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("KindRegistration", "Expose material schema identity and stable registration", mandatory, [this]() {
				CRecipeFixture f;
				auto copy = own(f.library->RegisterKind(f.material, "Materials"));
				assertTrue(copy->GetUUID() == f.kind->GetUUID() && copy->GetName() == "Materials");
				assertTrue(f.kind->GetSchemaType() == f.material && f.kind->GetRuntimeSchemaVersion() == 1);
			});
			registerTest("KindIterator", "Enumerate both registered kinds through a cloned iterator", mandatory, [this]() {
				CRecipeFixture f;
				own(f.library->RegisterKind("com.autodesk.other", "Other"));
				auto list = own(f.library->ListKinds());
				auto clone = own(list->Clone());
				assertTrue(list->Count() == 2 && clone->Count() == 2 && list->MoveNext() && clone->MoveNext());
				assertTrue(!own(list->GetCurrent())->GetSchemaType().empty());
			});
			registerTest("NoSchema", "Require a registered schema before creating entries", mandatory, [this]() {
				CRecipeFixture f;
				auto kind = own(f.library->RegisterKind("com.autodesk.other", "Other"));
				expectSDKError(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREGISTERED, [&]() { own(kind->CreateEntry("Test", "", "", f.operatorID)); });
			});
			registerTest("SchemaZero", "Reject an invalid library schema without changing the registered version", mandatory, [this]() {
				CRecipeFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.kind->EnsureXSDVersion(f.xsd, 0, f.xml(1)); });
				assertTrue(f.kind->GetRuntimeSchemaVersion() == 1);
			});
			registerTest("GroupLifecycle", "Rename reorder and delete a group", mandatory, [this]() {
				CRecipeFixture f;
				auto id = f.kind->CreateGroup("First", 1);
				f.kind->UpdateGroup(id, "Metal", 5);
				auto groups = own(f.kind->ListGroups());
				assertTrue(groups->Count() == 1 && groups->MoveNext());
				auto group = own(groups->GetCurrent());
				assertTrue(group->GetUUID() == id && group->GetName() == "Metal" && group->GetSortOrder() == 5);
				f.kind->DeleteGroup(id);
				assertTrue(own(f.kind->ListGroups())->Count() == 0);
			});
			registerTest("EntryMetadata", "Update entry metadata without changing recipe content", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto id = f.kind->CreateGroup("Metal", 2);
				auto v = entry->GetCurrentVersionUUID();
				entry->Update("Ti", "Test", id, false);
				auto stored = own(f.kind->FindEntry(entry->GetUUID()));
				assertTrue(stored->GetName() == "Ti" && stored->GetDescription() == "Test" && stored->GetGroupUUID() == id);
				assertTrue(stored->GetCurrentVersionUUID() == v && !stored->GetTimestamp().empty());
			});
			registerTest("Archive", "Filter archived entries and prevent their selection and load", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				entry->Update("Steel", "Powder", "", true);
				assertTrue(own(f.kind->ListEntries(false))->Count() == 0 && own(f.kind->ListEntries(true))->Count() == 1);
				expectSDKError(LIBMCENV_ERROR_LIBRARYENTRYARCHIVED, [&]() { f.kind->SelectEntry(entry->GetUUID()); });
				expectSDKError(LIBMCENV_ERROR_LIBRARYENTRYARCHIVED, [&]() { f.kind->LoadEntry(entry->GetUUID()); });
				assertTrue(!f.kind->IsEntryLoaded());
			});
			registerTest("MissingEntry", "Resolve absent entries and reject loading invalid IDs", mandatory, [this]() {
				CRecipeFixture f;
				assertTrue(!f.kind->FindEntry("invalid") && !f.kind->FindEntry(Utils::createUUID()));
				expectSDKError(LIBMCENV_ERROR_LIBRARYENTRYNOTFOUND, [&]() { f.kind->LoadEntry(Utils::createUUID()); });
			});
			registerTest("DefaultValues", "Seed typed recipe settings from mapped parameter defaults", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				assertTrue(edit->GetEntryUUID() == entry->GetUUID() && edit->GetSchemaVersion() == 1 && !edit->HasChanges());
				assertTrue(edit->GetIntegerParameter("Passes") == 1 && !edit->GetBoolParameter("Purge"));
				assertTrue(edit->GetStringParameter("Gas") == "argon" && std::abs(edit->GetDoubleParameter("Speed") - 0.1) < 1e-6);
			});
			registerTest("TypedEdits", "Read all four parameter types from a committed recipe", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto edit = own(entry->CreateWorkingCopy());
				assertTrue(edit->GetBaseVersionUUID() == version->GetUUID() && edit->GetIntegerParameter("Passes") == 3);
				assertTrue(edit->GetBoolParameter("Purge") && edit->GetStringParameter("Gas") == "nitrogen");
				assertTrue(std::abs(edit->GetDoubleParameter("Speed") - 0.7) < 1e-6);
			});
			registerTest("MissingParameter", "Reject writes to an unknown schema path", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				assertTrue(!edit->HasParameter("Other"));
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { edit->SetStringParameter("Other", "test"); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { edit->SetIntegerParameter("Other", 2); });
				assertTrue(!edit->HasChanges());
			});
			registerTest("Isolation", "Keep a draft local until committed", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				edit->SetStringParameter("Gas", "air");
				assertTrue(edit->HasChanges() && own(entry->CreateWorkingCopy())->GetStringParameter("Gas") == "argon");
			});
			registerTest("WorkingCopyRebase", "Continue editing the same copy after a successful commit", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				edit->SetIntegerParameter("Passes", 2);
				auto first = own(edit->Commit(f.operatorID, "First"));
				assertTrue(!edit->HasChanges() && edit->GetBaseVersionUUID() == first->GetUUID());
				edit->SetIntegerParameter("Passes", 4);
				assertTrue(own(edit->Commit(f.operatorID, "Next"))->GetParentUUID() == first->GetUUID());
			});
			registerTest("ConcurrentEdit", "Keep the successful editor's version on a stale commit", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				auto winner = f.tune(entry.get());
				edit->SetIntegerParameter("Passes", 8);
				expectSDKError(LIBMCENV_ERROR_CONFIGURATIONVERSIONCONFLICT, [&]() { own(edit->Commit(f.operatorID, "Stale")); });
				assertTrue(edit->HasChanges() && entry->GetCurrentVersionUUID() == winner->GetUUID());
			});
			registerTest("VersionMetadata", "Retrieve the author and version payload by ID", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto read = own(entry->FindVersion(version->GetUUID()));
				assertTrue(read->GetEntryUUID() == entry->GetUUID() && read->GetUserUUID() == f.operatorID && read->GetVersionNumber() == 2);
				assertTrue(read->GetSchemaVersion() == 1 && read->GetName() == "Production" && !read->GetTimestamp().empty());
				assertTrue(read->GetSettingsXML() == version->GetSettingsXML() && read->GetSequencesXML() == version->GetSequencesXML());
			});
			registerTest("VersionList", "Read both revisions through a typed history iterator", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto list = own(entry->ListVersions());
				assertTrue(list->Count() == 2 && list->MoveNext());
				auto first = own(list->GetCurrent())->GetUUID();
				assertTrue(list->MoveNext() && own(list->GetCurrent())->GetUUID() != first && !list->MoveNext());
			});
			registerTest("VersionNames", "Validate long names and generate a name for an unnamed revision", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				edit->SetIntegerParameter("Passes", 2);
				expectSDKError(LIBMCENV_ERROR_INVALIDCONFIGURATIONVERSIONNAME, [&]() { own(edit->Commit(f.operatorID, std::string(257, 'x'))); });
				assertTrue(!own(edit->Commit(f.operatorID, ""))->GetName().empty());
			});
			registerTest("Restore", "Restore a previous recipe as a child of the current head", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto restored = own(entry->RestoreVersion(version->GetParentUUID(), f.operatorID));
				assertTrue(restored->GetParentUUID() == version->GetUUID() && restored->GetRestoredFromUUID() == version->GetParentUUID());
				assertTrue(own(entry->CreateWorkingCopy())->GetIntegerParameter("Passes") == 1 && restored->GetVersionNumber() == 3);
			});
			registerTest("ForeignHistory", "Reject a version belonging to a different entry", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto other = f.create("Other");
				assertTrue(!other->FindVersion(version->GetUUID()));
				expectSDKError(LIBMCENV_ERROR_LIBRARYENTRYVERSIONNOTFOUND, [&]() { own(other->RestoreVersion(version->GetUUID(), f.operatorID)); });
				expectSDKError(LIBMCENV_ERROR_LIBRARYENTRYVERSIONNOTFOUND, [&]() { f.kind->LoadEntryVersion(other->GetUUID(), version->GetUUID()); });
			});
			registerTest("Duplicate", "Editing a duplicate does not mutate the source", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto copy = own(f.kind->DuplicateEntry(entry->GetUUID(), "Copy", f.operatorID));
				auto edit = own(copy->CreateWorkingCopy());
				assertTrue(edit->GetIntegerParameter("Passes") == 3 && edit->GetCustomParameter("grade") == "316L");
				edit->SetIntegerParameter("Passes", 6);
				own(edit->Commit(f.operatorID, "Duplicate"));
				assertTrue(own(entry->CreateWorkingCopy())->GetIntegerParameter("Passes") == 3);
			});
			registerTest("CustomFields", "List update and remove recipe custom values", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				edit->SetCustomParameter("vendor", "A");
				edit->SetCustomParameter("vendor", "B");
				assertTrue(edit->GetCustomParameterCount() == 1 && edit->GetCustomParameterName(0) == "vendor");
				assertTrue(edit->GetCustomParameter("vendor") == "B");
				edit->RemoveCustomParameter("vendor");
				assertTrue(!edit->HasCustomParameter("vendor") && edit->GetCustomParameterCount() == 0);
			});
			registerTest("CustomErrors", "Reject invalid custom names offsets and absent keys", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				expectSDKError(LIBMCENV_ERROR_INVALIDLIBRARYPARAMETERNAME, [&]() { edit->SetCustomParameter("bad key", "A"); });
				expectSDKError(LIBMCENV_ERROR_INVALIDLIBRARYPARAMETERNAME, [&]() { edit->GetCustomParameter("missing"); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { edit->GetCustomParameterName(0); });
			});
			registerTest("EmptySelection", "Keep a new library unloaded until an entry is selected", mandatory, [this]() {
				CRecipeFixture f;
				assertTrue(!f.kind->LoadSelectedEntry() && !f.kind->IsEntryLoaded());
				expectSDKError(LIBMCENV_ERROR_LIBRARYNOENTRYLOADED, [&]() { f.kind->GetLoadedEntryUUID(); });
				expectSDKError(LIBMCENV_ERROR_LIBRARYNOENTRYLOADED, [&]() { f.kind->GetLoadedVersionUUID(); });
			});
			registerTest("SelectLoad", "Separate selected and loaded entry identity", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				f.kind->SelectEntry(entry->GetUUID());
				assertTrue(!f.kind->IsEntryLoaded() && f.kind->LoadSelectedEntry());
				assertTrue(f.kind->GetLoadedEntryUUID() == entry->GetUUID() && f.kind->GetLoadedVersionUUID() == version->GetUUID());
			});
			registerTest("StateBinding", "Load calibrated typed values into machine parameters", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				f.kind->LoadEntry(entry->GetUUID());
				assertTrue(f.state.GetIntegerParameter("recipe", "passes") == 3 && f.state.GetBoolParameter("recipe", "purge"));
				assertTrue(f.state.GetStringParameter("recipe", "gas") == "nitrogen" && std::abs(f.state.GetDoubleParameter("recipe", "speed") - 0.7) < 1e-6);
			});
			registerTest("HistoricalLoad", "Load a pinned version without rewriting the entry head", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				f.kind->LoadEntryVersion(entry->GetUUID(), version->GetParentUUID());
				assertTrue(f.kind->GetLoadedVersionUUID() == version->GetParentUUID() && f.state.GetIntegerParameter("recipe", "passes") == 1);
				assertTrue(entry->GetCurrentVersionUUID() == version->GetUUID());
			});
			registerTest("Unload", "Unloading clears runtime identity and keeps the selected entry", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				f.kind->SelectEntry(entry->GetUUID());
				f.kind->LoadSelectedEntry();
				f.kind->UnloadEntry();
				assertTrue(!f.kind->IsEntryLoaded() && f.kind->GetSelectedEntryUUID() == entry->GetUUID());
			});
			registerTest("SwitchSelection", "A new selection does not silently replace the running recipe", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				f.kind->LoadEntry(entry->GetUUID());
				auto other = f.create("Other");
				f.kind->SelectEntry(other->GetUUID());
				assertTrue(f.kind->GetLoadedEntryUUID() == entry->GetUUID() && f.state.GetIntegerParameter("recipe", "passes") == 3);
				assertTrue(f.kind->LoadSelectedEntry() && f.state.GetIntegerParameter("recipe", "passes") == 1);
			});
			registerTest("SlotCatalog", "Look up registered operation sequence slots and reject invalid indices", mandatory, [this]() {
				CRecipeFixture f;
				auto registry = f.slot(true);
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				assertTrue(f.kind->GetSlotCount() == 1 && f.kind->GetSlotName(0) == "path" && f.kind->GetSlotStateMachine("path") == "cell");
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.kind->GetSlotName(1); });
				expectSDKError(LIBMCENV_ERROR_LIBRARYSLOTNOTFOUND, [&]() { f.kind->GetSlotStateMachine("missing"); });
			});
			registerTest("BadSlot", "Reject invalid slot and state machine names", mandatory, [this]() {
				CRecipeFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.kind->RegisterSlot("bad name", "cell", false, ""); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.kind->RegisterSlot("path", "bad name", false, ""); });
				assertTrue(f.kind->GetSlotCount() == 0);
			});
			registerTest("MissingSequence", "Keep machine parameters unchanged if a required slot is empty", mandatory, [this]() {
				CRecipeFixture f;
				auto registry = f.slot(true);
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				edit->SetIntegerParameter("Passes", 4);
				own(edit->Commit(f.operatorID, "Missing"));
				expectSDKError(LIBMCENV_ERROR_LIBRARYSLOTNOTFOUND, [&]() { f.kind->LoadEntry(entry->GetUUID()); });
				assertTrue(!f.kind->IsEntryLoaded() && f.state.GetIntegerParameter("recipe", "passes") == 1);
			});
			registerTest("OptionalSlot", "Allow an absent optional sequence", mandatory, [this]() {
				CRecipeFixture f;
				auto registry = f.slot(false);
				auto entry = f.create();
				f.kind->LoadEntry(entry->GetUUID());
				assertTrue(f.kind->IsEntryLoaded() && !registry->isSequencePinned("path"));
			});
			registerTest("InvalidSequence", "Reject an invalid operation sequence before editing the slot", mandatory, [this]() {
				CRecipeFixture f;
				auto registry = f.slot(true);
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				expectSDKError(LIBMCENV_ERROR_LIBRARYSLOTNOTFOUND, [&]() { edit->SetSlotSequenceXML("missing", f.sequence); });
				expectSDKError(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, [&]() { edit->SetSlotSequenceXML("path", "<invalid/>"); });
				assertTrue(!edit->HasSlotSequence("path") && !edit->HasChanges());
			});
			registerTest("PinSequence", "Load a validated operation and expose its custom values", mandatory, [this]() {
				CRecipeFixture f;
				auto registry = f.slot(true);
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				edit->SetSlotSequenceXML("path", f.sequence);
				edit->SetCustomParameter("grade", "316L");
				own(edit->Commit(f.operatorID, "Path"));
				f.kind->LoadEntry(entry->GetUUID());
				std::string value;
				assertTrue(registry->isSequencePinned("path") && registry->getCustomValue("grade", value) && value == "316L");
				assertTrue(own(entry->CreateWorkingCopy())->GetSlotSequenceXML("path").find("travel") != std::string::npos);
			});
			registerTest("ReleaseSequence", "Clear pinned operations and custom values on unload", mandatory, [this]() {
				CRecipeFixture f;
				auto registry = f.slot(true);
				auto entry = f.create();
				auto edit = own(entry->CreateWorkingCopy());
				edit->SetSlotSequenceXML("path", f.sequence);
				edit->SetCustomParameter("grade", "316L");
				own(edit->Commit(f.operatorID, "Path"));
				f.kind->LoadEntry(entry->GetUUID());
				f.kind->UnloadEntry();
				assertTrue(!registry->isSequencePinned("path") && !registry->hasCustomValue("grade"));
			});
			registerTest("PackageRoundTrip", "Transfer typed and custom settings between independent databases", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto package = entry->Export(version->GetUUID());
				CRecipeFixture target;
				auto imported = own(target.kind->ImportEntry(package, target.operatorID));
				assertTrue(imported->GetUUID() == entry->GetUUID() && imported->GetName() == entry->GetName());
				auto edit = own(imported->CreateWorkingCopy());
				assertTrue(edit->GetIntegerParameter("Passes") == 3 && edit->GetCustomParameter("grade") == "316L");
			});
			registerTest("PackageUpdate", "Reimport a historical package as a new child revision", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto package = entry->Export(version->GetParentUUID());
				auto imported = own(f.kind->ImportEntry(package, f.operatorID));
				auto head = own(imported->FindVersion(imported->GetCurrentVersionUUID()));
				assertTrue(head->GetParentUUID() == version->GetUUID() && own(imported->CreateWorkingCopy())->GetIntegerParameter("Passes") == 1);
			});
			registerTest("WrongPackage", "Reject a package of the wrong kind or with an invalid entry ID", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto package = entry->Export(version->GetUUID());
				expectSDKError(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, [&]() { own(f.kind->ImportEntry(replaceAttribute(package, "schematype", "other"), f.operatorID)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, [&]() { own(f.kind->ImportEntry(replaceAttribute(package, "entryuuid", "bad"), f.operatorID)); });
				assertTrue(entry->GetCurrentVersionUUID() == version->GetUUID());
			});
			registerTest("FuturePackage", "Reject import from a newer schema without creating a revision", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto package = entry->Export(version->GetUUID());
				expectSDKError(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREADABLE, [&]() { own(f.kind->ImportEntry(replaceAttribute(package, "schemaversion", "2"), f.operatorID)); });
				assertTrue(entry->GetCurrentVersionUUID() == version->GetUUID());
			});
			registerTest("PackageNumbers", "Reject malformed version numbers without accepting numeric prefixes", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto package = entry->Export(version->GetUUID());
				for (auto value : {"0", "-1", "1junk", "4294967297"}) {
					auto invalid = replaceAttribute(package, "schemaversion", value);
					expectSDKError(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, [&]() { own(f.kind->ImportEntry(invalid, f.operatorID)); });
				}
				expectSDKError(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, [&]() { own(f.kind->ImportEntry(replaceAttribute(package, "versionnumber", "1.5"), f.operatorID)); });
				assertTrue(entry->GetCurrentVersionUUID() == version->GetUUID());
			});
			registerTest("LibraryUpgrade", "Convert units and rename a setting during package migration", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto version = f.tune(entry.get());
				auto package = entry->Export(version->GetUUID());
				CTemporaryDatabase database;
				CRecipeFixture target(database, 2);
				auto migrated = own(target.kind->ImportEntry(package, target.operatorID));
				auto edit = own(migrated->CreateWorkingCopy());
				assertTrue(edit->GetSchemaVersion() == 2 && edit->GetDoubleParameter("Velocity") == 700 && !edit->HasParameter("Speed"));
			});
			registerTest("EmptySnapshot", "Keep unloaded entries out of the machine snapshot", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				f.kind->SelectEntry(entry->GetUUID());
				auto doc = f.snapshot();
				assertTrue(field(doc, "library", rapidjson::kArrayType).Empty() && !textField(doc, "timestamp").empty());
			});
			registerTest("LoadedSnapshot", "Record the loaded revision even after a new revision is committed", mandatory, [this]() {
				CRecipeFixture f;
				auto entry = f.create();
				auto initial = entry->GetCurrentVersionUUID();
				f.kind->LoadEntry(entry->GetUUID());
				f.tune(entry.get());
				auto doc = f.snapshot();
				auto& items = field(doc, "library", rapidjson::kArrayType);
				assertTrue(items.Size() == 1 && textField(items[0], "versionuuid") == initial);
				assertTrue(textField(items[0], "entryuuid") == entry->GetUUID() && numberField(items[0], "schemaversion") == 1);
			});
		}
	};

	class CConfigurationLifecycleTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ConfigurationLifecycle"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("SnapshotIdentity", "Capture exact calibration and loaded recipe revision IDs", mandatory, [this]() {
				CInstallation disk;
				rapidjson::Document doc;
				doc.Parse(disk.snapshot.c_str());
				assertTrue(doc.IsObject());
				auto& configs = field(doc, "configurations", rapidjson::kArrayType);
				auto& recipes = field(doc, "library", rapidjson::kArrayType);
				assertTrue(configs.Size() == 1 && textField(configs[0], "versionuuid") == disk.configID);
				assertTrue(recipes.Size() == 1 && textField(recipes[0], "versionuuid") == disk.versionID);
			});
			registerTest("ReopenCalibration", "Reopen the original type and synchronize exact calibrated values", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database);
				f.ensure();
				assertTrue(f.type->GetUUID() == disk.typeID && f.active()->GetVersionUUID() == disk.configID);
				assertTrue(f.type->SynchronizeParameters() == 2 && f.type->GetSynchronizedVersionUUID() == disk.configID);
				assertTrue(f.state.GetIntegerParameter("laser", "power") == 225 && std::abs(f.state.GetDoubleParameter("laser", "speed") - 0.8) < 1e-6);
			});
			registerTest("ReopenCurve", "Restore a nonlinear calibration curve from the stored document", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database);
				f.ensure();
				auto curve = own(f.edit()->GetScalarFunction("Curve"));
				assertTrue(curve->GetPointCount() == 3 && curve->Evaluate(1.5) == 10);
			});
			registerTest("ReopenUUIDs", "Preserve the order of calibration identifiers across a restart", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database);
				f.ensure();
				auto ids = own(f.edit()->GetUUIDList("CalibrationIDs"));
				assertTrue(ids->GetCount() == 2 && ids->GetUUID(0) == disk.assetID && ids->GetUUID(1) == disk.typeID);
			});
			registerTest("ReopenFile", "Resolve the recorded calibration file and verify its bytes", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database);
				f.ensure();
				auto lens = own(f.edit()->GetAsset("Lens"));
				Bytes data(lens->GetSize());
				lens->ReadData(data.size(), nullptr, data.data());
				assertTrue(lens->GetUUID() == disk.assetID && data == f.payload());
			});
			registerTest("ReopenReferences", "Retain historical asset references across a schema change", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database, 3);
				f.migrations();
				f.ensure(3);
				auto refs = own(f.type->ListVersionsReferencingAsset(disk.assetID));
				assertTrue(refs->MoveNext() && own(refs->GetCurrent())->GetVersionUUID() == disk.configID);
				assertTrue(!f.edit()->HasAsset("Lens") && own(f.type->FindAssetByUUID(disk.assetID))->GetSize() == f.payload().size());
			});
			registerTest("ReopenSelection", "Retain the selected recipe while starting with no loaded state", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database);
				f.ensure();
				assertTrue(f.kind->GetSelectedEntryUUID() == disk.recipeID && !f.kind->IsEntryLoaded());
				assertTrue(f.kind->LoadSelectedEntry() && f.kind->GetLoadedVersionUUID() == disk.versionID);
				assertTrue(f.state.GetIntegerParameter("recipe", "passes") == 3);
			});
			registerTest("ReopenCustom", "Restore custom recipe parameters and version ancestry", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database);
				f.ensure();
				auto entry = own(f.kind->FindEntry(disk.recipeID));
				auto edit = own(entry->CreateWorkingCopy());
				assertTrue(edit->GetCustomParameter("grade") == "316L" && edit->GetBaseVersionUUID() == disk.versionID);
				assertTrue(own(entry->ListVersions())->Count() == 2);
			});
			registerTest("UpgradeBoth", "Migrate independent machine and recipe settings into one runtime", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database, 3);
				f.migrations();
				f.ensure(3);
				f.type->SynchronizeParameters();
				assertTrue(f.kind->LoadSelectedEntry());
				assertTrue(f.state.GetDoubleParameter("laser", "speed") == 800 && f.state.GetDoubleParameter("recipe", "speed") == 700);
				assertTrue(f.state.GetIntegerParameter("laser", "power") == 225 && f.state.GetIntegerParameter("recipe", "passes") == 3);
				assertTrue(f.edit()->GetIntegerParameter("Flow", 0, 100) == 15 && f.edit()->GetIntegerParameter("Heat", 0, 500) == 150);
			});
			registerTest("MigratedSnapshot", "Identify transient recipe migration and persisted machine migration separately", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database, 3);
				f.migrations();
				f.ensure(3);
				f.type->SynchronizeParameters();
				assertTrue(f.kind->LoadSelectedEntry());
				auto doc = f.snapshot();
				auto& recipes = field(doc, "library", rapidjson::kArrayType);
				auto& configs = field(doc, "configurations", rapidjson::kArrayType);
				assertTrue(configs.Size() == 1 && numberField(configs[0], "schemaversion") == 3);
				assertTrue(recipes.Size() == 1 && textField(recipes[0], "versionuuid") == disk.versionID);
				field(recipes[0], "migratedinmemory", rapidjson::kTrueType);
			});
			registerTest("TransientMigration", "Loading an older recipe must not create a persistent edit", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database, 3);
				f.migrations();
				f.ensure(3);
				auto entry = own(f.kind->FindEntry(disk.recipeID));
				auto before = own(entry->ListVersions())->Count();
				f.kind->LoadEntryVersion(disk.recipeID, disk.versionID);
				assertTrue(f.state.GetDoubleParameter("recipe", "speed") == 700 && own(entry->ListVersions())->Count() == before);
			});
			registerTest("PersistMigration", "Opening a working copy migrates once and keeps the original recipe revision", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database, 3);
				f.migrations();
				f.ensure(3);
				auto entry = own(f.kind->FindEntry(disk.recipeID));
				auto copy = own(entry->CreateWorkingCopy());
				assertTrue(copy->GetSchemaVersion() == 3 && copy->GetDoubleParameter("Velocity") == 700);
				assertTrue(own(entry->FindVersion(copy->GetBaseVersionUUID()))->GetParentUUID() == disk.versionID);
				assertTrue(own(entry->CreateWorkingCopy())->GetBaseVersionUUID() == copy->GetBaseVersionUUID());
			});
			registerTest("RestoreCalibration", "Restore old settings into the new schema without discarding its added values", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database, 3);
				f.migrations();
				f.ensure(3);
				auto edit = f.edit();
				edit->SetIntegerParameter("Power", 150);
				edit->SetIntegerParameter("Heat", 180);
				own(edit->CommitAndActivate(f.operatorID, "Tune"));
				auto restored = own(f.type->RestoreVersion(disk.configID, f.operatorID));
				f.type->SynchronizeParameters();
				assertTrue(restored->GetRestoredFromUUID() == disk.configID && f.state.GetIntegerParameter("laser", "power") == 225);
				assertTrue(f.state.GetDoubleParameter("laser", "speed") == 800 && f.edit()->GetIntegerParameter("Heat", 0, 500) == 180);
			});
			registerTest("RestoreRecipe", "Restore a historical recipe onto the currently registered schema", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database, 3);
				f.migrations();
				f.ensure(3);
				auto entry = own(f.kind->FindEntry(disk.recipeID));
				auto edit = own(entry->CreateWorkingCopy());
				edit->SetDoubleParameter("Velocity", 900);
				own(edit->Commit(f.operatorID, "Faster"));
				auto restored = own(entry->RestoreVersion(disk.versionID, f.operatorID));
				assertTrue(restored->GetSchemaVersion() == 3 && restored->GetRestoredFromUUID() == disk.versionID);
				assertTrue(f.kind->LoadSelectedEntry() && f.state.GetDoubleParameter("recipe", "speed") == 700);
			});
			registerTest("SecondRestart", "An already migrated installation does not reapply unit conversions", mandatory, [this]() {
				CInstallation disk;
				std::string head;
				{
					CRecipeFixture upgrade(disk.database, 3);
					upgrade.migrations();
					upgrade.ensure(3);
					head = upgrade.active()->GetVersionUUID();
					own(own(upgrade.kind->FindEntry(disk.recipeID))->CreateWorkingCopy());
				}
				CRecipeFixture f(disk.database, 3);
				f.migrations();
				f.ensure(3);
				f.type->SynchronizeParameters();
				assertTrue(head == f.active()->GetVersionUUID() && f.state.GetDoubleParameter("laser", "speed") == 800);
				assertTrue(f.kind->LoadSelectedEntry() && f.state.GetDoubleParameter("recipe", "speed") == 700);
			});
			registerTest("FailedLoad", "Keep the previous recipe and parameters after a required slot fails to load", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f(disk.database);
				f.ensure();
				assertTrue(f.kind->LoadSelectedEntry());
				f.slot(true);
				auto next = f.create("Other");
				expectSDKError(LIBMCENV_ERROR_LIBRARYSLOTNOTFOUND, [&]() { f.kind->LoadEntry(next->GetUUID()); });
				assertTrue(f.kind->GetLoadedVersionUUID() == disk.versionID && f.state.GetIntegerParameter("recipe", "passes") == 3);
			});
			registerTest("DatabaseIsolation", "Opening a new database must not inherit another installation's IDs", mandatory, [this]() {
				CInstallation disk;
				CRecipeFixture f;
				f.ensure();
				assertTrue(f.type->GetUUID() != disk.typeID && !f.type->FindAssetByUUID(disk.assetID));
				assertTrue(!f.kind->FindEntry(disk.recipeID) && !f.kind->LoadSelectedEntry());
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerRecipeSDKTests()
{
	registerTestGroup(std::make_shared<CRecipeSDKTests>());
	registerTestGroup(std::make_shared<CConfigurationLifecycleTests>());
}
