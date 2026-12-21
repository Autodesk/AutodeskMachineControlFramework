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
			registerTest("PlanEmptyLineage", "A lineage without edits starts from the defaults", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testPlanEmptyLineage, this));
			registerTest("PlanNewestVersion", "The newest readable edit is current and is migrated if it has an older schema", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testPlanNewestVersion, this));
			registerTest("PlanNewerSchema", "Versions of a newer schema are not read", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testPlanNewerSchema, this));
			registerTest("PlanOlderEditAfterNewerEdit", "An edit of older software is migrated onto the newest version of the runtime schema", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testPlanOlderEditAfterNewerEdit, this));
			registerTest("PlanRejectsSchemaZero", "Schema version 0 is rejected", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testPlanRejectsSchemaZero, this));
			registerTest("TransferLeaves", "Leaves are copied into another schema with migration steps", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testTransferLeaves, this));
			registerTest("TransferChangedLeavesOnly", "With a change base only changed leaves are copied", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testTransferChangedLeavesOnly, this));
			registerTest("RegistryMigrationSteps", "Migration steps are selected by schema version range", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ConfigurationLineage::testRegistryMigrationSteps, this));
		}

		void initializeTests() override {
		}

	private:

		static AMC::sLineageVersion makeVersion(const std::string& sUUID, uint32_t nVersionNumber, uint32_t nSchemaVersion, bool bIsDefault = false)
		{
			AMC::sLineageVersion version;
			version.m_sUUID = sUUID;
			version.m_nVersionNumber = nVersionNumber;
			version.m_nSchemaVersion = nSchemaVersion;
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
			auto plan = AMC::CConfigurationLineage::planOpening(1, {});
			assertTrue(plan.m_Action == AMC::eLineageAction::UseDefaults, "no versions");
			assertTrue(plan.m_sSourceUUID.empty(), "no source");

			plan = AMC::CConfigurationLineage::planOpening(1, { makeVersion("d1", 1, 1, true) });
			assertTrue(plan.m_Action == AMC::eLineageAction::UseVersion, "the default version of the runtime schema is used");
			assertTrue(plan.m_sSourceUUID == "d1", "the default version is the source");
		}

		void testPlanNewestVersion()
		{
			std::vector<AMC::sLineageVersion> versions = {
				makeVersion("d1", 1, 1, true),
				makeVersion("a", 2, 1),
				makeVersion("b", 3, 1)
			};

			auto plan = AMC::CConfigurationLineage::planOpening(1, versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::UseVersion, "a version of the runtime schema is used as it is");
			assertTrue(plan.m_sSourceUUID == "b", "the newest version is current");

			// Registering schema 2 creates its default version, which must not hide the edits of schema 1.
			versions.push_back(makeVersion("d2", 4, 2, true));
			plan = AMC::CConfigurationLineage::planOpening(2, versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::Migrate, "an older newest edit is migrated");
			assertTrue(plan.m_sSourceUUID == "b", "the newest edit is the source");
			assertTrue(plan.m_sBaseUUID == "d2", "the defaults of the runtime schema are the base");
			assertTrue(plan.m_sChangeBaseUUID == "d1", "only changes to the defaults of the source schema are carried over");

			// Once migrated, the runtime schema has the newest edit.
			versions.push_back(makeVersion("c", 5, 2));
			plan = AMC::CConfigurationLineage::planOpening(2, versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::UseVersion, "the migrated version is used");
			assertTrue(plan.m_sSourceUUID == "c", "the migrated version is current");

			// Older software keeps working with its own newest version.
			plan = AMC::CConfigurationLineage::planOpening(1, versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::UseVersion, "older software ignores newer schemas");
			assertTrue(plan.m_sSourceUUID == "b", "older software uses its newest version");
		}

		void testPlanNewerSchema()
		{
			std::vector<AMC::sLineageVersion> versions = { makeVersion("n", 1, 3) };
			auto plan = AMC::CConfigurationLineage::planOpening(2, versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::UseDefaults, "versions of newer software can not be read");
			assertTrue(plan.m_sSourceUUID.empty(), "no source");

			versions.push_back(makeVersion("a", 2, 1));
			versions.push_back(makeVersion("m", 3, 3));
			plan = AMC::CConfigurationLineage::planOpening(2, versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::Migrate, "the newest readable version is used");
			assertTrue(plan.m_sSourceUUID == "a", "versions of newer software are skipped");
			assertTrue(plan.m_sBaseUUID.empty(), "without a version of the runtime schema, the defaults are the base");
			assertTrue(plan.m_sChangeBaseUUID.empty(), "without a default version, all leaves are carried over");
		}

		void testPlanOlderEditAfterNewerEdit()
		{
			// Older software saved "c" after software of schema 2 had saved "b".
			std::vector<AMC::sLineageVersion> versions = {
				makeVersion("d1", 1, 1, true),
				makeVersion("a", 2, 1),
				makeVersion("d2", 3, 2, true),
				makeVersion("b", 4, 2),
				makeVersion("c", 5, 1)
			};

			auto plan = AMC::CConfigurationLineage::planOpening(2, versions);
			assertTrue(plan.m_Action == AMC::eLineageAction::Migrate, "the newer edit of older software is migrated");
			assertTrue(plan.m_sSourceUUID == "c", "the newest edit is the source");
			assertTrue(plan.m_sBaseUUID == "b", "settings that only schema 2 knows keep the values of its newest version");
			assertTrue(plan.m_sChangeBaseUUID == "d1", "only changed leaves are carried over");
		}

		void testPlanRejectsSchemaZero()
		{
			bool bThrown = false;
			try {
				AMC::CConfigurationLineage::planOpening(0, {});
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
