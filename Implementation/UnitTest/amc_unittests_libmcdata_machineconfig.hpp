/*++

Copyright (C) 2025 Autodesk Inc.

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

#ifndef __AMCTEST_UNITTEST_LIBMCDATA_MACHINECONFIG
#define __AMCTEST_UNITTEST_LIBMCDATA_MACHINECONFIG

#include "amc_unittests.hpp"
#include "amc_unittests_libmcdata.hpp"
#include "common_utils.hpp"
#include "libmcdata_dynamic.hpp"
#include "libmcenv_machineconfigurationtype.hpp"
#include "libmcenv_scalarfunction.hpp"
#include "libmcenv_interfaceexception.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_frontendchangecounter.hpp"
#include "amc_scalarfunction.hpp"
#include "amc_assetdefinition.hpp"

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

namespace AMCUnitTest {

	class CUnitTestGroup_LibMCData_MachineConfig : public CUnitTestGroup {
	public:
		std::string getTestGroupName() override {
			return "LibMCData_MachineConfig";
		}

		void registerTests() override {
			// MachineConfigurationType tests (15 tests)
			registerTest("CreateType", "Create configuration type", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testCreateType, this));
			registerTest("FindBySchema", "Find configuration type by schema", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testFindBySchema, this));
			registerTest("FindByUUID", "Find configuration type by UUID", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testFindByUUID, this));
			registerTest("ListRegistered", "List registered configuration types", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testListRegistered, this));
			registerTest("GetTypeName", "Get configuration type name", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testGetTypeName, this));
			registerTest("GetSchemaType", "Get schema type", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testGetSchemaType, this));
			registerTest("GetTypeTimestamp", "Get type timestamp", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testGetTypeTimestamp, this));
			registerTest("RegisterNewXSD", "Register new XSD version", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testRegisterNewXSD, this));
			registerTest("GetLatestXSD", "Get latest XSD version", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testGetLatestXSD, this));
			registerTest("ListXSDVersions", "List XSD versions", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testListXSDVersions, this));
			registerTest("FindXSDByUUID", "Find XSD by UUID", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testFindXSDByUUID, this));
			registerTest("FindXSDByVersion", "Find XSD by numeric version", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testFindXSDByVersion, this));
			registerTest("CreateDefaultConfig", "Create default configuration", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testCreateDefaultConfig, this));
			registerTest("GetActiveVersion", "Get active configuration version", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testGetActiveVersion, this));
			registerTest("SetActiveVersion", "Set active configuration version", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testSetActiveVersion, this));
			
			// MachineConfigurationVersion tests (8 tests)
			registerTest("VersionGetUUID", "Get version UUID", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testVersionGetUUID, this));
			registerTest("VersionGetXSDUUID", "Get version XSD UUID", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testVersionGetXSDUUID, this));
			registerTest("VersionGetXMLContent", "Get version XML content", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testVersionGetXMLContent, this));
			registerTest("VersionGetTimestamp", "Get version timestamp", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testVersionGetTimestamp, this));
			registerTest("ListAllVersions", "List all configuration versions", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testListAllVersions, this));
			registerTest("ListVersionsForXSD", "List versions for specific XSD", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testListVersionsForXSD, this));
			registerTest("FindVersionByUUID", "Find version by UUID", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testFindVersionByUUID, this));
			registerTest("GetLatestVersion", "Get latest configuration version", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testGetLatestVersion, this));
			registerTest("VersionDefaultName", "Default configuration version name", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testVersionDefaultName, this));
			registerTest("VersionCreateNamed", "Create named configuration version", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testVersionCreateNamed, this));
			registerTest("VersionRejectEmptyName", "Reject configuration version without name", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testVersionRejectEmptyName, this));
			registerTest("ParameterSynchronization", "Generate, apply and reset a mapped parameter configuration", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testParameterSynchronization, this));
			registerTest("ScalarFunctionAndAssetSynchronization", "Store, apply and migrate scalar function and asset parameters", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_LibMCData_MachineConfig::testScalarFunctionAndAssetSynchronization, this));
		}

		void initializeTests() override {
		}

	private:

		struct SMachineConfigFixture {
			LibMCData::PWrapper m_pDataWrapper;
			LibMCData::PDataModel m_pDataModel;
			std::string m_sBasePath;
		};

		SMachineConfigFixture createFixture(const std::string& sSuffix)
		{
			SMachineConfigFixture fixture;

			std::string sRootPath = "temp";
			if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(sRootPath))
				AMCCommon::CUtils::createDirectoryOnDisk(sRootPath);

			fixture.m_sBasePath = sRootPath + "/libmcdata_machineconfig_" + sSuffix + "_" + AMCCommon::CUtils::createUUID();
			if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(fixture.m_sBasePath))
				AMCCommon::CUtils::createDirectoryOnDisk(fixture.m_sBasePath);

			std::string sDatabaseFile = fixture.m_sBasePath + "/machineconfig.db";

			fixture.m_pDataWrapper = AMCUnitTest::loadLibMCDataInProcess();
			fixture.m_pDataModel = fixture.m_pDataWrapper->CreateDataModelInstance();
			fixture.m_pDataModel->InitialiseDatabase(fixture.m_sBasePath, LibMCData::eDataBaseType::SqLite, sDatabaseFile);

			return fixture;
		}

		std::string getSimpleXSD()
		{
			return R"(<?xml version="1.0" encoding="UTF-8"?>
<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema">
  <xs:element name="configuration">
    <xs:complexType>
      <xs:sequence>
        <xs:element name="name" type="xs:string"/>
        <xs:element name="value" type="xs:integer"/>
      </xs:sequence>
    </xs:complexType>
  </xs:element>
</xs:schema>)";
		}

		std::string getSimpleXML()
		{
			return R"(<?xml version="1.0" encoding="UTF-8"?>
<configuration>
  <name>TestConfiguration</name>
  <value>42</value>
</configuration>)";
		}

		std::string getCurrentTimestampUTC()
		{
			return "2025-01-15T12:00:00Z";
		}

		void testParameterSynchronization()
		{
			auto fixture = createFixture("parameter_synchronization");
			const std::string sSchema = "com.autodesk.unittest.parametersync";
			const std::string sTypeName = "Parameter Synchronization Test";

			auto pChrono = std::make_shared<AMCCommon::CChrono>();
			auto pChangeCounter = std::make_shared<AMC::CFrontendChangeCounter>();
			auto pHandler = std::make_shared<AMC::CParameterHandler>("main", pChrono, pChangeCounter);
			auto pGroup = pHandler->addGroup("settings", "Settings");
			pGroup->setJournal(nullptr, "main");
			pGroup->addNewIntParameter("count", "Count", 42);
			pGroup->addNewBoolParameter("enabled", "Enabled", true);
			pGroup->addNewStringParameter("label", "Label", "factory");
			pGroup->setParameterConfigurationMapping("count", sSchema, "Settings/Count");
			pGroup->setParameterConfigurationMapping("enabled", sSchema, "Settings/Enabled");
			pGroup->setParameterConfigurationMapping("label", sSchema, "Settings/Label");

			auto pStateMachineData = std::make_shared<AMC::CStateMachineData>();
			pStateMachineData->registerParameterHandler("main", pHandler, pChrono);

			auto pDataType = fixture.m_pDataModel->CreateConfigurationType(sSchema, sTypeName);
			LibMCEnv::Impl::CMachineConfigurationType configurationType(pDataType, pStateMachineData);

			std::string sXSD = R"(<?xml version="1.0" encoding="UTF-8"?>
<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"
           xmlns:cfg="com.autodesk.unittest.parametersync"
           targetNamespace="com.autodesk.unittest.parametersync"
           elementFormDefault="qualified">
  <xs:element name="Configuration" type="cfg:ConfigurationType"/>
  <xs:complexType name="ConfigurationType">
    <xs:sequence>
      <xs:element name="Settings" type="cfg:SettingsType"/>
    </xs:sequence>
    <xs:attribute name="Version" type="xs:string" use="required"/>
    <xs:attribute name="TypeName" type="xs:string" use="required"/>
  </xs:complexType>
  <xs:complexType name="SettingsType">
    <xs:sequence>
      <xs:element name="Count" type="cfg:ValueType"/>
      <xs:element name="Enabled" type="cfg:ValueType"/>
      <xs:element name="Label" type="cfg:ValueType"/>
    </xs:sequence>
  </xs:complexType>
  <xs:complexType name="ValueType">
    <xs:attribute name="value" type="xs:string" use="required"/>
    <xs:attribute name="description" type="xs:string" use="optional"/>
  </xs:complexType>
</xs:schema>)";

			std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationXSD> pXSD(
				configurationType.EnsureXSDVersionFromParameterDefaults(sXSD, 1));
			assertAssigned(pXSD.get(), "The first XSD and generated default configuration should be created");

			pGroup->setIntParameterValueByName("count", 7);
			pGroup->setBoolParameterValueByName("enabled", false);
			pGroup->setParameterValueByName("label", "changed");
			assertTrue(configurationType.SynchronizeParameters() == 3);
			assertTrue(pGroup->getIntParameterValueByName("count") == 42);
			assertTrue(pGroup->getBoolParameterValueByName("enabled"));
			assertTrue(pGroup->getParameterValueByName("label") == "factory");

			std::unique_ptr<LibMCEnv::Impl::IMachineConfiguration> pConfiguration(configurationType.GetActiveConfiguration());
			pConfiguration->SetIntegerParameter("Settings/Count", 99);
			pConfiguration->SetBoolParameter("Settings/Enabled", false);
			pConfiguration->SetStringParameter("Settings/Label", "custom");
			std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationVersion> pCustomVersion(
				pConfiguration->CommitAndActivate(AMCCommon::CUtils::createUUID(), "Custom settings"));

			configurationType.SynchronizeParameters();
			assertTrue(pGroup->getIntParameterValueByName("count") == 99);
			assertFalse(pGroup->getBoolParameterValueByName("enabled"));
			assertTrue(pGroup->getParameterValueByName("label") == "custom");

			std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationVersion> pResetVersion(
				configurationType.ResetToParameterDefaults(AMCCommon::CUtils::createUUID(), "Factory reset"));
			assertTrue(pResetVersion->GetName() == "Factory reset");
			assertTrue(pGroup->getIntParameterValueByName("count") == 42);
			assertTrue(pGroup->getBoolParameterValueByName("enabled"));
			assertTrue(pGroup->getParameterValueByName("label") == "factory");
		}

		void testScalarFunctionAndAssetSynchronization()
		{
			auto fixture = createFixture("scalarfunction_asset_synchronization");
			const std::string sSchema = "com.autodesk.unittest.scalarfunctionasset";
			const std::string sUserUUID = AMCCommon::CUtils::createUUID();

			auto pScalarFunctionDefinition = std::make_shared<AMC::CScalarFunctionDefinition>();
			pScalarFunctionDefinition->setXLimits(true, 0.0, true, 100.0);
			pScalarFunctionDefinition->setSpanXDomain(true);
			pScalarFunctionDefinition->setFixedX(true);
			pScalarFunctionDefinition->setMonotonicity(AMC::eScalarFunctionMonotonicity::StrictlyIncreasing, 0.0);
			pScalarFunctionDefinition->setUnits("%", "W");
			pScalarFunctionDefinition->setDefaultPoints({ { 0.0, 0.0 }, { 50.0, 13.0 }, { 100.0, 18.0 } });

			auto chrono = std::make_shared<AMCCommon::CChrono>();
			auto pChangeCounter = std::make_shared<AMC::CFrontendChangeCounter>();
			auto pHandler = std::make_shared<AMC::CParameterHandler>("laser", chrono, pChangeCounter);
			auto pGroup = pHandler->addGroup("calibration", "Calibration");
			pGroup->setJournal(nullptr, "laser");
			pGroup->addNewIntParameter("count", "Count", 42);
			pGroup->addNewScalarFunctionParameter("laserpower", "Laser power", pScalarFunctionDefinition);
			pGroup->addNewAssetParameter("tablefile", "Correction file", std::make_shared<AMC::CAssetDefinition>("scanlab.correction", ".ct5", 1024, ""));
			pGroup->setParameterConfigurationMapping("count", sSchema, "Settings/Count");
			pGroup->setParameterConfigurationMapping("laserpower", sSchema, "Laser/PowerCalibration");
			pGroup->setParameterConfigurationMapping("tablefile", sSchema, "Laser/CorrectionFile");

			auto pStateMachineData = std::make_shared<AMC::CStateMachineData>();
			pStateMachineData->registerParameterHandler("laser", pHandler, chrono);

			auto pDataType = fixture.m_pDataModel->CreateConfigurationType(sSchema, "Scalar function and Asset Test");
			LibMCEnv::Impl::CMachineConfigurationType configurationType(pDataType, pStateMachineData, fixture.m_pDataModel);

			std::string sXSD = R"(<?xml version="1.0" encoding="UTF-8"?>
<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"
           xmlns:cfg="com.autodesk.unittest.scalarfunctionasset"
           targetNamespace="com.autodesk.unittest.scalarfunctionasset"
           elementFormDefault="qualified">
  <xs:element name="Configuration" type="cfg:ConfigurationType"/>
  <xs:complexType name="ConfigurationType">
    <xs:sequence>
      <xs:element name="Settings" type="cfg:SettingsType"/>
      <xs:element name="Laser" type="cfg:LaserType"/>
    </xs:sequence>
    <xs:attribute name="Version" type="xs:string" use="required"/>
    <xs:attribute name="TypeName" type="xs:string" use="required"/>
  </xs:complexType>
  <xs:complexType name="SettingsType">
    <xs:sequence>
      <xs:element name="Count" type="cfg:ValueType"/>
    </xs:sequence>
  </xs:complexType>
  <xs:complexType name="LaserType">
    <xs:sequence>
      <xs:element name="PowerCalibration" type="cfg:ScalarFunctionType"/>
      <xs:element name="CorrectionFile" type="cfg:AssetType"/>
    </xs:sequence>
  </xs:complexType>
  <xs:complexType name="ValueType">
    <xs:attribute name="value" type="xs:string" use="required"/>
    <xs:attribute name="description" type="xs:string" use="optional"/>
  </xs:complexType>
  <xs:complexType name="ScalarFunctionType">
    <xs:sequence>
      <xs:element name="Point" maxOccurs="4096">
        <xs:complexType>
          <xs:attribute name="x" type="xs:double" use="required"/>
          <xs:attribute name="y" type="xs:double" use="required"/>
        </xs:complexType>
      </xs:element>
    </xs:sequence>
    <xs:attribute name="xunit" type="xs:string" use="optional"/>
    <xs:attribute name="yunit" type="xs:string" use="optional"/>
    <xs:attribute name="description" type="xs:string" use="optional"/>
  </xs:complexType>
  <xs:complexType name="AssetType">
    <xs:attribute name="asset" type="xs:string" use="optional"/>
    <xs:attribute name="sha256" type="xs:string" use="optional"/>
    <xs:attribute name="filename" type="xs:string" use="optional"/>
    <xs:attribute name="size" type="xs:string" use="optional"/>
    <xs:attribute name="mimetype" type="xs:string" use="optional"/>
    <xs:attribute name="description" type="xs:string" use="optional"/>
  </xs:complexType>
</xs:schema>)";

			std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationXSD> pXSD(configurationType.EnsureXSDVersionFromParameterDefaults(sXSD, 1));
			assertAssigned(pXSD.get(), "The XSD and generated default configuration should be created");

			assertTrue(configurationType.SynchronizeParameters() == 3, "three mapped parameters are synchronized");
			assertTrue(pGroup->getParameterValueByName("laserpower") == pScalarFunctionDefinition->getDefaultJSON(), "the default scalar function is applied");
			assertTrue(pGroup->getParameterValueByName("tablefile") == AMCCommon::CUtils::createEmptyUUID(), "no file is assigned by default");

			// Identical content is stored once; the same content can not belong to two asset classes.
			std::vector<uint8_t> fileContent = { 'C', 'T', '5', 0, 1, 2, 3, 4, 5, 6, 7 };
			std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationAsset> pAsset(
				configurationType.ImportAssetFromBuffer("scanlab.correction", "table.ct5", "", fileContent.size(), fileContent.data(), sUserUUID));
			std::string sAssetUUID = pAsset->GetUUID();
			assertTrue(pAsset->GetSize() == fileContent.size(), "asset size");
			assertTrue(pAsset->GetOrigin() == "import", "asset origin");

			std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationAsset> pDuplicate(
				configurationType.ImportAssetFromBuffer("scanlab.correction", "copy.ct5", "", fileContent.size(), fileContent.data(), sUserUUID));
			assertTrue(pDuplicate->GetUUID() == sAssetUUID, "identical content is deduplicated");

			bool bMismatchThrown = false;
			try {
				std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationAsset> pOtherClass(
					configurationType.ImportAssetFromBuffer("other.class", "table.ct5", "", fileContent.size(), fileContent.data(), sUserUUID));
			}
			catch (ELibMCEnvInterfaceException& E) {
				bMismatchThrown = (E.getErrorCode() == LIBMCENV_ERROR_MACHINECONFIGURATIONASSETMISMATCH);
			}
			assertTrue(bMismatchThrown, "identical content with another asset class is rejected");

			std::unique_ptr<LibMCEnv::Impl::IMachineConfiguration> pConfiguration(configurationType.GetActiveConfiguration());
			assertFalse(pConfiguration->HasAsset("Laser/CorrectionFile"), "no file referenced in the default configuration");
			pConfiguration->SetAsset("Laser/CorrectionFile", sAssetUUID);

			bool bUnknownAssetThrown = false;
			try {
				pConfiguration->SetAsset("Laser/CorrectionFile", AMCCommon::CUtils::createUUID());
			}
			catch (ELibMCEnvInterfaceException& E) {
				bUnknownAssetThrown = (E.getErrorCode() == LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTFOUND);
			}
			assertTrue(bUnknownAssetThrown, "an unknown asset can not be referenced");

			LibMCEnv::Impl::CScalarFunction validScalarFunction(std::make_shared<AMC::CScalarFunction>(std::vector<AMC::sScalarFunctionPoint>({ { 0.0, 0.0 }, { 50.0, 12.5 }, { 100.0, 18.5 } }), nullptr));
			pConfiguration->SetScalarFunction("Laser/PowerCalibration", &validScalarFunction);

			LibMCEnv::Impl::CScalarFunction movedSetPoint(std::make_shared<AMC::CScalarFunction>(std::vector<AMC::sScalarFunctionPoint>({ { 0.0, 0.0 }, { 40.0, 12.5 }, { 100.0, 18.5 } }), nullptr));
			bool bInvalidScalarFunctionThrown = false;
			try {
				pConfiguration->SetScalarFunction("Laser/PowerCalibration", &movedSetPoint);
			}
			catch (ELibMCEnvInterfaceException& E) {
				bInvalidScalarFunctionThrown = (E.getErrorCode() == LIBMCENV_ERROR_INVALIDSCALARFUNCTION);
			}
			assertTrue(bInvalidScalarFunctionThrown, "a scalar function violating the declaration is rejected");

			std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationVersion> pVersion(pConfiguration->CommitAndActivate(sUserUUID, "Calibrated"));
			std::string sVersionUUID = pVersion->GetVersionUUID();

			// Saving does not change the runtime parameters; synchronizing does.
			assertTrue(pGroup->getParameterValueByName("tablefile") == AMCCommon::CUtils::createEmptyUUID(), "commit leaves the runtime parameters unchanged");
			configurationType.SynchronizeParameters();
			assertTrue(configurationType.GetSynchronizedVersionUUID() == sVersionUUID, "synchronized version is recorded");
			assertTrue(pGroup->getParameterValueByName("tablefile") == sAssetUUID, "asset reference is applied");
			auto pAppliedScalarFunction = AMC::CScalarFunction::makeFromJSON(pGroup->getParameterValueByName("laserpower"), pScalarFunctionDefinition);
			assertTrue(std::fabs(pAppliedScalarFunction->evaluate(100.0) - 18.5) < 1.0E-9, "scalar function is applied");

			bool bReferenced = false;
			auto pVersionIterator = pDataType->ListVersionsReferencingAsset(sAssetUUID);
			while (pVersionIterator->MoveNext())
				bReferenced = bReferenced || (pVersionIterator->GetCurrent()->GetVersionUUID() == sVersionUUID);
			assertTrue(bReferenced, "the committed version references the asset");

			std::unique_ptr<LibMCEnv::Impl::IMachineConfiguration> pStored(configurationType.GetActiveConfiguration());
			std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationAsset> pStoredAsset(pStored->GetAsset("Laser/CorrectionFile"));
			std::vector<uint8_t> readContent(fileContent.size());
			LibMCEnv_uint64 nNeededCount = 0;
			pStoredAsset->ReadData(readContent.size(), &nNeededCount, readContent.data());
			assertTrue((nNeededCount == fileContent.size()) && (readContent == fileContent), "asset content is read back");

			// A new XSD version migrates the stored scalar function and file.
			std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationXSD> pXSD2(configurationType.EnsureXSDVersionFromParameterDefaults(sXSD, 2));
			assertAssigned(pXSD2.get(), "the second XSD is registered");
			pGroup->setParameterValueByName("tablefile", "");
			configurationType.SynchronizeParameters();
			assertTrue(configurationType.GetSynchronizedVersionUUID() != sVersionUUID, "the migrated version is active");
			assertTrue(pGroup->getParameterValueByName("tablefile") == sAssetUUID, "the migrated version keeps the file");
			pAppliedScalarFunction = AMC::CScalarFunction::makeFromJSON(pGroup->getParameterValueByName("laserpower"), pScalarFunctionDefinition);
			assertTrue(std::fabs(pAppliedScalarFunction->evaluate(50.0) - 12.5) < 1.0E-9, "the migrated version keeps the scalar function");
		}

		// ============= MachineConfigurationType Tests =============

		void testCreateType()
		{
			auto fixture = createFixture("create_type");
			
			std::string sSchemaType = "http://test.schema/config/v1";
			std::string sName = "Test Configuration Type";
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType(sSchemaType, sName);
			
			assertAssigned(pConfigType.get(), "Configuration type should be created");
			assertFalse(pConfigType->GetUUID().empty(), "Type UUID should not be empty");
			assertTrue(pConfigType->GetName() == sName, "Type name should match");
			assertTrue(pConfigType->GetSchemaType() == sSchemaType, "Schema type should match");
		}

		void testFindBySchema()
		{
			auto fixture = createFixture("find_schema");
			
			std::string sSchemaType = "http://test.schema/findbyschema/v1";
			std::string sName = "Find By Schema Type";
			
			// Create the type first
			auto pCreated = fixture.m_pDataModel->CreateConfigurationType(sSchemaType, sName);
			std::string sCreatedUUID = pCreated->GetUUID();
			
			// Find by schema
			auto pFound = fixture.m_pDataModel->FindConfigurationTypeBySchema(sSchemaType);
			
			assertAssigned(pFound.get(), "Should find configuration type by schema");
			assertTrue(pFound->GetUUID() == sCreatedUUID, "Found type UUID should match created UUID");
			assertTrue(pFound->GetSchemaType() == sSchemaType, "Schema type should match");
		}

		void testFindByUUID()
		{
			auto fixture = createFixture("find_uuid");
			
			std::string sSchemaType = "http://test.schema/findbyuuid/v1";
			std::string sName = "Find By UUID Type";
			
			// Create the type first
			auto pCreated = fixture.m_pDataModel->CreateConfigurationType(sSchemaType, sName);
			std::string sCreatedUUID = pCreated->GetUUID();
			
			// Find by UUID
			auto pFound = fixture.m_pDataModel->FindConfigurationTypeByUUID(sCreatedUUID);
			
			assertAssigned(pFound.get(), "Should find configuration type by UUID");
			assertTrue(pFound->GetUUID() == sCreatedUUID, "Found type UUID should match");
			assertTrue(pFound->GetSchemaType() == sSchemaType, "Schema type should match");
		}

		void testListRegistered()
		{
			auto fixture = createFixture("list_registered");
			
			// Create multiple types
			fixture.m_pDataModel->CreateConfigurationType("http://test.schema/list1/v1", "Type 1");
			fixture.m_pDataModel->CreateConfigurationType("http://test.schema/list2/v1", "Type 2");
			fixture.m_pDataModel->CreateConfigurationType("http://test.schema/list3/v1", "Type 3");
			
			auto pIterator = fixture.m_pDataModel->ListRegisteredConfigurationTypes();
			
			assertAssigned(pIterator.get(), "Iterator should be returned");
			assertTrue(pIterator->Count() >= 3, "Should have at least 3 registered types");
		}

		void testGetTypeName()
		{
			auto fixture = createFixture("type_name");
			
			std::string sSchemaType = "http://test.schema/typename/v1";
			std::string sName = "My Configuration Type Name";
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType(sSchemaType, sName);
			
			assertTrue(pConfigType->GetName() == sName, "Type name should match");
		}

		void testGetSchemaType()
		{
			auto fixture = createFixture("schema_type");
			
			std::string sSchemaType = "http://test.schema/schematype/v1";
			std::string sName = "Schema Type Test";
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType(sSchemaType, sName);
			
			assertTrue(pConfigType->GetSchemaType() == sSchemaType, "Schema type should match");
		}

		void testGetTypeTimestamp()
		{
			auto fixture = createFixture("type_timestamp");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/timestamp/v1", "Timestamp Test");
			
			std::string sTimestamp = pConfigType->GetTimestamp();
			assertFalse(sTimestamp.empty(), "Timestamp should not be empty");
		}

		void testRegisterNewXSD()
		{
			auto fixture = createFixture("register_xsd");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/registerxsd/v1", "XSD Test");
			
			std::string sXSDContent = getSimpleXSD();
			uint32_t nXSDVersion = 1;
			
			auto pXSD = pConfigType->RegisterNewXSD(sXSDContent, nXSDVersion);
			
			assertAssigned(pXSD.get(), "XSD should be registered");
			assertFalse(pXSD->GetUUID().empty(), "XSD UUID should not be empty");
		}

		void testGetLatestXSD()
		{
			auto fixture = createFixture("latest_xsd");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/latestxsd/v1", "Latest XSD Test");
			
			// Register multiple XSD versions
			pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			pConfigType->RegisterNewXSD(getSimpleXSD(), 2);
			auto pXSD3 = pConfigType->RegisterNewXSD(getSimpleXSD(), 3);
			
			auto pLatest = pConfigType->GetLatestXSD();
			
			assertAssigned(pLatest.get(), "Latest XSD should be returned");
			assertTrue(pLatest->GetUUID() == pXSD3->GetUUID(), "Latest XSD should be version 3");
		}

		void testListXSDVersions()
		{
			auto fixture = createFixture("list_xsd");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/listxsd/v1", "List XSD Test");
			
			pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			pConfigType->RegisterNewXSD(getSimpleXSD(), 2);
			pConfigType->RegisterNewXSD(getSimpleXSD(), 3);
			
			auto pIterator = pConfigType->ListXSDVersions();
			
			assertAssigned(pIterator.get(), "XSD iterator should be returned");
			assertTrue(pIterator->Count() == 3, "Should have 3 XSD versions");
		}

		void testFindXSDByUUID()
		{
			auto fixture = createFixture("find_xsd_uuid");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/findxsduuid/v1", "Find XSD UUID Test");
			
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			std::string sXSDUUID = pXSD->GetUUID();
			
			auto pFound = pConfigType->FindXSDByUUID(sXSDUUID);
			
			assertAssigned(pFound.get(), "XSD should be found by UUID");
			assertTrue(pFound->GetUUID() == sXSDUUID, "Found XSD UUID should match");
		}

		void testFindXSDByVersion()
		{
			auto fixture = createFixture("find_xsd_version");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/findxsdver/v1", "Find XSD Version Test");
			
			pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			auto pXSD2 = pConfigType->RegisterNewXSD(getSimpleXSD(), 2);
			pConfigType->RegisterNewXSD(getSimpleXSD(), 3);
			
			auto pFound = pConfigType->FindXSDByNumericVersion(2);
			
			assertAssigned(pFound.get(), "XSD should be found by version");
			assertTrue(pFound->GetUUID() == pXSD2->GetUUID(), "Found XSD should be version 2");
		}

		void testCreateDefaultConfig()
		{
			auto fixture = createFixture("create_default");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/createdefault/v1", "Create Default Test");
			
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			std::string sXSDUUID = pXSD->GetUUID();
			
			auto pVersion = pConfigType->CreateDefaultConfiguration(sXSDUUID, getSimpleXML(), getCurrentTimestampUTC());
			
			assertAssigned(pVersion.get(), "Configuration version should be created");
			assertFalse(pVersion->GetVersionUUID().empty(), "Version UUID should not be empty");
		}

		void testGetActiveVersion()
		{
			auto fixture = createFixture("get_active");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/getactive/v1", "Get Active Test");
			
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			auto pVersion = pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), getCurrentTimestampUTC());
			
			// Set as active
			pConfigType->SetActiveConfigurationVersion(pVersion->GetVersionUUID());
			
			auto pActive = pConfigType->GetActiveConfigurationVersion();
			
			assertAssigned(pActive.get(), "Active version should be returned");
			assertTrue(pActive->GetVersionUUID() == pVersion->GetVersionUUID(), "Active version should match set version");
		}

		void testSetActiveVersion()
		{
			auto fixture = createFixture("set_active");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/setactive/v1", "Set Active Test");
			
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			auto pVersion1 = pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), getCurrentTimestampUTC());
			auto pVersion2 = pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), getCurrentTimestampUTC());
			
			// Set first as active
			pConfigType->SetActiveConfigurationVersion(pVersion1->GetVersionUUID());
			auto pActive1 = pConfigType->GetActiveConfigurationVersion();
			assertTrue(pActive1->GetVersionUUID() == pVersion1->GetVersionUUID(), "Active should be version 1");
			
			// Change to second
			pConfigType->SetActiveConfigurationVersion(pVersion2->GetVersionUUID());
			auto pActive2 = pConfigType->GetActiveConfigurationVersion();
			assertTrue(pActive2->GetVersionUUID() == pVersion2->GetVersionUUID(), "Active should be version 2");
		}

		// ============= MachineConfigurationVersion Tests =============

		void testVersionGetUUID()
		{
			auto fixture = createFixture("ver_uuid");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/veruuid/v1", "Version UUID Test");
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			auto pVersion = pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), getCurrentTimestampUTC());
			
			std::string sUUID = pVersion->GetVersionUUID();
			
			assertFalse(sUUID.empty(), "Version UUID should not be empty");
			assertTrue(sUUID.length() == 36, "Version UUID should be 36 characters");
		}

		void testVersionGetXSDUUID()
		{
			auto fixture = createFixture("ver_xsd_uuid");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/verxsduuid/v1", "Version XSD UUID Test");
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			std::string sXSDUUID = pXSD->GetUUID();
			
			auto pVersion = pConfigType->CreateDefaultConfiguration(sXSDUUID, getSimpleXML(), getCurrentTimestampUTC());
			
			std::string sVersionXSDUUID = pVersion->GetXSDUUID();
			assertTrue(sVersionXSDUUID == sXSDUUID, "Version XSD UUID should match");
		}

		void testVersionGetXMLContent()
		{
			auto fixture = createFixture("ver_xml");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/verxml/v1", "Version XML Test");
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			
			std::string sXMLContent = getSimpleXML();
			auto pVersion = pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), sXMLContent, getCurrentTimestampUTC());
			
			std::string sRetrievedXML = pVersion->GetConfigurationXMLString();
			
			assertFalse(sRetrievedXML.empty(), "XML content should not be empty");
			assertTrue(sRetrievedXML == sXMLContent, "XML content should match");
		}

		void testVersionGetTimestamp()
		{
			auto fixture = createFixture("ver_timestamp");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/vertimestamp/v1", "Version Timestamp Test");
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			
			std::string sTimestamp = getCurrentTimestampUTC();
			auto pVersion = pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), sTimestamp);
			
			std::string sRetrievedTimestamp = pVersion->GetTimestamp();
			
			assertFalse(sRetrievedTimestamp.empty(), "Timestamp should not be empty");
			assertTrue(sRetrievedTimestamp == sTimestamp, "Timestamp should match");
		}

		void testListAllVersions()
		{
			auto fixture = createFixture("list_all_ver");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/listallver/v1", "List All Versions Test");
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			
			// Create multiple versions
			pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), "2025-01-01T12:00:00Z");
			pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), "2025-01-02T12:00:00Z");
			pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), "2025-01-03T12:00:00Z");
			
			auto pIterator = pConfigType->ListAllConfigurationVersions();
			
			assertAssigned(pIterator.get(), "Version iterator should be returned");
			assertTrue(pIterator->Count() == 3, "Should have 3 versions");
		}

		void testListVersionsForXSD()
		{
			auto fixture = createFixture("list_ver_xsd");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/listverxsd/v1", "List Versions For XSD Test");
			auto pXSD1 = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			auto pXSD2 = pConfigType->RegisterNewXSD(getSimpleXSD(), 2);
			
			// Create versions for XSD1
			pConfigType->CreateDefaultConfiguration(pXSD1->GetUUID(), getSimpleXML(), "2025-01-01T12:00:00Z");
			pConfigType->CreateDefaultConfiguration(pXSD1->GetUUID(), getSimpleXML(), "2025-01-02T12:00:00Z");
			
			// Create versions for XSD2
			pConfigType->CreateDefaultConfiguration(pXSD2->GetUUID(), getSimpleXML(), "2025-01-03T12:00:00Z");
			
			auto pIterator1 = pConfigType->ListConfigurationVersionsForXSD(pXSD1->GetUUID());
			auto pIterator2 = pConfigType->ListConfigurationVersionsForXSD(pXSD2->GetUUID());
			
			assertTrue(pIterator1->Count() == 2, "XSD1 should have 2 versions");
			assertTrue(pIterator2->Count() == 1, "XSD2 should have 1 version");
		}

		void testFindVersionByUUID()
		{
			auto fixture = createFixture("find_ver_uuid");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/findveruuid/v1", "Find Version UUID Test");
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			auto pVersion = pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), getCurrentTimestampUTC());
			
			std::string sVersionUUID = pVersion->GetVersionUUID();
			
			auto pFound = pConfigType->FindConfigurationVersionByUUID(sVersionUUID);
			
			assertAssigned(pFound.get(), "Version should be found by UUID");
			assertTrue(pFound->GetVersionUUID() == sVersionUUID, "Found version UUID should match");
		}

		void testGetLatestVersion()
		{
			auto fixture = createFixture("latest_ver");
			
			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/latestver/v1", "Latest Version Test");
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			
			// Create a single version and verify we can get it as "latest"
			auto pVersion = pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), getCurrentTimestampUTC());
			
			auto pLatest = pConfigType->GetLatestConfigurationVersion();
			
			assertAssigned(pLatest.get(), "Latest version should be returned");
			assertFalse(pLatest->GetVersionUUID().empty(), "Latest version should have UUID");
			
			// Check we can list all versions
			auto pIterator = pConfigType->ListAllConfigurationVersions();
			assertTrue(pIterator->Count() >= 1, "Should have at least 1 version");
		}

		void testVersionDefaultName()
		{
			auto fixture = createFixture("ver_default_name");

			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/verdefaultname/v1", "Version Default Name Test");
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			auto pVersion = pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), getCurrentTimestampUTC());

			assertTrue(pVersion->GetName() == "Default configuration", "Default version should be named 'Default configuration'");

			auto pFound = pConfigType->FindConfigurationVersionByUUID(pVersion->GetVersionUUID());
			assertAssigned(pFound.get(), "Default version should be found by UUID");
			assertTrue(pFound->GetName() == "Default configuration", "Stored default version name should match");
		}

		void testVersionCreateNamed()
		{
			auto fixture = createFixture("ver_create_named");

			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/vercreatenamed/v1", "Version Create Named Test");
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			auto pDefaultVersion = pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), getCurrentTimestampUTC());

			auto pNewVersion = pDefaultVersion->CreateNewVersion(getSimpleXML(), AMCCommon::CUtils::createUUID(), "  Tuned recoater speed  ");
			assertTrue(pNewVersion->GetName() == "Tuned recoater speed", "New version name should be trimmed");
			assertTrue(pNewVersion->GetNumericVersion() == pDefaultVersion->GetNumericVersion() + 1, "Version numbers continue within the type");

			auto pFound = pConfigType->FindConfigurationVersionByUUID(pNewVersion->GetVersionUUID());
			assertAssigned(pFound.get(), "New version should be found by UUID");
			assertTrue(pFound->GetName() == "Tuned recoater speed", "Stored version name should match");

			bool bFoundInList = false;
			auto pIterator = pConfigType->ListConfigurationVersionsForXSD(pXSD->GetUUID());
			while (pIterator->MoveNext()) {
				auto pListedVersion = pIterator->GetCurrent();
				if (pListedVersion->GetVersionUUID() == pNewVersion->GetVersionUUID()) {
					assertTrue(pListedVersion->GetName() == "Tuned recoater speed", "Listed version name should match");
					bFoundInList = true;
				}
			}
			assertTrue(bFoundInList, "New version should be listed");
		}

		void testVersionRejectEmptyName()
		{
			auto fixture = createFixture("ver_reject_name");

			auto pConfigType = fixture.m_pDataModel->CreateConfigurationType("http://test.schema/verrejectname/v1", "Version Reject Name Test");
			auto pXSD = pConfigType->RegisterNewXSD(getSimpleXSD(), 1);
			auto pDefaultVersion = pConfigType->CreateDefaultConfiguration(pXSD->GetUUID(), getSimpleXML(), getCurrentTimestampUTC());

			for (auto sInvalidName : { std::string(""), std::string("   "), std::string(257, 'x') }) {
				bool bThrown = false;
				try {
					pDefaultVersion->CreateNewVersion(getSimpleXML(), AMCCommon::CUtils::createUUID(), sInvalidName);
				}
				catch (LibMCData::ELibMCDataException&) {
					bThrown = true;
				}
				assertTrue(bThrown, "Creating a version with an empty or too long name should fail");
			}

			auto pIterator = pConfigType->ListAllConfigurationVersions();
			assertTrue(pIterator->Count() == 1, "No version should have been created");
		}
	};

}

#endif // __AMCTEST_UNITTEST_LIBMCDATA_MACHINECONFIG
