/*++

Copyright (C) 2026 Autodesk Inc.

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

#ifndef __AMCTEST_UNITTEST_LIBMCDATA_LIBRARY
#define __AMCTEST_UNITTEST_LIBMCDATA_LIBRARY

#include "amc_unittests.hpp"
#include "amc_unittests_libmcdata.hpp"
#include "common_utils.hpp"
#include "libmcdata_dynamic.hpp"

#include <functional>
#include <string>
#include <vector>

namespace AMCUnitTest {

	class CUnitTestGroup_LibMCData_Library : public CUnitTestGroup {
	public:
		std::string getTestGroupName() override {
			return "LibMCData_Library";
		}

		void registerTests() override {
			registerTest("KindsAndSchemas", "Create library kinds and register schema versions", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_Library::testKindsAndSchemas, this));
			registerTest("Groups", "Create, update and delete library groups", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_Library::testGroups, this));
			registerTest("EntriesAndSelection", "Create, update and select library entries", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_Library::testEntriesAndSelection, this));
			registerTest("VersionBranches", "Versions are numbered per entry and tracked per schema branch", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_Library::testVersionBranches, this));
			registerTest("BranchConflict", "A commit that does not build on the branch head is rejected", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_Library::testBranchConflict, this));
			registerTest("Release", "Released versions are tracked per branch", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_Library::testRelease, this));
		}

		void initializeTests() override {
		}

	private:

		struct SLibraryFixture {
			LibMCData::PWrapper m_pDataWrapper;
			LibMCData::PDataModel m_pDataModel;
			LibMCData::PLibraryKind m_pKind;
			LibMCData::PLibraryXSD m_pXSD1;
			LibMCData::PLibraryXSD m_pXSD2;
		};

		SLibraryFixture createFixture(const std::string& sSuffix)
		{
			SLibraryFixture fixture;

			std::string sRootPath = "temp";
			if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(sRootPath))
				AMCCommon::CUtils::createDirectoryOnDisk(sRootPath);

			std::string sBasePath = sRootPath + "/libmcdata_library_" + sSuffix + "_" + AMCCommon::CUtils::createUUID();
			if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(sBasePath))
				AMCCommon::CUtils::createDirectoryOnDisk(sBasePath);

			fixture.m_pDataWrapper = AMCUnitTest::loadLibMCDataInProcess();
			fixture.m_pDataModel = fixture.m_pDataWrapper->CreateDataModelInstance();
			fixture.m_pDataModel->InitialiseDatabase(sBasePath, LibMCData::eDataBaseType::SqLite, sBasePath + "/library.db");

			fixture.m_pKind = fixture.m_pDataModel->CreateLibraryKind("com.autodesk.unittest.material", "Materials");
			fixture.m_pXSD1 = fixture.m_pKind->RegisterXSD(getXSD(), 1, 1);
			fixture.m_pXSD2 = fixture.m_pKind->RegisterXSD(getXSD(), 2, 1);

			return fixture;
		}

		static std::string getXSD()
		{
			return R"(<?xml version="1.0" encoding="UTF-8"?>
<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema">
  <xs:element name="Configuration"/>
</xs:schema>)";
		}

		static std::string getSettings(const std::string& sValue)
		{
			return "<Configuration><Speed value=\"" + sValue + "\"/></Configuration>";
		}

		// Returns the error code of the LibMCData exception thrown by the function, or 0.
		static LibMCDataResult getErrorCode(std::function<void()> func)
		{
			try {
				func();
			}
			catch (LibMCData::ELibMCDataException& E) {
				return E.getErrorCode();
			}
			return 0;
		}

		void testKindsAndSchemas()
		{
			auto fixture = createFixture("kinds");
			auto pDataModel = fixture.m_pDataModel;

			auto pFound = pDataModel->FindLibraryKindBySchema("com.autodesk.unittest.material");
			assertAssigned(pFound.get(), "the kind is found by schema");
			assertTrue(pFound->GetUUID() == fixture.m_pKind->GetUUID(), "same kind");
			assertTrue(pFound->GetName() == "Materials", "kind name");
			assertTrue(pDataModel->FindLibraryKindBySchema("com.autodesk.unittest.unknown").get() == nullptr, "an unknown kind is not found");

			assertTrue(getErrorCode([&]() { pDataModel->CreateLibraryKind("com.autodesk.unittest.material", "Again"); }) == LIBMCDATA_ERROR_LIBRARYKINDALREADYEXISTS, "a kind exists only once");

			auto pXSD = fixture.m_pKind->FindXSDBySchemaVersion(2);
			assertAssigned(pXSD.get(), "the schema version is found");
			assertTrue(pXSD->GetUUID() == fixture.m_pXSD2->GetUUID(), "same schema");
			assertTrue((pXSD->GetSchemaVersion() == 2) && (pXSD->GetMinReaderVersion() == 1), "schema and min reader version");

			assertTrue(getErrorCode([&]() { fixture.m_pKind->RegisterXSD(getXSD(), 2, 1); }) == LIBMCDATA_ERROR_LIBRARYXSDALREADYEXISTS, "a schema version exists only once");
			assertTrue(getErrorCode([&]() { fixture.m_pKind->RegisterXSD(getXSD(), 3, 4); }) == LIBMCDATA_ERROR_INVALIDMINREADERVERSION, "the min reader version must not exceed the schema version");
			assertTrue(getErrorCode([&]() { fixture.m_pKind->RegisterXSD(getXSD(), 3, 0); }) == LIBMCDATA_ERROR_INVALIDMINREADERVERSION, "the min reader version must not be 0");
		}

		void testGroups()
		{
			auto fixture = createFixture("groups");
			auto pKind = fixture.m_pKind;

			auto pGroup = pKind->CreateGroup("Metals", 10);
			pKind->UpdateGroup(pGroup->GetUUID(), "Steels", 5);
			auto pFound = pKind->FindGroup(pGroup->GetUUID());
			assertAssigned(pFound.get(), "the group is found");
			assertTrue((pFound->GetName() == "Steels") && (pFound->GetSortOrder() == 5), "the group is updated");

			auto pEntry = pKind->CreateEntry("", "316L", "", pGroup->GetUUID(), "");
			assertTrue(getErrorCode([&]() { pKind->DeleteGroup(pGroup->GetUUID()); }) == LIBMCDATA_ERROR_LIBRARYGROUPNOTEMPTY, "a group with entries can not be deleted");

			pEntry->Update("316L", "", "", false);
			pKind->DeleteGroup(pGroup->GetUUID());
			assertTrue(pKind->FindGroup(pGroup->GetUUID()).get() == nullptr, "the empty group is deleted");
		}

		void testEntriesAndSelection()
		{
			auto fixture = createFixture("entries");
			auto pKind = fixture.m_pKind;
			std::string sUserUUID = AMCCommon::CUtils::createUUID();

			auto pEntry = pKind->CreateEntry("", "Ti64", "Titanium", "", sUserUUID);
			assertTrue(pEntry->GetName() == "Ti64", "entry name");
			assertTrue(pEntry->GetDescription() == "Titanium", "entry description");
			assertFalse(pEntry->IsArchived(), "a new entry is not archived");

			// An imported entry keeps its UUID, and exists only once.
			std::string sImportedUUID = AMCCommon::CUtils::createUUID();
			auto pImported = pKind->CreateEntry(sImportedUUID, "Imported", "", "", sUserUUID);
			assertTrue(pImported->GetUUID() == sImportedUUID, "the given UUID is kept");
			assertTrue(getErrorCode([&]() { pKind->CreateEntry(sImportedUUID, "Twice", "", "", sUserUUID); }) == LIBMCDATA_ERROR_LIBRARYENTRYALREADYEXISTS, "an entry exists only once");

			pEntry->Update("Ti-6Al-4V", "Grade 5", "", true);
			auto pFound = pKind->FindEntry(pEntry->GetUUID());
			assertAssigned(pFound.get(), "the entry is found");
			assertTrue(pFound->GetName() == "Ti-6Al-4V", "the name is updated");
			assertTrue(pFound->IsArchived(), "the entry is archived");

			uint32_t nCount = 0;
			auto pIterator = pKind->ListEntries();
			while (pIterator->MoveNext())
				nCount++;
			assertTrue(nCount == 2, "both entries are listed");

			assertTrue(pKind->GetSelectedEntryUUID().empty(), "nothing is selected at first");
			pKind->SetSelectedEntryUUID(pImported->GetUUID());
			assertTrue(fixture.m_pDataModel->FindLibraryKindBySchema("com.autodesk.unittest.material")->GetSelectedEntryUUID() == pImported->GetUUID(), "the selection is stored");
		}

		void testVersionBranches()
		{
			auto fixture = createFixture("branches");
			auto pEntry = fixture.m_pKind->CreateEntry("", "AlSi10Mg", "", "", "");
			std::string sXSD1 = fixture.m_pXSD1->GetUUID();
			std::string sXSD2 = fixture.m_pXSD2->GetUUID();

			auto pV1 = pEntry->CreateVersion(sXSD1, "", "", "", "Initial", getSettings("1"), "", "", false, true);
			auto pV2 = pEntry->CreateVersion(sXSD1, pV1->GetUUID(), "", "", "Faster", getSettings("2"), "<Sequences/>", "", false, true);
			assertTrue((pV1->GetVersionNumber() == 1) && (pV2->GetVersionNumber() == 2), "versions are numbered per entry");
			assertTrue(pV2->GetParentUUID() == pV1->GetUUID(), "the parent is stored");
			assertTrue(pV2->GetSequencesXML() == "<Sequences/>", "the sequences are stored");
			assertFalse(pV2->GetSHA256().empty(), "a content hash is stored");
			assertTrue(pEntry->GetBranchHeadUUID(1) == pV2->GetUUID(), "the head of branch 1 moves on");

			// Newer software elevates the head of branch 1 into its own branch.
			auto pElevated = pEntry->CreateVersion(sXSD2, "", "", pV2->GetUUID(), "Elevated", getSettings("2"), "", "", false, true);
			assertTrue(pElevated->GetSchemaVersion() == 2, "the version has the newer schema");
			assertTrue(pElevated->GetElevatedFromUUID() == pV2->GetUUID(), "the elevation source is stored");
			assertTrue(pElevated->GetVersionNumber() == 3, "numbering continues across branches");
			assertTrue(pEntry->GetBranchHeadUUID(2) == pElevated->GetUUID(), "branch 2 is started");
			assertTrue(pEntry->GetBranchHeadUUID(1) == pV2->GetUUID(), "branch 1 keeps its head");

			std::vector<LibMCData_uint32> schemaVersions;
			pEntry->ListBranchSchemaVersions(schemaVersions);
			assertTrue(schemaVersions.size() == 2, "two branches");

			// Restoring creates a new version on top of the head.
			auto pRestored = pEntry->CreateVersion(sXSD2, pElevated->GetUUID(), pV1->GetUUID(), "", "Restored", getSettings("1"), "", "", false, true);
			assertTrue(pRestored->GetRestoredFromUUID() == pV1->GetUUID(), "the restore source is stored");

			// A version that is not made the head leaves the branch unchanged; the head can be moved explicitly.
			auto pSide = pEntry->CreateVersion(sXSD2, pRestored->GetUUID(), "", "", "Side", getSettings("5"), "", "", false, false);
			assertTrue(pEntry->GetBranchHeadUUID(2) == pRestored->GetUUID(), "the head is unchanged");
			pEntry->SetBranchHead(2, pSide->GetUUID());
			assertTrue(pEntry->GetBranchHeadUUID(2) == pSide->GetUUID(), "the head is moved");
			assertTrue(getErrorCode([&]() { pEntry->SetBranchHead(1, pSide->GetUUID()); }) != 0, "a version can only head its own branch");

			assertTrue(getErrorCode([&]() { pEntry->CreateVersion(sXSD2, AMCCommon::CUtils::createUUID(), "", "", "Orphan", getSettings("0"), "", "", false, false); }) == LIBMCDATA_ERROR_LIBRARYENTRYVERSIONNOTFOUND, "the parent must belong to the entry");

			uint32_t nCount = 0;
			auto pIterator = pEntry->ListVersions();
			while (pIterator->MoveNext())
				nCount++;
			assertTrue(nCount == 5, "all versions are listed");
		}

		void testBranchConflict()
		{
			auto fixture = createFixture("conflict");
			auto pEntry = fixture.m_pKind->CreateEntry("", "CoCr", "", "", "");
			std::string sXSD1 = fixture.m_pXSD1->GetUUID();

			auto pV1 = pEntry->CreateVersion(sXSD1, "", "", "", "Initial", getSettings("1"), "", "", false, true);
			auto pV2 = pEntry->CreateVersion(sXSD1, pV1->GetUUID(), "", "", "Edit A", getSettings("2"), "", "", false, true);

			// A second editor still works on version 1.
			assertTrue(getErrorCode([&]() { pEntry->CreateVersion(sXSD1, pV1->GetUUID(), "", "", "Edit B", getSettings("3"), "", "", false, true); }) == LIBMCDATA_ERROR_LIBRARYBRANCHCONFLICT, "a lost update is rejected");
			assertTrue(pEntry->GetBranchHeadUUID(1) == pV2->GetUUID(), "the head is unchanged");
		}

		void testRelease()
		{
			auto fixture = createFixture("release");
			auto pEntry = fixture.m_pKind->CreateEntry("", "Inconel", "", "", "");
			std::string sXSD1 = fixture.m_pXSD1->GetUUID();

			auto pV1 = pEntry->CreateVersion(sXSD1, "", "", "", "Draft", getSettings("1"), "", "", false, true);
			assertFalse(pV1->IsReleased(), "a draft is not released");
			assertTrue(pEntry->GetReleasedVersionUUID(1).empty(), "nothing is released yet");

			pEntry->ReleaseVersion(pV1->GetUUID());
			assertTrue(pEntry->FindVersion(pV1->GetUUID())->IsReleased(), "the version is released");
			assertTrue(pEntry->GetReleasedVersionUUID(1) == pV1->GetUUID(), "the branch points to the released version");

			auto pV2 = pEntry->CreateVersion(sXSD1, pV1->GetUUID(), "", "", "Released directly", getSettings("2"), "", "", true, true);
			assertTrue(pV2->IsReleased(), "a version can be released on commit");
			assertTrue(pEntry->GetReleasedVersionUUID(1) == pV2->GetUUID(), "the newest release is tracked");
			assertTrue(pEntry->GetReleasedVersionUUID(2).empty(), "releases are per branch");
		}

	};

}

#endif // __AMCTEST_UNITTEST_LIBMCDATA_LIBRARY
