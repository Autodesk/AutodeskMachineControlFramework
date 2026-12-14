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

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS 'AS IS' AND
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


#ifndef __AMCTEST_UNITTEST_ENUMSUUIDLISTS
#define __AMCTEST_UNITTEST_ENUMSUUIDLISTS

#include "amc_unittests.hpp"
#include "amc_unittests_libmcdata.hpp"
#include "amc_enumdefinition.hpp"
#include "amc_uuidlist.hpp"
#include "amc_parametergroup.hpp"
#include "libmc_exceptiontypes.hpp"
#include "libmcdata_dynamic.hpp"
#include "common_utils.hpp"
#include "common_chrono.hpp"

#include <functional>


namespace AMCUnitTest {

	class CUnitTestGroup_EnumsAndUUIDLists : public CUnitTestGroup {
	public:

		std::string getTestGroupName() override {
			return "EnumsAndUUIDLists";
		}

		void registerTests() override {
			registerTest("EnumDefinitionRules", "Option keys, statuses, replacements and finalisation of an enumeration", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_EnumsAndUUIDLists::testEnumDefinitionRules, this));
			registerTest("EnumRetiredChains", "Retired options resolve through replacement chains, cycles are rejected", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_EnumsAndUUIDLists::testEnumRetiredChains, this));
			registerTest("EnumParameter", "Enum parameters accept active and deprecated keys only", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_EnumsAndUUIDLists::testEnumParameter, this));
			registerTest("UUIDListRules", "Normalisation, duplicates, nil UUID, ordering and limits of UUID lists", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_EnumsAndUUIDLists::testUUIDListRules, this));
			registerTest("UUIDListParameter", "UUID list parameters store the canonical list", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_EnumsAndUUIDLists::testUUIDListParameter, this));
			registerTest("PersistentLoadFallback", "Retired persistent keys are mapped, invalid persistent values fall back to the default", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_EnumsAndUUIDLists::testPersistentLoadFallback, this));
			registerTest("EnumerationRegistry", "The database remembers every option key that was ever declared", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_EnumsAndUUIDLists::testEnumerationRegistry, this));
		}

		void initializeTests() override {
		}

	private:

		const std::string m_sUUIDA = "3f2a6c1e-0b7d-4a8e-9c21-5d4e6f708192";
		const std::string m_sUUIDB = "7d1e2f30-4a5b-4c6d-8e9f-a0b1c2d3e4f5";
		const std::string m_sUUIDC = "00e1d2c3-b4a5-4697-8879-6a5b4c3d2e1f";

		// Data models and handlers must not outlive the wrapper.
		LibMCData::PWrapper m_pDataWrapper;

		void assertThrowsCode(std::function<void()> func, LibMCResult nExpectedCode, const std::string& sMessage)
		{
			bool bThrown = false;
			LibMCResult nCode = 0;
			try {
				func();
			}
			catch (ELibMCInterfaceException& E) {
				bThrown = true;
				nCode = E.getErrorCode();
			}
			assertTrue(bThrown, sMessage + ": expected an exception");
			assertTrue(nCode == nExpectedCode, sMessage + ": unexpected error code " + std::to_string(nCode));
		}

		void assertThrowsDataCode(std::function<void()> func, int64_t nExpectedCode, const std::string& sMessage)
		{
			bool bThrown = false;
			int64_t nCode = 0;
			try {
				func();
			}
			catch (LibMCData::ELibMCDataException& E) {
				bThrown = true;
				nCode = E.getErrorCode();
			}
			assertTrue(bThrown, sMessage + ": expected an exception");
			assertTrue(nCode == nExpectedCode, sMessage + ": unexpected error code " + std::to_string(nCode));
		}

		// One option of each status: active, deprecated and retired with a replacement.
		static AMC::PEnumDefinition makeRecoatingModeEnum()
		{
			auto pDefinition = std::make_shared<AMC::CEnumDefinition>("recoatingmode", "Recoater travel strategy");
			pDefinition->addOption("bidirectional", "Bidirectional", AMC::eEnumOptionStatus::Active, "", "");
			pDefinition->addOption("unidirectional", "Unidirectional", AMC::eEnumOptionStatus::Active, "", "");
			pDefinition->addOption("singlepass", "Single pass (legacy)", AMC::eEnumOptionStatus::Deprecated, "", "Use Unidirectional");
			pDefinition->addOption("forwardonly", "", AMC::eEnumOptionStatus::Retired, "unidirectional", "Renamed");
			pDefinition->finalize();
			return pDefinition;
		}

		static AMC::PParameterGroup makeGroup(const std::string& sName)
		{
			auto pGroup = std::make_shared<AMC::CParameterGroup>(sName, sName, std::make_shared<AMCCommon::CChrono>());
			pGroup->setJournal(nullptr, "main");
			return pGroup;
		}

		void testEnumDefinitionRules()
		{
			auto pDefinition = makeRecoatingModeEnum();
			assertTrue(pDefinition->getOptionCount() == 4, "all options are kept, including retired ones");
			assertTrue(pDefinition->getOptionCaption("forwardonly") == "forwardonly", "the caption defaults to the key");
			assertTrue(pDefinition->getOptionStatus("singlepass") == AMC::eEnumOptionStatus::Deprecated, "status of a deprecated option");
			assertTrue(pDefinition->getOptionNote("singlepass") == "Use Unidirectional", "note of an option");
			assertThrowsCode([&]() { pDefinition->getOption(4); }, LIBMC_ERROR_INVALIDINDEX, "option index out of range");

			std::string sJSON = pDefinition->toJSON();
			assertTrue(sJSON.find("\"singlepass\"") != std::string::npos, "deprecated options are offered to the client");
			assertTrue(sJSON.find("forwardonly") == std::string::npos, "retired options are not offered to the client");

			assertTrue(AMC::CEnumDefinition::keyIsValid("single_pass2"), "lowercase letters, digits and underscores are valid");
			assertFalse(AMC::CEnumDefinition::keyIsValid("SinglePass"), "uppercase letters are invalid");
			assertFalse(AMC::CEnumDefinition::keyIsValid("single-pass"), "dashes are invalid");
			assertFalse(AMC::CEnumDefinition::keyIsValid(""), "empty keys are invalid");
			assertFalse(AMC::CEnumDefinition::keyIsValid(std::string(65, 'a')), "keys longer than 64 characters are invalid");

			assertThrowsCode([]() { AMC::CEnumDefinition("Recoating", ""); }, LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "invalid enumeration name");
			assertThrowsCode([]() { AMC::CEnumDefinition::stringToStatus("obsolete"); }, LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "unknown status");
			assertTrue(AMC::CEnumDefinition::stringToStatus("") == AMC::eEnumOptionStatus::Active, "a missing status means active");

			AMC::CEnumDefinition duplicate("mode", "");
			duplicate.addOption("a", "", AMC::eEnumOptionStatus::Active, "", "");
			assertThrowsCode([&]() { duplicate.addOption("a", "", AMC::eEnumOptionStatus::Active, "", ""); }, LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "duplicate option key");
			assertThrowsCode([&]() { duplicate.addOption("b", "", AMC::eEnumOptionStatus::Retired, "", ""); }, LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "retired option without replacedby");
			assertThrowsCode([&]() { duplicate.addOption("c", "", AMC::eEnumOptionStatus::Deprecated, "a", ""); }, LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "replacedby on a deprecated option");

			AMC::CEnumDefinition unknownTarget("mode", "");
			unknownTarget.addOption("a", "", AMC::eEnumOptionStatus::Active, "", "");
			unknownTarget.addOption("b", "", AMC::eEnumOptionStatus::Retired, "missing", "");
			assertThrowsCode([&]() { unknownTarget.finalize(); }, LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "replacedby names an unknown option");

			AMC::CEnumDefinition noActive("mode", "");
			noActive.addOption("a", "", AMC::eEnumOptionStatus::Deprecated, "", "");
			assertThrowsCode([&]() { noActive.finalize(); }, LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "an enumeration needs an active option");

			assertThrowsCode([&]() { pDefinition->checkSelectableValue("sideways"); }, LIBMC_ERROR_INVALIDENUMVALUE, "unknown key is not selectable");
			assertThrowsCode([&]() { pDefinition->checkSelectableValue("forwardonly"); }, LIBMC_ERROR_ENUMOPTIONRETIRED, "retired key is not selectable");
			pDefinition->checkSelectableValue("singlepass");
			assertThrowsCode([&]() { pDefinition->checkDefaultValue("singlepass"); }, LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "a deprecated option can not be the default");
			assertThrowsCode([&]() { pDefinition->checkDefaultValue("sideways"); }, LIBMC_ERROR_INVALIDENUMVALUE, "the default must be an option");

			assertTrue(pDefinition->registerDeprecationWarning("main.configuration.recoatingmode"), "first deprecation warning is reported");
			assertFalse(pDefinition->registerDeprecationWarning("main.configuration.recoatingmode"), "repeated deprecation warnings are suppressed");
		}

		void testEnumRetiredChains()
		{
			AMC::CEnumDefinition chain("mode", "");
			chain.addOption("old", "", AMC::eEnumOptionStatus::Retired, "older", "");
			chain.addOption("older", "", AMC::eEnumOptionStatus::Retired, "current", "");
			chain.addOption("current", "", AMC::eEnumOptionStatus::Active, "", "");
			chain.finalize();
			assertTrue(chain.resolveValue("old") == "current", "a chain of retired options resolves to the selectable end");
			assertTrue(chain.resolveValue("current") == "current", "a selectable option resolves to itself");

			AMC::CEnumDefinition cycle("mode", "");
			cycle.addOption("a", "", AMC::eEnumOptionStatus::Retired, "b", "");
			cycle.addOption("b", "", AMC::eEnumOptionStatus::Retired, "a", "");
			cycle.addOption("c", "", AMC::eEnumOptionStatus::Active, "", "");
			assertThrowsCode([&]() { cycle.finalize(); }, LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "a replacement cycle is rejected");
		}

		void testEnumParameter()
		{
			auto pDefinition = makeRecoatingModeEnum();
			auto pGroup = makeGroup("configuration");

			assertThrowsCode([&]() { pGroup->addNewEnumParameter("broken", "Broken", pDefinition, "singlepass"); }, LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "deprecated default is rejected");
			pGroup->addNewEnumParameter("recoatingmode", "Recoating mode", pDefinition, "bidirectional");

			assertTrue(pGroup->getParameterDataTypeByName("recoatingmode") == AMC::eParameterDataType::Enum, "parameter type is enum");
			assertTrue(pGroup->getEnumDefinitionByName("recoatingmode").get() == pDefinition.get(), "parameter keeps its enumeration");
			assertTrue(pGroup->getParameterValueByName("recoatingmode") == "bidirectional", "default value");

			pGroup->setParameterValueByName("recoatingmode", "singlepass");
			assertTrue(pGroup->getParameterValueByName("recoatingmode") == "singlepass", "a deprecated key can still be set");

			assertThrowsCode([&]() { pGroup->setParameterValueByName("recoatingmode", "forwardonly"); }, LIBMC_ERROR_ENUMOPTIONRETIRED, "a retired key is rejected");
			assertThrowsCode([&]() { pGroup->setParameterValueByName("recoatingmode", "Bidirectional"); }, LIBMC_ERROR_INVALIDENUMVALUE, "keys are case sensitive");
			assertTrue(pGroup->getParameterValueByName("recoatingmode") == "singlepass", "a rejected key keeps the previous value");

			assertThrowsCode([&]() { pGroup->getIntParameterValueByName("recoatingmode"); }, LIBMC_ERROR_INVALIDPARAMETERTYPE, "scalar access to an enum");
		}

		void testUUIDListRules()
		{
			std::string sUpperA = m_sUUIDA;
			for (auto& cChar : sUpperA)
				cChar = (char)::toupper(cChar);

			AMC::CUUIDListDefinition unordered(false, 0, 3);
			AMC::CUUIDList sorted({ m_sUUIDB, sUpperA, m_sUUIDC }, &unordered);
			assertTrue(sorted.getItems() == std::vector<std::string>({ m_sUUIDC, m_sUUIDA, m_sUUIDB }), "an unordered list is sorted and lowercase");
			assertTrue(sorted.contains(sUpperA), "contains ignores case");
			assertFalse(sorted.contains("not a uuid"), "contains is false for invalid input");

			AMC::CUUIDListDefinition ordered(true, 1, 3);
			AMC::CUUIDList kept({ m_sUUIDB, m_sUUIDA }, &ordered);
			assertTrue(kept.getItems() == std::vector<std::string>({ m_sUUIDB, m_sUUIDA }), "an ordered list keeps its order");
			assertTrue(kept.toJSON() == "[\"" + m_sUUIDB + "\",\"" + m_sUUIDA + "\"]", "canonical JSON");
			assertThrowsCode([&]() { kept.getUUID(2); }, LIBMC_ERROR_INVALIDINDEX, "item index out of range");

			assertThrowsCode([&]() { AMC::CUUIDList({ m_sUUIDA, sUpperA }, &ordered); }, LIBMC_ERROR_INVALIDUUIDLIST, "duplicates are rejected after normalisation");
			assertThrowsCode([&]() { AMC::CUUIDList({ AMCCommon::CUtils::createEmptyUUID() }, &ordered); }, LIBMC_ERROR_INVALIDUUIDLIST, "the nil UUID is rejected");
			assertThrowsCode([&]() { AMC::CUUIDList({ "3f2a6c1e0b7d4a8e9c215d4e6f708192" }, &ordered); }, LIBMC_ERROR_INVALIDUUIDLIST, "UUIDs without dashes are rejected");
			assertThrowsCode([&]() { AMC::CUUIDList({}, &ordered); }, LIBMC_ERROR_INVALIDUUIDLIST, "minitems is enforced");
			assertThrowsCode([&]() { AMC::CUUIDList({ m_sUUIDA, m_sUUIDB, m_sUUIDC, "11111111-2222-4333-8444-555555555555" }, &ordered); }, LIBMC_ERROR_INVALIDUUIDLIST, "maxitems is enforced");

			assertThrowsCode([]() { AMC::CUUIDList::parseJSON("{}"); }, LIBMC_ERROR_INVALIDUUIDLIST, "a JSON object is not a list");
			assertThrowsCode([]() { AMC::CUUIDList::parseJSON("[1]"); }, LIBMC_ERROR_INVALIDUUIDLIST, "items must be strings");
			assertTrue(AMC::CUUIDList::canonicalizeJSON("[]", nullptr) == "[]", "an empty list without declaration");

			assertThrowsCode([]() { AMC::CUUIDListDefinition(false, 0, 0); }, LIBMC_ERROR_INVALIDUUIDLISTDEFINITION, "maxitems must be positive");
			assertThrowsCode([]() { AMC::CUUIDListDefinition(false, 4, 3); }, LIBMC_ERROR_INVALIDUUIDLISTDEFINITION, "minitems must not exceed maxitems");

			AMC::CUUIDListDefinition withDefaults(false, 0, 4);
			withDefaults.addDefaultItem(m_sUUIDB);
			withDefaults.addDefaultItem(m_sUUIDA);
			assertTrue(withDefaults.getDefaultJSON() == "[\"" + m_sUUIDA + "\",\"" + m_sUUIDB + "\"]", "default items are canonical");
		}

		void testUUIDListParameter()
		{
			auto pDefinition = std::make_shared<AMC::CUUIDListDefinition>(false, 0, 2);
			auto pGroup = makeGroup("configuration");
			pGroup->addNewUUIDListParameter("approvedmaterials", "Approved materials", pDefinition);

			assertTrue(pGroup->getParameterDataTypeByName("approvedmaterials") == AMC::eParameterDataType::UUIDList, "parameter type is uuidlist");
			assertTrue(pGroup->getUUIDListDefinitionByName("approvedmaterials").get() == pDefinition.get(), "parameter keeps its declaration");
			assertTrue(pGroup->getParameterValueByName("approvedmaterials") == "[]", "default value is the empty list");

			std::string sUpperB = m_sUUIDB;
			for (auto& cChar : sUpperB)
				cChar = (char)::toupper(cChar);
			pGroup->setParameterValueByName("approvedmaterials", "[\"" + sUpperB + "\", \"" + m_sUUIDA + "\"]");
			assertTrue(pGroup->getParameterValueByName("approvedmaterials") == "[\"" + m_sUUIDA + "\",\"" + m_sUUIDB + "\"]", "the stored value is canonical");

			std::string sBefore = pGroup->getParameterValueByName("approvedmaterials");
			assertThrowsCode([&]() { pGroup->setParameterValueByName("approvedmaterials", "[\"" + m_sUUIDA + "\",\"" + m_sUUIDB + "\",\"" + m_sUUIDC + "\"]"); }, LIBMC_ERROR_INVALIDUUIDLIST, "too many items are rejected");
			assertTrue(pGroup->getParameterValueByName("approvedmaterials") == sBefore, "a rejected list keeps the previous value");
		}

		LibMCData::PDataModel createDataModel(const std::string& sSuffix)
		{
			std::string sRootPath = "temp";
			if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(sRootPath))
				AMCCommon::CUtils::createDirectoryOnDisk(sRootPath);

			std::string sBasePath = sRootPath + "/enumsuuidlists_" + sSuffix + "_" + AMCCommon::CUtils::createUUID();
			AMCCommon::CUtils::createDirectoryOnDisk(sBasePath);

			if (m_pDataWrapper.get() == nullptr)
				m_pDataWrapper = AMCUnitTest::loadLibMCDataInProcess();

			auto pDataModel = m_pDataWrapper->CreateDataModelInstance();
			pDataModel->InitialiseDatabase(sBasePath, LibMCData::eDataBaseType::SqLite, sBasePath + "/storage.db");
			return pDataModel;
		}

		void testPersistentLoadFallback()
		{
			auto pDataModel = createDataModel("persistency");
			auto pPersistencyHandler = pDataModel->CreatePersistencyHandler();
			std::string sModeUUID = AMCCommon::CUtils::createUUID();
			std::string sListUUID = AMCCommon::CUtils::createUUID();
			std::string sInvalidModeUUID = AMCCommon::CUtils::createUUID();
			pPersistencyHandler->StorePersistentStringParameter(sModeUUID, "configuration.recoatingmode", "forwardonly", 1);
			pPersistencyHandler->StorePersistentStringParameter(sListUUID, "configuration.approvedmaterials", "[\"" + m_sUUIDA + "\",\"" + m_sUUIDA + "\"]", 1);
			pPersistencyHandler->StorePersistentStringParameter(sInvalidModeUUID, "configuration.othermode", "sideways", 1);

			auto pGroup = makeGroup("configuration");
			pGroup->addNewEnumParameter("recoatingmode", "Recoating mode", makeRecoatingModeEnum(), "bidirectional");
			pGroup->addNewEnumParameter("othermode", "Other mode", makeRecoatingModeEnum(), "bidirectional");
			pGroup->addNewUUIDListParameter("approvedmaterials", "Approved materials", std::make_shared<AMC::CUUIDListDefinition>(false, 0, 8));
			pGroup->setParameterPersistentUUID("recoatingmode", sModeUUID);
			pGroup->setParameterPersistentUUID("othermode", sInvalidModeUUID);
			pGroup->setParameterPersistentUUID("approvedmaterials", sListUUID);

			std::vector<std::string> warnings;
			pGroup->updateParameterPersistencyHandler(pPersistencyHandler, 2, &warnings);

			assertTrue(pGroup->getParameterValueByName("recoatingmode") == "unidirectional", "a retired persistent key is read as its replacement");
			assertTrue(pGroup->getParameterValueByName("othermode") == "bidirectional", "an unknown persistent key falls back to the default");
			assertTrue(pGroup->getParameterValueByName("approvedmaterials") == "[]", "an invalid persistent list falls back to the default");
			assertTrue(warnings.size() == 3, "one warning per mapped or replaced value, got " + std::to_string(warnings.size()));
			assertTrue(pPersistencyHandler->RetrievePersistentStringParameter(sModeUUID) == "unidirectional", "the replacement is written back");
		}

		void testEnumerationRegistry()
		{
			auto pDataModel = createDataModel("registry");
			auto pPersistencyHandler = pDataModel->CreatePersistencyHandler();
			assertTrue(pPersistencyHandler->GetKnownEnumerationOptions("recoatingmode").empty(), "an unknown enumeration has no recorded options");

			pPersistencyHandler->RecordEnumerationOption("recoatingmode", "unidirectional", "active", 1);
			pPersistencyHandler->RecordEnumerationOption("recoatingmode", "bidirectional", "active", 1);
			pPersistencyHandler->RecordEnumerationOption("othermode", "x", "active", 1);
			assertTrue(pPersistencyHandler->GetKnownEnumerationOptions("recoatingmode") == "bidirectional,unidirectional", "options are listed sorted per enumeration");

			pPersistencyHandler->RecordEnumerationOption("recoatingmode", "unidirectional", "retired", 2);
			assertTrue(pPersistencyHandler->GetKnownEnumerationOptions("recoatingmode") == "bidirectional,unidirectional", "recording again updates instead of duplicating");

			assertThrowsDataCode([&]() { pPersistencyHandler->RecordEnumerationOption("recoatingmode", "Bad-Key", "active", 3); }, LIBMCDATA_ERROR_INVALIDENUMERATIONOPTION, "invalid option key");
			assertThrowsDataCode([&]() { pPersistencyHandler->RecordEnumerationOption("recoatingmode", "fine", "obsolete", 3); }, LIBMCDATA_ERROR_INVALIDENUMERATIONOPTION, "invalid option status");
			assertThrowsDataCode([&]() { pPersistencyHandler->GetKnownEnumerationOptions("Bad Name"); }, LIBMCDATA_ERROR_INVALIDENUMERATIONOPTION, "invalid enumeration name");
		}

	};

}

#endif // __AMCTEST_UNITTEST_ENUMSUUIDLISTS
