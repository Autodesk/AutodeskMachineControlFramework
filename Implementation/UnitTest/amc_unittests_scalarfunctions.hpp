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

#ifndef __AMCTEST_UNITTEST_SCALARFUNCTIONS
#define __AMCTEST_UNITTEST_SCALARFUNCTIONS


#include "amc_unittests.hpp"
#include "amc_scalarfunction.hpp"
#include "amc_assetdefinition.hpp"
#include "amc_parametergroup.hpp"
#include "libmc_exceptiontypes.hpp"
#include "common_utils.hpp"
#include "common_chrono.hpp"

#include <cmath>
#include <functional>


namespace AMCUnitTest {

	class CUnitTestGroup_ScalarFunctions : public CUnitTestGroup {
	public:

		std::string getTestGroupName() override {
			return "ScalarFunctions";
		}

		void registerTests() override {
			registerTest("ScalarFunctionEvaluation", "Linear and step interpolation with clamp, linear and error extrapolation", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScalarFunctions::testScalarFunctionEvaluation, this));
			registerTest("ScalarFunctionInverse", "Inverse evaluation of strictly monotonic scalar functions", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScalarFunctions::testScalarFunctionInverse, this));
			registerTest("ScalarFunctionJSON", "Parsing, canonical JSON and basic rules", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScalarFunctions::testScalarFunctionJSON, this));
			registerTest("ScalarFunctionDeclarationRules", "Point limits, fixed set points, domain and monotonicity of a declaration", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScalarFunctions::testScalarFunctionDeclarationRules, this));
			registerTest("ScalarFunctionParameter", "Scalar function parameters validate and canonicalize their values", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScalarFunctions::testScalarFunctionParameter, this));
			registerTest("AssetDefinition", "Asset class names, accepted files and asset parameters", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScalarFunctions::testAssetDefinition, this));
		}

		void initializeTests() override {
		}

	private:

		static bool valuesAreClose(double dA, double dB)
		{
			return std::fabs(dA - dB) < 1.0E-9;
		}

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

		void assertThrowsMessage(std::function<void()> func, LibMCResult nExpectedCode, const std::string& sExpectedText, const std::string& sMessage)
		{
			bool bThrown = false;
			std::string sWhat;
			LibMCResult nCode = 0;
			try {
				func();
			}
			catch (ELibMCInterfaceException& E) {
				bThrown = true;
				nCode = E.getErrorCode();
				sWhat = E.what();
			}
			assertTrue(bThrown, sMessage + ": expected an exception");
			assertTrue(nCode == nExpectedCode, sMessage + ": unexpected error code " + std::to_string(nCode));
			assertTrue(sWhat.find(sExpectedText) != std::string::npos, sMessage + ": message '" + sWhat + "' does not contain '" + sExpectedText + "'");
		}

		static AMC::PScalarFunctionDefinition makeDefinition(AMC::eScalarFunctionInterpolation interpolation, AMC::eScalarFunctionExtrapolation extrapolation, const std::vector<AMC::sScalarFunctionPoint>& defaultPoints)
		{
			auto pDefinition = std::make_shared<AMC::CScalarFunctionDefinition>();
			pDefinition->setInterpolation(interpolation);
			pDefinition->setExtrapolation(extrapolation);
			pDefinition->setDefaultPoints(defaultPoints);
			return pDefinition;
		}

		// Same declaration as laser.powercalibration.laserpower in the VisioS config.xml.
		static AMC::PScalarFunctionDefinition makePowerCalibrationDefinition()
		{
			std::vector<double> powers = { 0, 1.27, 3.25, 4.90, 6.60, 8.08, 9.3, 10.3, 11.5, 12.3, 13, 13.6, 14.4, 14.8, 15.5, 15.9, 16.5, 16.8, 17.2, 17.5, 18 };
			std::vector<AMC::sScalarFunctionPoint> points;
			for (size_t nIndex = 0; nIndex < powers.size(); nIndex++)
				points.push_back({ (double)(nIndex * 5), powers[nIndex] });

			auto pDefinition = std::make_shared<AMC::CScalarFunctionDefinition>();
			pDefinition->setXLimits(true, 0.0, true, 100.0);
			pDefinition->setYLimits(true, 0.0, false, 0.0);
			pDefinition->setSpanXDomain(true);
			pDefinition->setFixedX(true);
			pDefinition->setPointLimits(21, 21);
			pDefinition->setMonotonicity(AMC::eScalarFunctionMonotonicity::StrictlyIncreasing, 0.0);
			pDefinition->setInterpolation(AMC::eScalarFunctionInterpolation::Linear);
			pDefinition->setExtrapolation(AMC::eScalarFunctionExtrapolation::Clamp);
			pDefinition->setUnits("%", "W");
			pDefinition->setDefaultPoints(points);
			return pDefinition;
		}

		void testScalarFunctionEvaluation()
		{
			std::vector<AMC::sScalarFunctionPoint> points = { { 0.0, 0.0 }, { 10.0, 10.0 }, { 20.0, 40.0 } };

			AMC::CScalarFunction clampedScalarFunction(points, makeDefinition(AMC::eScalarFunctionInterpolation::Linear, AMC::eScalarFunctionExtrapolation::Clamp, points));
			assertTrue(valuesAreClose(clampedScalarFunction.evaluate(5.0), 5.0), "linear interpolation in the first segment");
			assertTrue(valuesAreClose(clampedScalarFunction.evaluate(15.0), 25.0), "linear interpolation in the second segment");
			assertTrue(valuesAreClose(clampedScalarFunction.evaluate(20.0), 40.0), "evaluation at the last point");
			assertTrue(valuesAreClose(clampedScalarFunction.evaluate(-5.0), 0.0), "clamped below the domain");
			assertTrue(valuesAreClose(clampedScalarFunction.evaluate(30.0), 40.0), "clamped above the domain");

			AMC::CScalarFunction linearScalarFunction(points, makeDefinition(AMC::eScalarFunctionInterpolation::Linear, AMC::eScalarFunctionExtrapolation::Linear, points));
			assertTrue(valuesAreClose(linearScalarFunction.evaluate(-5.0), -5.0), "linear extrapolation below the domain");
			assertTrue(valuesAreClose(linearScalarFunction.evaluate(25.0), 55.0), "linear extrapolation above the domain");

			AMC::CScalarFunction stepScalarFunction(points, makeDefinition(AMC::eScalarFunctionInterpolation::Step, AMC::eScalarFunctionExtrapolation::Clamp, points));
			assertTrue(valuesAreClose(stepScalarFunction.evaluate(15.0), 10.0), "step interpolation holds the previous value");
			assertTrue(valuesAreClose(stepScalarFunction.evaluate(10.0), 10.0), "step interpolation at a point");

			AMC::CScalarFunction strictScalarFunction(points, makeDefinition(AMC::eScalarFunctionInterpolation::Linear, AMC::eScalarFunctionExtrapolation::Error, points));
			assertThrowsCode([&strictScalarFunction]() { strictScalarFunction.evaluate(20.5); }, LIBMC_ERROR_SCALARFUNCTIONVALUEOUTOFDOMAIN, "error extrapolation");

			AMC::CScalarFunction undeclaredScalarFunction(points, nullptr);
			assertTrue(valuesAreClose(undeclaredScalarFunction.evaluate(100.0), 40.0), "an undeclared scalar function clamps");

			double dMinX, dMaxX;
			undeclaredScalarFunction.getDomain(dMinX, dMaxX);
			assertTrue(valuesAreClose(dMinX, 0.0) && valuesAreClose(dMaxX, 20.0), "domain of the points");
		}

		void testScalarFunctionInverse()
		{
			auto pDefinition = makePowerCalibrationDefinition();
			AMC::CScalarFunction scalarFunction(pDefinition->getDefaultPoints(), pDefinition);
			assertTrue(scalarFunction.isInvertible(), "the power calibration is invertible");
			assertTrue(valuesAreClose(scalarFunction.evaluateInverse(13.0), 50.0), "inverse at a set point");
			assertTrue(valuesAreClose(scalarFunction.evaluateInverse(13.3), 52.5), "inverse between set points");
			assertTrue(valuesAreClose(scalarFunction.evaluateInverse(25.0), 100.0), "inverse clamped above the range");
			assertTrue(valuesAreClose(scalarFunction.evaluate(scalarFunction.evaluateInverse(7.5)), 7.5), "inverse round trip");

			std::vector<AMC::sScalarFunctionPoint> decreasingPoints = { { 0.0, 10.0 }, { 1.0, 5.0 }, { 2.0, 0.0 } };
			AMC::CScalarFunction decreasingScalarFunction(decreasingPoints, nullptr);
			assertTrue(decreasingScalarFunction.isInvertible(), "strictly decreasing points are invertible");
			assertTrue(valuesAreClose(decreasingScalarFunction.evaluateInverse(2.5), 1.5), "inverse of a decreasing scalar function");

			std::vector<AMC::sScalarFunctionPoint> flatPoints = { { 0.0, 1.0 }, { 1.0, 2.0 }, { 2.0, 2.0 } };
			AMC::CScalarFunction flatScalarFunction(flatPoints, nullptr);
			assertFalse(flatScalarFunction.isInvertible(), "a scalar function with a plateau is not invertible");
			assertThrowsCode([&flatScalarFunction]() { flatScalarFunction.evaluateInverse(1.5); }, LIBMC_ERROR_SCALARFUNCTIONNOTINVERTIBLE, "inverse of a non-invertible scalar function");
		}

		void testScalarFunctionJSON()
		{
			auto points = AMC::CScalarFunction::parseJSON("[[0, 0], [5, 1.27], [100, 18]]");
			assertTrue(points.size() == 3, "three points parsed");
			assertTrue(valuesAreClose(points[1].m_dX, 5.0) && valuesAreClose(points[1].m_dY, 1.27), "second point parsed");

			std::string sCanonical = AMC::CScalarFunction::canonicalizeJSON("[ [0,0] , [5.0, 1.270], [100, 18.0] ]", nullptr);
			assertTrue(sCanonical == AMC::CScalarFunction::canonicalizeJSON(sCanonical, nullptr), "canonical JSON is stable");
			auto reparsed = AMC::CScalarFunction::parseJSON(sCanonical);
			assertTrue(reparsed.size() == 3 && valuesAreClose(reparsed[2].m_dY, 18.0), "canonical JSON round trip");

			assertThrowsCode([]() { AMC::CScalarFunction::parseJSON("not json"); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "invalid JSON");
			assertThrowsCode([]() { AMC::CScalarFunction::parseJSON("{\"x\": 1}"); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "JSON object instead of an array");
			assertThrowsMessage([]() { AMC::CScalarFunction::parseJSON("[[0, 0], [1]]"); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "point 2", "incomplete pair");
			assertThrowsCode([]() { AMC::CScalarFunction::canonicalizeJSON("[]", nullptr); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "empty scalar function");
			assertThrowsMessage([]() { AMC::CScalarFunction::canonicalizeJSON("[[0, 0], [2, 1], [2, 3]]", nullptr); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "point 3", "x must be strictly increasing");
			assertThrowsMessage([]() { AMC::CScalarFunction::canonicalizeJSON("[[0, 0], [1, 1], [0.5, 3]]", nullptr); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "point 3", "x must not decrease");

			assertTrue(AMC::CScalarFunction::formatNumber(1.27) == "1.27", "formatNumber keeps short decimals");
			assertTrue(AMC::CScalarFunction::formatNumber(18.0) == "18", "formatNumber drops trailing zeros");
		}

		void testScalarFunctionDeclarationRules()
		{
			auto pDefinition = makePowerCalibrationDefinition();
			pDefinition->validatePoints(pDefinition->getDefaultPoints());

			auto points = pDefinition->getDefaultPoints();

			auto nonIncreasing = points;
			nonIncreasing[12].m_dY = 13.55;
			assertThrowsMessage([&]() { pDefinition->validatePoints(nonIncreasing); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "point 13", "power must increase at every set point");

			auto movedSetPoint = points;
			movedSetPoint[3].m_dX = 16.0;
			assertThrowsMessage([&]() { pDefinition->validatePoints(movedSetPoint); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "point 4", "set points are fixed");

			auto missingPoint = points;
			missingPoint.pop_back();
			assertThrowsCode([&]() { pDefinition->validatePoints(missingPoint); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "exactly 21 points are required");

			auto negativePower = points;
			negativePower[0].m_dY = -0.5;
			assertThrowsMessage([&]() { pDefinition->validatePoints(negativePower); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "point 1", "power below ymin");

			auto pSpanDefinition = std::make_shared<AMC::CScalarFunctionDefinition>();
			pSpanDefinition->setXLimits(true, 0.0, true, 10.0);
			pSpanDefinition->setSpanXDomain(true);
			pSpanDefinition->setDefaultPoints({ { 0.0, 0.0 }, { 10.0, 1.0 } });
			assertThrowsMessage([&]() { pSpanDefinition->validatePoints({ { 0.0, 0.0 }, { 9.0, 1.0 } }); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "last point", "spanxdomain needs the last point at xmax");

			auto pToleranceDefinition = std::make_shared<AMC::CScalarFunctionDefinition>();
			pToleranceDefinition->setMonotonicity(AMC::eScalarFunctionMonotonicity::StrictlyDecreasing, 0.5);
			pToleranceDefinition->setDefaultPoints({ { 0.0, 2.0 }, { 1.0, 1.0 } });
			assertThrowsMessage([&]() { pToleranceDefinition->validatePoints({ { 0.0, 2.0 }, { 1.0, 1.8 } }); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "point 2", "strict decrease below tolerance");

			assertThrowsCode([]() {
				auto pInconsistent = std::make_shared<AMC::CScalarFunctionDefinition>();
				pInconsistent->setMonotonicity(AMC::eScalarFunctionMonotonicity::Increasing, 0.0);
				pInconsistent->setDefaultPoints({ { 0.0, 1.0 }, { 1.0, 0.0 } });
			}, LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "default points must satisfy the declaration");

			assertTrue(AMC::CScalarFunctionDefinition::stringToMonotonicity("strictlyincreasing") == AMC::eScalarFunctionMonotonicity::StrictlyIncreasing, "monotonicity from string");
			assertTrue(AMC::CScalarFunctionDefinition::monotonicityToString(AMC::eScalarFunctionMonotonicity::Decreasing) == "decreasing", "monotonicity to string");
			assertThrowsCode([]() { AMC::CScalarFunctionDefinition::stringToInterpolation("cubic"); }, LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "unknown interpolation");
		}

		void testScalarFunctionParameter()
		{
			auto chrono = std::make_shared<AMCCommon::CChrono>();
			AMC::CParameterGroup group("powercalibration", "Power calibration", chrono);
			group.setJournal(nullptr, "laser");

			auto pDefinition = makePowerCalibrationDefinition();
			group.addNewScalarFunctionParameter("laserpower", "Laser power calibration", pDefinition);

			assertTrue(group.getParameterDataTypeByName("laserpower") == AMC::eParameterDataType::ScalarFunction, "parameter type is scalar function");
			assertTrue(group.getScalarFunctionDefinitionByName("laserpower").get() == pDefinition.get(), "parameter keeps its declaration");
			assertTrue(group.getParameterValueByName("laserpower") == pDefinition->getDefaultJSON(), "default value is the default scalar function");

			auto points = pDefinition->getDefaultPoints();
			points[20].m_dY = 18.5;
			std::string sValue = AMC::CScalarFunction::pointsToJSON(points);
			group.setParameterValueByName("laserpower", sValue);
			auto pScalarFunction = AMC::CScalarFunction::makeFromJSON(group.getParameterValueByName("laserpower"), pDefinition);
			assertTrue(valuesAreClose(pScalarFunction->evaluate(100.0), 18.5), "valid scalar function value is stored");

			auto invalidPoints = points;
			invalidPoints[12].m_dY = 13.55;
			std::string sBefore = group.getParameterValueByName("laserpower");
			assertThrowsCode([&]() { group.setParameterValueByName("laserpower", AMC::CScalarFunction::pointsToJSON(invalidPoints)); }, LIBMC_ERROR_INVALIDSCALARFUNCTION, "invalid scalar function value is rejected");
			assertTrue(group.getParameterValueByName("laserpower") == sBefore, "a rejected value keeps the previous value");

			assertThrowsCode([&]() { group.getDoubleParameterValueByName("laserpower"); }, LIBMC_ERROR_INVALIDPARAMETERTYPE, "scalar access to a scalar function");
		}

		void testAssetDefinition()
		{
			assertTrue(AMC::CAssetDefinition::assetClassIsValid("scanlab.correction"), "dotted class name");
			assertTrue(AMC::CAssetDefinition::assetClassIsValid("correction_2"), "single segment with digit and underscore");
			assertFalse(AMC::CAssetDefinition::assetClassIsValid(""), "empty class name");
			assertFalse(AMC::CAssetDefinition::assetClassIsValid("Scanlab.Correction"), "upper case");
			assertFalse(AMC::CAssetDefinition::assetClassIsValid("scanlab..correction"), "empty segment");
			assertFalse(AMC::CAssetDefinition::assetClassIsValid(".correction"), "leading dot");
			assertFalse(AMC::CAssetDefinition::assetClassIsValid("correction."), "trailing dot");
			assertFalse(AMC::CAssetDefinition::assetClassIsValid("scanlab/correction"), "path separator");
			assertFalse(AMC::CAssetDefinition::assetClassIsValid(std::string(AMC_ASSET_MAXCLASSLENGTH + 1, 'a')), "too long");

			AMC::CAssetDefinition definition("scanlab.correction", ".ct5, application/x-scanlab-correction", 16 * 1024 * 1024, "p100");
			assertTrue(definition.fileNameIsAccepted("P100.ct5", "application/octet-stream"), "extension match is case-insensitive");
			assertTrue(definition.fileNameIsAccepted("table.bin", "application/x-scanlab-correction"), "mime type match");
			assertFalse(definition.fileNameIsAccepted("table.ct5.txt", "text/plain"), "other extension");
			assertFalse(definition.fileNameIsAccepted("ct5", "application/octet-stream"), "extension needs the dot");

			AMC::CAssetDefinition anyFile("scanlab.correction", "", 1024, "");
			assertTrue(anyFile.fileNameIsAccepted("anything.dat", ""), "empty accept list accepts all files");

			assertThrowsCode([]() { AMC::CAssetDefinition("Bad Class", "", 1024, ""); }, LIBMC_ERROR_INVALIDASSETDEFINITION, "invalid asset class");
			assertThrowsCode([]() { AMC::CAssetDefinition("scanlab.correction", "", 0, ""); }, LIBMC_ERROR_INVALIDASSETDEFINITION, "zero maxsize");

			auto chrono = std::make_shared<AMCCommon::CChrono>();
			AMC::CParameterGroup group("correction", "Correction", chrono);
			group.setJournal(nullptr, "laser");
			group.addNewAssetParameter("tablefile", "Correction file", std::make_shared<AMC::CAssetDefinition>(definition));

			assertTrue(group.getParameterDataTypeByName("tablefile") == AMC::eParameterDataType::Asset, "parameter type is asset");
			assertTrue(group.getParameterValueByName("tablefile") == AMCCommon::CUtils::createEmptyUUID(), "no file assigned by default");
			assertTrue(group.getAssetDefinitionByName("tablefile")->getDefaultResource() == "p100", "parameter keeps its declaration");

			std::string sUUID = AMCCommon::CUtils::createUUID();
			group.setParameterValueByName("tablefile", sUUID);
			assertTrue(group.getParameterValueByName("tablefile") == AMCCommon::CUtils::normalizeUUIDString(sUUID), "asset value is a normalized UUID");
			group.setParameterValueByName("tablefile", "");
			assertTrue(group.getParameterValueByName("tablefile") == AMCCommon::CUtils::createEmptyUUID(), "an empty value clears the file");
		}

	};

}

#endif //__AMCTEST_UNITTEST_SCALARFUNCTIONS
