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


#ifndef __AMCTEST_UNITTEST_TOOLPATHWAITTIMES
#define __AMCTEST_UNITTEST_TOOLPATHWAITTIMES


#include "amc_unittests.hpp"
#include "amc_toolpathlayerdata.hpp"
#include "common_utils.hpp"

#include <cmath>
#include <functional>
#include <vector>

#define __TOOLPATHWAITTIMES_STRINGIZE(x) #x
#define __TOOLPATHWAITTIMES_STRINGIZE_VALUE_OF(x) __TOOLPATHWAITTIMES_STRINGIZE(x)


namespace AMCUnitTest {

	class CUnitTestGroup_ToolpathWaitTimes : public CUnitTestGroup {
	public:

		std::string getTestGroupName() override {
			return "ToolpathWaitTimes";
		}

		void registerTests() override {
			registerTest("ValueNames", "PreWaitTime and PostWaitTime map to the specified profile value names", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ToolpathWaitTimes::testValueNames, this));
			registerTest("NominalValues", "Wait times are read from prewaittime and postwaittime", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ToolpathWaitTimes::testNominalValues, this));
			registerTest("NoValues", "Profiles without wait times return 0", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ToolpathWaitTimes::testNoValues, this));
			registerTest("LegacyFallback", "predelay and postdelay are only used without prewaittime and postwaittime", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ToolpathWaitTimes::testLegacyFallback, this));
			registerTest("PolylineModifiers", "Modified wait times take the first and last polyline point", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ToolpathWaitTimes::testPolylineModifiers, this));
			registerTest("LoopModifiers", "The modified post wait time of a loop takes its closing point", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ToolpathWaitTimes::testLoopModifiers, this));
			registerTest("HatchModifiers", "Modified wait times take the first point of the first hatch and the last point of the last hatch", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ToolpathWaitTimes::testHatchModifiers, this));
			registerTest("ModifierWithoutFactors", "Segments without factors use the nominal wait times", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ToolpathWaitTimes::testModifierWithoutFactors, this));
		}

		void initializeTests() override {
		}

	private:

		Lib3MF::PWrapper m_pWrapper;

		typedef std::function<void(Lib3MF::PToolpathProfile)> ProfileSetup;
		typedef std::function<void(Lib3MF::PToolpathLayerData, uint32_t nProfileID, uint32_t nPartID)> SegmentWriter;

		bool nearlyEqual(const double a, const double b, const double epsilon = 1.0e-6)
		{
			return std::abs(a - b) < epsilon;
		}

		Lib3MF::PWrapper getWrapper()
		{
			if (m_pWrapper.get() == nullptr) {
				std::string sGitHash = __TOOLPATHWAITTIMES_STRINGIZE_VALUE_OF(__GITHASH);
#ifdef _WIN32
				std::string sLibraryName = sGitHash + "_core_lib3mf.dll";
#else
				std::string sLibraryName = sGitHash + "_core_lib3mf.so";
#endif
				// Unit tests run from the build directory or from its Output folder.
				std::string sLibraryPath = "Output/" + sLibraryName;
				if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(sLibraryPath))
					sLibraryPath = sLibraryName;
				if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(sLibraryPath))
					throw std::runtime_error("lib3mf library not found: " + sLibraryName);

				m_pWrapper = Lib3MF::CWrapper::loadLibrary(sLibraryPath);
			}
			return m_pWrapper;
		}

		// Writes a layer with one profile and the given segments, reads it back and returns the layer data.
		AMC::PToolpathLayerData roundtrip(ProfileSetup setupProfile, SegmentWriter writeSegments)
		{
			auto pWrapper = getWrapper();

			auto pModel = pWrapper->CreateModel();
			auto pWriter = pModel->QueryWriter("3mf");

			std::vector<Lib3MF::sPosition> vertices(4);
			vertices[0].m_Coordinates[0] = 0.0f; vertices[0].m_Coordinates[1] = 0.0f; vertices[0].m_Coordinates[2] = 0.0f;
			vertices[1].m_Coordinates[0] = 10.0f; vertices[1].m_Coordinates[1] = 0.0f; vertices[1].m_Coordinates[2] = 0.0f;
			vertices[2].m_Coordinates[0] = 0.0f; vertices[2].m_Coordinates[1] = 10.0f; vertices[2].m_Coordinates[2] = 0.0f;
			vertices[3].m_Coordinates[0] = 0.0f; vertices[3].m_Coordinates[1] = 0.0f; vertices[3].m_Coordinates[2] = 10.0f;
			std::vector<Lib3MF::sTriangle> triangles(4);
			triangles[0].m_Indices[0] = 0; triangles[0].m_Indices[1] = 2; triangles[0].m_Indices[2] = 1;
			triangles[1].m_Indices[0] = 0; triangles[1].m_Indices[1] = 1; triangles[1].m_Indices[2] = 3;
			triangles[2].m_Indices[0] = 1; triangles[2].m_Indices[1] = 2; triangles[2].m_Indices[2] = 3;
			triangles[3].m_Indices[0] = 2; triangles[3].m_Indices[1] = 0; triangles[3].m_Indices[2] = 3;

			auto pMesh = pModel->AddMeshObject();
			pMesh->SetGeometry(vertices, triangles);
			auto pBuildItem = pModel->AddBuildItem(pMesh.get(), pWrapper->GetIdentityTransform());

			auto pToolpath = pModel->AddToolpath(0.001);
			auto pProfile = pToolpath->AddProfile("waittimes");
			pProfile->SetParameterDoubleValue("", "laserpower", 100.0);
			pProfile->SetParameterDoubleValue("", "laserspeed", 1000.0);
			setupProfile(pProfile);

			auto pLayer = pToolpath->AddLayer(1000, "/Toolpath/layer0.xml", pWriter.get());
			uint32_t nProfileID = pLayer->RegisterProfile(pProfile.get());
			uint32_t nPartID = pLayer->RegisterBuildItem(pBuildItem.get());
			writeSegments(pLayer, nProfileID, nPartID);
			pLayer->Finish();

			std::vector<Lib3MF_uint8> buffer;
			pWriter->WriteToBuffer(buffer);

			auto pReadModel = pWrapper->CreateModel();
			auto pReader = pReadModel->QueryReader("3mf");
			pReader->ReadFromBuffer(buffer);

			auto pIterator = pReadModel->GetToolpaths();
			assertTrue(pIterator->MoveNext(), "model has a toolpath");
			auto pReadToolpath = pIterator->GetCurrentToolpath();
			assertTrue(pReadToolpath->GetLayerCount() == 1, "toolpath has one layer");

			return std::make_shared<AMC::CToolpathLayerData>(pReadToolpath, pReadToolpath->ReadLayerData(0), 0.001, 1000, "waittimes", std::vector<AMC::PToolpathCustomSegmentAttribute>(), std::set<std::string>());
		}

		static std::vector<Lib3MF::sPosition2D> makePoints()
		{
			std::vector<Lib3MF::sPosition2D> points(3);
			points[0].m_Coordinates[0] = 0.0f; points[0].m_Coordinates[1] = 0.0f;
			points[1].m_Coordinates[0] = 1000.0f; points[1].m_Coordinates[1] = 0.0f;
			points[2].m_Coordinates[0] = 1000.0f; points[2].m_Coordinates[1] = 1000.0f;
			return points;
		}

		static std::vector<Lib3MF::sHatch2D> makeHatches()
		{
			std::vector<Lib3MF::sHatch2D> hatches(2);
			for (size_t nIndex = 0; nIndex < hatches.size(); nIndex++) {
				hatches[nIndex].m_Point1Coordinates[0] = 0.0;
				hatches[nIndex].m_Point1Coordinates[1] = 100.0 * nIndex;
				hatches[nIndex].m_Point2Coordinates[0] = 1000.0;
				hatches[nIndex].m_Point2Coordinates[1] = 100.0 * nIndex;
				hatches[nIndex].m_Tag = 0;
			}
			return hatches;
		}

		static void writePolyline(Lib3MF::PToolpathLayerData pLayer, uint32_t nProfileID, uint32_t nPartID)
		{
			pLayer->WritePolylineInModelUnits(nProfileID, nPartID, makePoints());
		}

		static void writePolylineAndHatches(Lib3MF::PToolpathLayerData pLayer, uint32_t nProfileID, uint32_t nPartID)
		{
			pLayer->WritePolylineInModelUnits(nProfileID, nPartID, makePoints());
			pLayer->WriteHatchDataInModelUnits(nProfileID, nPartID, makeHatches());
		}

		void assertWaitTimes(AMC::PToolpathLayerData pLayerData, uint32_t nSegmentIndex, double dExpectedPre, double dExpectedPost, const std::string& sContext)
		{
			double dPreWaitTime = -1.0;
			double dPostWaitTime = -1.0;
			pLayerData->getSegmentWaitTimes(nSegmentIndex, dPreWaitTime, dPostWaitTime);
			assertTrue(nearlyEqual(dPreWaitTime, dExpectedPre), sContext + ": pre wait time " + std::to_string(dPreWaitTime) + " != " + std::to_string(dExpectedPre));
			assertTrue(nearlyEqual(dPostWaitTime, dExpectedPost), sContext + ": post wait time " + std::to_string(dPostWaitTime) + " != " + std::to_string(dExpectedPost));
		}

		void testValueNames()
		{
			assertTrue(AMC::CToolpathLayerData::getValueNameByType(LibMCEnv::eToolpathProfileValueType::PreWaitTime) == "prewaittime");
			assertTrue(AMC::CToolpathLayerData::getValueNameByType(LibMCEnv::eToolpathProfileValueType::PostWaitTime) == "postwaittime");
		}

		void testNominalValues()
		{
			auto pLayerData = roundtrip([](Lib3MF::PToolpathProfile pProfile) {
				pProfile->SetParameterDoubleValue("", "prewaittime", 250.0);
				pProfile->SetParameterDoubleValue("", "postwaittime", 1000.5);
			}, writePolylineAndHatches);

			assertTrue(pLayerData->getSegmentCount() == 2, "two segments");
			assertWaitTimes(pLayerData, 0, 250.0, 1000.5, "polyline");
			assertWaitTimes(pLayerData, 1, 250.0, 1000.5, "hatch");
		}

		void testNoValues()
		{
			auto pLayerData = roundtrip([](Lib3MF::PToolpathProfile pProfile) {
			}, writePolylineAndHatches);

			assertWaitTimes(pLayerData, 0, 0.0, 0.0, "polyline");
			assertWaitTimes(pLayerData, 1, 0.0, 0.0, "hatch");
		}

		void testLegacyFallback()
		{
			auto pLegacyLayerData = roundtrip([](Lib3MF::PToolpathProfile pProfile) {
				pProfile->SetParameterDoubleValue("", "predelay", 30.0);
				pProfile->SetParameterDoubleValue("", "postdelay", 40.0);
			}, writePolyline);
			assertWaitTimes(pLegacyLayerData, 0, 30.0, 40.0, "legacy only");

			auto pMixedLayerData = roundtrip([](Lib3MF::PToolpathProfile pProfile) {
				pProfile->SetParameterDoubleValue("", "predelay", 30.0);
				pProfile->SetParameterDoubleValue("", "postdelay", 40.0);
				pProfile->SetParameterDoubleValue("", "prewaittime", 300.0);
			}, writePolyline);
			assertWaitTimes(pMixedLayerData, 0, 300.0, 40.0, "prewaittime wins over predelay");
		}

		void testPolylineModifiers()
		{
			auto pLayerData = roundtrip([](Lib3MF::PToolpathProfile pProfile) {
				pProfile->SetParameterDoubleValue("", "prewaittime", 200.0);
				pProfile->SetParameterDoubleValue("", "postwaittime", 200.0);
				pProfile->AddModifier("", "prewaittime", Lib3MF::eToolpathProfileModificationType::LinearModification, Lib3MF::eToolpathProfileModificationFactor::FactorF, 100.0, 300.0);
				pProfile->AddModifier("", "postwaittime", Lib3MF::eToolpathProfileModificationType::LinearModification, Lib3MF::eToolpathProfileModificationFactor::FactorF, 0.0, 1000.0);
			}, [](Lib3MF::PToolpathLayerData pLayer, uint32_t nProfileID, uint32_t nPartID) {
				std::vector<double> factors = { 0.25, 0.5, 0.9 };
				pLayer->WritePolylineInModelUnitsWithLinearFactors(nProfileID, nPartID, makePoints(), Lib3MF::eToolpathProfileModificationFactor::FactorF, factors, factors);
			});

			assertWaitTimes(pLayerData, 0, 150.0, 900.0, "polyline");
		}

		void testLoopModifiers()
		{
			auto pLayerData = roundtrip([](Lib3MF::PToolpathProfile pProfile) {
				pProfile->SetParameterDoubleValue("", "prewaittime", 500.0);
				pProfile->SetParameterDoubleValue("", "postwaittime", 500.0);
				pProfile->AddModifier("", "prewaittime", Lib3MF::eToolpathProfileModificationType::LinearModification, Lib3MF::eToolpathProfileModificationFactor::FactorF, 0.0, 1000.0);
				pProfile->AddModifier("", "postwaittime", Lib3MF::eToolpathProfileModificationType::LinearModification, Lib3MF::eToolpathProfileModificationFactor::FactorF, 0.0, 1000.0);
			}, [](Lib3MF::PToolpathLayerData pLayer, uint32_t nProfileID, uint32_t nPartID) {
				std::vector<double> factors = { 0.2, 0.4, 0.6 };
				pLayer->WriteLoopInModelUnitsWithLinearFactors(nProfileID, nPartID, makePoints(), Lib3MF::eToolpathProfileModificationFactor::FactorF, factors, factors);
			});

			assertTrue(pLayerData->getSegmentPointCount(0) == 4, "loop stores its closing point");
			assertWaitTimes(pLayerData, 0, 200.0, 200.0, "loop");
		}

		void testHatchModifiers()
		{
			auto pLayerData = roundtrip([](Lib3MF::PToolpathProfile pProfile) {
				pProfile->SetParameterDoubleValue("", "prewaittime", 200.0);
				pProfile->SetParameterDoubleValue("", "postwaittime", 200.0);
				pProfile->AddModifier("", "prewaittime", Lib3MF::eToolpathProfileModificationType::LinearModification, Lib3MF::eToolpathProfileModificationFactor::FactorF, 100.0, 500.0);
				pProfile->AddModifier("", "postwaittime", Lib3MF::eToolpathProfileModificationType::LinearModification, Lib3MF::eToolpathProfileModificationFactor::FactorF, 100.0, 500.0);
			}, [](Lib3MF::PToolpathLayerData pLayer, uint32_t nProfileID, uint32_t nPartID) {
				std::vector<double> startFactors = { 0.5, 0.1 };
				std::vector<double> endFactors = { 0.0, 0.75 };
				pLayer->WriteHatchDataInModelUnitsWithLinearFactors(nProfileID, nPartID, makeHatches(), startFactors, endFactors);
			});

			assertWaitTimes(pLayerData, 0, 300.0, 400.0, "hatch");
		}

		void testModifierWithoutFactors()
		{
			auto pLayerData = roundtrip([](Lib3MF::PToolpathProfile pProfile) {
				pProfile->SetParameterDoubleValue("", "prewaittime", 120.0);
				pProfile->SetParameterDoubleValue("", "postwaittime", 80.0);
				pProfile->AddModifier("", "prewaittime", Lib3MF::eToolpathProfileModificationType::LinearModification, Lib3MF::eToolpathProfileModificationFactor::FactorF, 0.0, 1000.0);
				pProfile->AddModifier("", "postwaittime", Lib3MF::eToolpathProfileModificationType::LinearModification, Lib3MF::eToolpathProfileModificationFactor::FactorG, 0.0, 1000.0);
			}, writePolylineAndHatches);

			assertWaitTimes(pLayerData, 0, 120.0, 80.0, "polyline");
			assertWaitTimes(pLayerData, 1, 120.0, 80.0, "hatch");
		}

	};

}

#endif // __AMCTEST_UNITTEST_TOOLPATHWAITTIMES
