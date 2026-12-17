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

#ifndef __AMCTEST_UNITTEST_CONFIGURATIONLINEAGE
#define __AMCTEST_UNITTEST_CONFIGURATIONLINEAGE

#include "amc_unittests.hpp"
#include "amc_configurationlineage.hpp"
#include "amc_configurationregistry.hpp"
#include "amc_xmldocument.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace AMCUnitTest {

	class CUnitTestGroup_ConfigurationLineage : public CUnitTestGroup {
	public:
		std::string getTestGroupName() override {
			return "ConfigurationLineage";
		}

		void registerTests() override {
			registerTest("PlanEmptyLineage", "A lineage without versions starts from the defaults", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testPlanEmptyLineage, this));
			registerTest("PlanFirstOpening", "Opening a branch for the first time carries over the newest version", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testPlanFirstOpening, this));
			registerTest("PlanNewerSchema", "Versions of a newer schema are only carried over if this schema can read them", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testPlanNewerSchema, this));
			registerTest("PlanElevateFromOlderBranch", "A newer edit on an older branch is elevated once, relative to its last elevation", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testPlanElevateFromOlderBranch, this));
			registerTest("PlanRejectsSchemaZero", "Schema version 0 is rejected", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testPlanRejectsSchemaZero, this));
			registerTest("TransferLeaves", "Leaves are copied into another schema with migration steps", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testTransferLeaves, this));
			registerTest("TransferChangedLeavesOnly", "With a change base only changed leaves are copied", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testTransferChangedLeavesOnly, this));
			registerTest("RegistryMigrationSteps", "Migration steps are selected by schema version range", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testRegistryMigrationSteps, this));
		}

		void initializeTests() override {
		}

	private:

		static AMC::sLineageVersion makeVersion(const std::string& sUUID, uint32_t nVersionNumber, uint32_t nSchemaVersion, const std::string& sParentUUID, const std::string& sElevatedFromUUID = "", bool bIsDefault = false, uint32_t nMinReaderVersion = 0)
		{
			AMC::sLineageVersion version;
			version.m_sUUID = sUUID;
			version.m_nVersionNumber = nVersionNumber;
			version.m_nSchemaVersion = nSchemaVersion;
			version.m_nMinReaderVersion = (nMinReaderVersion == 0) ? nSchemaVersion : nMinReaderVersion;
			version.m_sParentUUID = sParentUUID;
			version.m_sElevatedFromUUID = sElevatedFromUUID;
			version.m_bIsDefault = bIsDefault;
			return version;
		}

		// Serialized leaf of a configuration document, or "" if the path is no leaf.
		static std::string getLeaf(const std::string& sXML, const std::string& sPath)
		{
			auto pDocument = std::make_shared<AMC::CXMLDocumentInstance>();
			pDocument->parseXMLString(sXML);
			auto leaves = AMC::CConfigurationLineage::collectLeaves(pDocument.get());
			auto iLeaf = leaves.find(sPath);
			if (iLeaf == leaves.end())
				return "";
			return AMC::CConfigurationLineage::serializeLeaf(iLeaf->second.get());
		}

		static bool containsPath(const std::vector<std::string>& paths, const std::string& sPath)
		{
			return std::find(paths.begin(), paths.end(), sPath) != paths.end();
		}

		void testPlanEmptyLineage()
		{
			auto plan = AMC::CConfigurationLineage::planBranchOpening(1, "", {});
			assertTrue(plan.m_Action == AMC::eLineageAction::UseDefaults, "no versions");

			// Generated defaults are never carried over.
			plan = AMC::CConfigurationLineage::planBranchOpening(2, "", { makeVersion("d1", 1, 1, "", "", true) });
			assertTrue(plan.m_Action == AMC::eLineageAction::UseDefaults, "only a default version");
			assertTrue(plan.m_sSourceUUID.empty(), "no source");
		}

		void testPlanFirstOpening()
		{
			std::vector<AMC::sLineageVersion> versions = {
				makeVersion("d1", 1, 1, "", "", true),
				makeVersion("a", 2, 1, "d1")
			};

			auto plan = AMC::CConfigurationLineage::planBranchOpening(2, "", versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::ElevateIntoDefaults, "an older newest version is elevated onto the defaults");
			assertTrue(plan.m_sSourceUUID == "a", "the newest version is the source");

			plan = AMC::CConfigurationLineage::planBranchOpening(1, "", versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::AdoptAsHead, "a version of the same schema becomes the head");
			assertTrue(plan.m_sSourceUUID == "a", "the newest version is adopted");
		}

		void testPlanNewerSchema()
		{
			// Version 3 can be read by software of schema 2, version 4 can not.
			std::vector<AMC::sLineageVersion> readable = { makeVersion("n", 1, 3, "", "", false, 2) };
			auto plan = AMC::CConfigurationLineage::planBranchOpening(2, "", readable);
			assertTrue(plan.m_Action == AMC::eLineageAction::DeriveIntoDefaults, "a readable newer version is derived");
			assertTrue(plan.m_sSourceUUID == "n", "the newer version is the source");

			std::vector<AMC::sLineageVersion> unreadable = { makeVersion("n", 1, 4, "", "", false, 3) };
			plan = AMC::CConfigurationLineage::planBranchOpening(2, "", unreadable);
			assertTrue(plan.m_Action == AMC::eLineageAction::UseDefaults, "an unreadable newer version is ignored");
			assertTrue(plan.m_sSourceUUID.empty(), "no source");
		}

		void testPlanElevateFromOlderBranch()
		{
			// Software of schema 2 opened its branch by elevating "a" (schema 1) into "b".
			std::vector<AMC::sLineageVersion> versions = {
				makeVersion("d1", 1, 1, "", "", true),
				makeVersion("a", 2, 1, "d1"),
				makeVersion("d2", 3, 2, "", "", true),
				makeVersion("b", 4, 2, "d2", "a")
			};

			auto plan = AMC::CConfigurationLineage::planBranchOpening(2, "b", versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::UseHead, "nothing new on the older branch");

			// Older software edits its own branch leaf.
			versions.push_back(makeVersion("c", 5, 1, "a"));
			plan = AMC::CConfigurationLineage::planBranchOpening(2, "b", versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::ElevateIntoHead, "the newer edit is elevated");
			assertTrue(plan.m_sSourceUUID == "c", "the edit is the source");
			assertTrue(plan.m_sChangeBaseUUID == "a", "only changes since the last elevation are carried over");

			// Once elevated, it is not elevated again.
			versions.push_back(makeVersion("e", 6, 2, "b", "c"));
			plan = AMC::CConfigurationLineage::planBranchOpening(2, "e", versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::UseHead, "an elevated version is not elevated twice");

			// A version that older software restored from this branch carries no changes of its own.
			versions.push_back(makeVersion("f", 7, 1, "c", "e"));
			plan = AMC::CConfigurationLineage::planBranchOpening(2, "e", versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::UseHead, "a version derived from this branch is no edit");

			// The older branch keeps using its own leaf.
			plan = AMC::CConfigurationLineage::planBranchOpening(1, "f", versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::UseHead, "older software stays on its branch");
		}

		void testPlanRejectsSchemaZero()
		{
			bool bThrown = false;
			try {
				AMC::CConfigurationLineage::planBranchOpening(0, "", {});
			}
			catch (std::exception&) {
				bThrown = true;
			}
			assertTrue(bThrown, "schema version 0 throws");
		}

		void testTransferLeaves()
		{
			std::string sSourceXML = R"(<?xml version="1.0" encoding="UTF-8"?>
<Configuration xmlns="urn:unittest.lineage.v1" Version="1">
  <Process>
    <Speed value="10"/>
    <Temp value="20"/>
  </Process>
  <Old>
    <Gone value="1"/>
  </Old>
  <Curve>
    <Point x="0" y="1"/>
    <Point x="1" y="2"/>
  </Curve>
</Configuration>)";

			std::string sBaseXML = R"(<?xml version="1.0" encoding="UTF-8"?>
<Configuration xmlns="urn:unittest.lineage.v2" Version="2">
  <Process>
    <Speed value="0"/>
    <Temperature value="0"/>
  </Process>
  <Curve>
    <Point x="0" y="0"/>
  </Curve>
  <New value="5"/>
</Configuration>)";

			std::vector<AMC::sConfigurationMigrationStep> steps(2);
			steps[0].m_nTargetSchemaVersion = 2;
			steps[0].m_Type = AMC::eConfigurationMigrationStepType::Move;
			steps[0].m_sPath = "Process/Temp";
			steps[0].m_sTargetPath = "Process/Temperature";
			steps[1].m_nTargetSchemaVersion = 2;
			steps[1].m_Type = AMC::eConfigurationMigrationStepType::LinearConversion;
			steps[1].m_sPath = "Process/Temperature";
			steps[1].m_dFactor = 2.0;
			steps[1].m_dOffset = 1.0;

			std::vector<std::string> transferredPaths;
			std::string sResultXML = AMC::CConfigurationLineage::transferLeaves(sSourceXML, "", sBaseXML, steps, transferredPaths);

			assertTrue(transferredPaths.size() == 3, "three leaves are transferred");
			assertTrue(containsPath(transferredPaths, "Process/Speed"), "unchanged path");
			assertTrue(containsPath(transferredPaths, "Process/Temperature"), "moved path");
			assertTrue(containsPath(transferredPaths, "Curve"), "list leaf");
			assertFalse(containsPath(transferredPaths, "Old/Gone"), "a leaf without target is dropped");

			assertTrue(getLeaf(sResultXML, "Process/Speed") == "<Speed value=\"10\"></Speed>", "value is copied");
			assertTrue(getLeaf(sResultXML, "Process/Temperature") == "<Temperature value=\"41\"></Temperature>", "value is moved and converted");
			assertTrue(getLeaf(sResultXML, "Curve") == "<Curve><Point x=\"0\" y=\"1\"></Point><Point x=\"1\" y=\"2\"></Point></Curve>", "a list is copied as a whole");
			assertTrue(getLeaf(sResultXML, "New") == "<New value=\"5\"></New>", "a leaf missing in the source keeps its default");
			assertTrue(getLeaf(sResultXML, "Old/Gone").empty(), "the dropped leaf is not added");
			assertTrue(sResultXML.find("urn:unittest.lineage.v1") == std::string::npos, "the result has the namespace of the base");
		}

		void testTransferChangedLeavesOnly()
		{
			std::string sChangeBaseXML = R"(<?xml version="1.0" encoding="UTF-8"?>
<Configuration xmlns="urn:unittest.lineage.v1" Version="1">
  <Process>
    <Speed value="10"/>
    <Temp value="15"/>
  </Process>
</Configuration>)";

			std::string sSourceXML = R"(<?xml version="1.0" encoding="UTF-8"?>
<Configuration xmlns="urn:unittest.lineage.v1" Version="1">
  <Process>
    <Speed value="10"/>
    <Temp value="20"/>
  </Process>
</Configuration>)";

			// The head of the newer branch was edited after the last elevation.
			std::string sHeadXML = R"(<?xml version="1.0" encoding="UTF-8"?>
<Configuration xmlns="urn:unittest.lineage.v2" Version="2">
  <Process>
    <Speed value="99"/>
    <Temperature value="15"/>
  </Process>
</Configuration>)";

			std::vector<AMC::sConfigurationMigrationStep> steps(1);
			steps[0].m_nTargetSchemaVersion = 2;
			steps[0].m_Type = AMC::eConfigurationMigrationStepType::Move;
			steps[0].m_sPath = "Process/Temp";
			steps[0].m_sTargetPath = "Process/Temperature";

			std::vector<std::string> transferredPaths;
			std::string sResultXML = AMC::CConfigurationLineage::transferLeaves(sSourceXML, sChangeBaseXML, sHeadXML, steps, transferredPaths);

			assertTrue(transferredPaths.size() == 1, "only the changed leaf is transferred");
			assertTrue(getLeaf(sResultXML, "Process/Temperature") == "<Temperature value=\"20\"></Temperature>", "the change is carried over");
			assertTrue(getLeaf(sResultXML, "Process/Speed") == "<Speed value=\"99\"></Speed>", "the edit on the newer branch is kept");
		}

		void testRegistryMigrationSteps()
		{
			AMC::CConfigurationRegistry registry;
			const std::string sSchema = "com.autodesk.unittest.lineage";

			for (uint32_t nTarget : { 2u, 3u, 4u }) {
				AMC::sConfigurationMigrationStep step;
				step.m_nTargetSchemaVersion = nTarget;
				step.m_sPath = "From" + std::to_string(nTarget);
				step.m_sTargetPath = "To" + std::to_string(nTarget);
				registry.addMigrationStep(sSchema, step);
			}

			auto steps = registry.getMigrationSteps(sSchema, 1, 3);
			assertTrue(steps.size() == 2, "steps to versions 2 and 3");
			assertTrue((steps[0].m_nTargetSchemaVersion == 2) && (steps[1].m_nTargetSchemaVersion == 3), "steps are ordered by target version");

			assertTrue(registry.getMigrationSteps(sSchema, 3, 3).empty(), "no steps within one version");
			assertTrue(registry.getMigrationSteps(sSchema, 3, 4).size() == 1, "step to version 4");
			assertTrue(registry.getMigrationSteps("com.autodesk.unittest.other", 1, 4).empty(), "steps are per schema");

			registry.setRuntimeSchemaVersion(sSchema, 4);
			assertTrue(registry.getRuntimeSchemaVersion(sSchema) == 4, "runtime schema version is stored");
			assertTrue(registry.getRuntimeSchemaVersion("com.autodesk.unittest.other") == 0, "unknown schema has version 0");
		}

	};

}

#endif // __AMCTEST_UNITTEST_CONFIGURATIONLINEAGE
