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


#ifndef __AMCTEST_UNITTEST_SCANLAB_POWERRAMP
#define __AMCTEST_UNITTEST_SCANLAB_POWERRAMP


#include "amc_unittests.hpp"
#include "Drivers/ScanLab/Implementation/libmcdriver_scanlab_rtcpowerramp.hpp"

#include <cmath>
#include <vector>
#include <map>
#include <string>
#include <stdexcept>


namespace AMCUnitTest {

	// Stands in for LibMCEnv::CToolpathLayer in CRTCPowerRamp::readProfileValues.
	class CUnitTestPowerRampProfileLayer {
	private:
		std::map<std::pair<std::string, std::string>, double> m_Values;

	public:
		void setValue(const std::string& sNamespace, const std::string& sValueName, double dValue)
		{
			m_Values[std::make_pair(sNamespace, sValueName)] = dValue;
		}

		bool SegmentProfileHasValue(uint32_t nSegmentIndex, const std::string& sNamespace, const std::string& sValueName)
		{
			return m_Values.find(std::make_pair(sNamespace, sValueName)) != m_Values.end();
		}

		double GetSegmentProfileDoubleValue(uint32_t nSegmentIndex, const std::string& sNamespace, const std::string& sValueName)
		{
			auto iIter = m_Values.find(std::make_pair(sNamespace, sValueName));
			if (iIter == m_Values.end())
				throw std::runtime_error("profile value not found: " + sValueName);
			return iIter->second;
		}
	};

	class CUnitTestGroup_ScanLab_PowerRamp : public CUnitTestGroup {
	public:

		std::string getTestGroupName() override {
			return "ScanLab_PowerRamp";
		}

		void registerTests() override {
			registerTest("Evaluate", "The ramp curve interpolates linearly between its knots", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testEvaluate, this));
			registerTest("ConstantVector", "A constant value gives one sub-vector", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testConstantVector, this));
			registerTest("LinearRamp", "A linear ramp is split into sub-vectors at their midpoint value", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testLinearRamp, this));
			registerTest("SupportPoints", "Support points are sub-vector boundaries", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testSupportPoints, this));
			registerTest("StepLimit", "Very long vectors are limited in sub-vector count", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testStepLimit, this));
			registerTest("InvalidSupportPoints", "Support points out of order or at the ends are ignored", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testInvalidSupportPoints, this));
			registerTest("RampList", "The ramp list stores the steps per element", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testRampList, this));
			registerTest("Tolerance", "Power changes within the tolerance are not subdivided", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testTolerance, this));
			registerTest("AlwaysSubdivide", "Always subdivides constant pieces to the step length and merges nothing", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testAlwaysSubdivide, this));
			registerTest("ProfileOverride", "Profile values replace the context settings one by one", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testProfileOverride, this));
			registerTest("InvalidProfileOverride", "Invalid profile values are rejected and leave the result untouched", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testInvalidProfileOverride, this));
			registerTest("ReadProfileValues", "Profile values are read from the power ramp namespace only", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_PowerRamp::testReadProfileValues, this));
		}

		void initializeTests() override {
		}

	private:

		typedef LibMCDriver_ScanLab::Impl::CRTCPowerRamp CPowerRamp;
		typedef LibMCDriver_ScanLab::Impl::CRTCPowerRampList CPowerRampList;
		typedef LibMCDriver_ScanLab::Impl::sRTCPowerRampSupportPoint sSupportPoint;
		typedef LibMCDriver_ScanLab::Impl::sRTCPowerRampStep sStep;
		typedef LibMCDriver_ScanLab::Impl::sRTCPowerRampSettings sSettings;
		typedef LibMCDriver_ScanLab::Impl::sRTCPowerRampProfileValues sProfileValues;
		typedef LibMCDriver_ScanLab::Impl::eRTCPowerRampOverride eOverride;

		bool nearlyEqual(const double a, const double b, const double epsilon = 1.0e-9)
		{
			return std::abs(a - b) < epsilon;
		}

		// Steps must cover the vector from 0 to 1 without gaps.
		void assertStepsCoverVector(const std::vector<sStep>& steps)
		{
			assertTrue(!steps.empty(), "steps are not empty");
			assertTrue(nearlyEqual(steps.front().m_dStartParameter, 0.0), "steps start at 0");
			assertTrue(nearlyEqual(steps.back().m_dEndParameter, 1.0), "steps end at 1");
			for (size_t nIndex = 1; nIndex < steps.size(); nIndex++) {
				assertTrue(nearlyEqual(steps[nIndex - 1].m_dEndParameter, steps[nIndex].m_dStartParameter), "steps are contiguous");
				assertTrue(steps[nIndex].m_dEndParameter > steps[nIndex].m_dStartParameter, "steps have positive length");
			}
		}

		void testEvaluate()
		{
			assertTrue(nearlyEqual(CPowerRamp::evaluate(100.0, 200.0, nullptr, 0, 0.0), 100.0), "start");
			assertTrue(nearlyEqual(CPowerRamp::evaluate(100.0, 200.0, nullptr, 0, 1.0), 200.0), "end");
			assertTrue(nearlyEqual(CPowerRamp::evaluate(100.0, 200.0, nullptr, 0, 0.25), 125.0), "linear");

			// The example from the specification: f1=0.2, sub t=0.2 f=0.8, sub t=0.8 f=0.6, f2=1.0
			sSupportPoint supportPoints[2] = { { 0.2, 0.8 }, { 0.8, 0.6 } };
			assertTrue(nearlyEqual(CPowerRamp::evaluate(0.2, 1.0, supportPoints, 2, 0.1), 0.5), "first piece");
			assertTrue(nearlyEqual(CPowerRamp::evaluate(0.2, 1.0, supportPoints, 2, 0.2), 0.8), "first support point");
			assertTrue(nearlyEqual(CPowerRamp::evaluate(0.2, 1.0, supportPoints, 2, 0.5), 0.7), "middle piece");
			assertTrue(nearlyEqual(CPowerRamp::evaluate(0.2, 1.0, supportPoints, 2, 0.9), 0.8), "last piece");
		}

		void testConstantVector()
		{
			std::vector<sStep> steps;
			CPowerRamp::computeSteps(10.0, 150.0, 150.0, nullptr, 0, 0.1, 0.001, steps);
			assertStepsCoverVector(steps);
			assertTrue(steps.size() == 1, "one step");
			assertTrue(nearlyEqual(steps[0].m_dValue, 150.0), "constant value");

			// Support points on the constant value merge into the same step.
			sSupportPoint supportPoints[1] = { { 0.5, 150.0 } };
			CPowerRamp::computeSteps(10.0, 150.0, 150.0, supportPoints, 1, 0.1, 0.001, steps);
			assertTrue(steps.size() == 1, "one step with support point");
		}

		void testLinearRamp()
		{
			std::vector<sStep> steps;
			CPowerRamp::computeSteps(1.0, 100.0, 200.0, nullptr, 0, 0.1, 0.001, steps);
			assertStepsCoverVector(steps);
			assertTrue(steps.size() == 10, "1 mm in 0.1 mm steps");
			assertTrue(nearlyEqual(steps.front().m_dValue, 105.0), "first step at its midpoint");
			assertTrue(nearlyEqual(steps.back().m_dValue, 195.0), "last step at its midpoint");

			// The mean value of the sub-vectors equals the mean value of the ramp.
			double dWeightedSum = 0.0;
			for (auto& step : steps)
				dWeightedSum += step.m_dValue * (step.m_dEndParameter - step.m_dStartParameter);
			assertTrue(nearlyEqual(dWeightedSum, 150.0), "mean value");

			// Shorter vectors than the step length give one step at the mean value.
			CPowerRamp::computeSteps(0.05, 100.0, 200.0, nullptr, 0, 0.1, 0.001, steps);
			assertTrue(steps.size() == 1, "short vector");
			assertTrue(nearlyEqual(steps[0].m_dValue, 150.0), "short vector mean value");

			// Falling ramps work the same way.
			CPowerRamp::computeSteps(1.0, 200.0, 100.0, nullptr, 0, 0.1, 0.001, steps);
			assertTrue(steps.size() == 10, "falling ramp");
			assertTrue(nearlyEqual(steps.front().m_dValue, 195.0), "falling ramp first step");

			// Zero length vectors still get one step.
			CPowerRamp::computeSteps(0.0, 100.0, 200.0, nullptr, 0, 0.1, 0.001, steps);
			assertStepsCoverVector(steps);
			assertTrue(steps.size() == 1, "zero length vector");
		}

		void testSupportPoints()
		{
			std::vector<sStep> steps;
			sSupportPoint supportPoints[2] = { { 0.2, 300.0 }, { 0.8, 300.0 } };
			CPowerRamp::computeSteps(1.0, 100.0, 100.0, supportPoints, 2, 0.1, 0.001, steps);
			assertStepsCoverVector(steps);

			// 2 steps up to t=0.2, one constant step to t=0.8, 2 steps down to t=1.0
			assertTrue(steps.size() == 5, "step count");
			assertTrue(nearlyEqual(steps[1].m_dEndParameter, 0.2), "support point is a boundary");
			assertTrue(nearlyEqual(steps[2].m_dStartParameter, 0.2), "constant piece starts at the support point");
			assertTrue(nearlyEqual(steps[2].m_dEndParameter, 0.8), "constant piece ends at the support point");
			assertTrue(nearlyEqual(steps[2].m_dValue, 300.0), "constant piece value");
			assertTrue(nearlyEqual(steps[0].m_dValue, 150.0), "rising piece midpoint");
			assertTrue(nearlyEqual(steps[4].m_dValue, 150.0), "falling piece midpoint");
		}

		void testStepLimit()
		{
			std::vector<sStep> steps;
			CPowerRamp::computeSteps(10000.0, 0.0, 100.0, nullptr, 0, 0.1, 0.001, steps);
			assertStepsCoverVector(steps);
			assertTrue(steps.size() <= RTCPOWERRAMP_MAX_STEPSPERVECTOR, "step count is limited");

			CPowerRamp::computeSteps(1.0, 0.0, 100.0, nullptr, 0, 0.0, 0.001, steps);
			assertStepsCoverVector(steps);
			assertTrue(steps.size() == 1, "no step length gives one step");
		}

		void testInvalidSupportPoints()
		{
			std::vector<sStep> steps;
			sSupportPoint supportPoints[4] = { { 0.5, 300.0 }, { 0.4, 0.0 }, { 0.0, 0.0 }, { 1.0, 0.0 } };
			CPowerRamp::computeSteps(1.0, 100.0, 200.0, supportPoints, 4, 1.0, 0.001, steps);
			assertStepsCoverVector(steps);
			assertTrue(steps.size() == 2, "only the first support point is used");
			assertTrue(nearlyEqual(steps[0].m_dEndParameter, 0.5), "boundary at the valid support point");
			assertTrue(nearlyEqual(steps[0].m_dValue, 200.0), "rising piece midpoint");
			assertTrue(nearlyEqual(steps[1].m_dValue, 250.0), "falling piece midpoint");
			assertTrue(nearlyEqual(CPowerRamp::evaluate(100.0, 200.0, supportPoints, 4, 0.5), 300.0), "evaluate ignores them as well");
		}

		void testRampList()
		{
			CPowerRampList rampList;
			assertTrue(rampList.getElementCount() == 0, "empty list");

			std::vector<sStep> steps;
			CPowerRamp::computeSteps(1.0, 100.0, 200.0, nullptr, 0, 0.5, 0.001, steps);
			rampList.addElement(steps);
			rampList.addElement(std::vector<sStep>());
			CPowerRamp::computeSteps(1.0, 100.0, 100.0, nullptr, 0, 0.5, 0.001, steps);
			rampList.addElement(steps);

			assertTrue(rampList.getElementCount() == 3, "element count");
			assertTrue(rampList.getTotalStepCount() == 3, "total step count");

			size_t nStepCount = 0;
			auto pSteps = rampList.getElementSteps(0, nStepCount);
			assertTrue((pSteps != nullptr) && (nStepCount == 2), "first element");
			assertTrue(nearlyEqual(pSteps[1].m_dValue, 175.0), "first element values");

			pSteps = rampList.getElementSteps(1, nStepCount);
			assertTrue((pSteps == nullptr) && (nStepCount == 0), "empty element");

			pSteps = rampList.getElementSteps(2, nStepCount);
			assertTrue((pSteps != nullptr) && (nStepCount == 1), "constant element");

			pSteps = rampList.getElementSteps(3, nStepCount);
			assertTrue(pSteps == nullptr, "element out of range");

			rampList.clear();
			assertTrue(rampList.getElementCount() == 0, "cleared list");
		}

		void testTolerance()
		{
			std::vector<sStep> steps;

			// A 0.5 W change is subdivided with the default tolerance, but not with a tolerance of 1 W.
			CPowerRamp::computeSteps(1.0, 100.0, 100.5, nullptr, 0, 0.1, RTCPOWERRAMP_DEFAULT_TOLERANCEINWATTS, false, steps);
			assertTrue(steps.size() == 10, "small change with the default tolerance");

			CPowerRamp::computeSteps(1.0, 100.0, 100.5, nullptr, 0, 0.1, 1.0, false, steps);
			assertStepsCoverVector(steps);
			assertTrue(steps.size() == 1, "small change within the tolerance");
			assertTrue(nearlyEqual(steps[0].m_dValue, 100.25), "mean value of the piece");

			// Steps of a larger ramp are merged while they stay within the tolerance of the first one.
			CPowerRamp::computeSteps(1.0, 100.0, 110.0, nullptr, 0, 0.1, 2.5, false, steps);
			assertStepsCoverVector(steps);
			assertTrue(steps.size() == 4, "merged steps");

			// The old signature keeps the old behaviour.
			std::vector<sStep> legacySteps;
			CPowerRamp::computeSteps(1.0, 100.0, 110.0, nullptr, 0, 0.1, 2.5, legacySteps);
			assertTrue(legacySteps.size() == steps.size(), "legacy signature");
		}

		void testAlwaysSubdivide()
		{
			std::vector<sStep> steps;

			// A constant vector is split into steps of the step length, all with the same value.
			CPowerRamp::computeSteps(1.0, 150.0, 150.0, nullptr, 0, 0.1, 0.001, true, steps);
			assertStepsCoverVector(steps);
			assertTrue(steps.size() == 10, "constant vector in 0.1 mm steps");
			for (auto& step : steps)
				assertTrue(nearlyEqual(step.m_dValue, 150.0), "constant value");

			// The tolerance does not merge anything.
			CPowerRamp::computeSteps(1.0, 100.0, 100.5, nullptr, 0, 0.1, 1000.0, true, steps);
			assertTrue(steps.size() == 10, "tolerance is ignored");

			// The constant piece between the support points is split as well: 2 + 4 + 2 steps.
			sSupportPoint supportPoints[2] = { { 0.25, 300.0 }, { 0.75, 300.0 } };
			CPowerRamp::computeSteps(1.0, 100.0, 100.0, supportPoints, 2, 0.125, 0.001, true, steps);
			assertStepsCoverVector(steps);
			assertTrue(steps.size() == 8, "constant piece is split");
			assertTrue(nearlyEqual(steps[2].m_dStartParameter, 0.25), "support point is still a boundary");
			assertTrue(nearlyEqual(steps[3].m_dValue, 300.0), "constant piece value");

			// The step limit and a missing step length still apply.
			CPowerRamp::computeSteps(10000.0, 100.0, 100.0, nullptr, 0, 0.1, 0.001, true, steps);
			assertTrue(steps.size() <= RTCPOWERRAMP_MAX_STEPSPERVECTOR, "step count is limited");
			CPowerRamp::computeSteps(1.0, 100.0, 100.0, nullptr, 0, 0.0, 0.001, true, steps);
			assertTrue(steps.size() == 1, "no step length gives one step");
		}

		void testProfileOverride()
		{
			sSettings contextSettings = { 0.1, false, 0.001 };
			sSettings resolved = { 0.0, false, 0.0 };

			sProfileValues noValues = { false, 0.0, false, 0.0, false, 0.0 };
			assertTrue(CPowerRamp::resolveSegmentSettings(noValues, contextSettings, resolved) == eOverride::Valid, "no values");
			assertTrue(nearlyEqual(resolved.m_dStepLengthInMM, 0.1) && !resolved.m_bAlwaysSubdivide && nearlyEqual(resolved.m_dToleranceInWatts, 0.001), "no values keep the context settings");

			sProfileValues stepLengthOnly = { true, 0.25, false, 0.0, false, 0.0 };
			assertTrue(CPowerRamp::resolveSegmentSettings(stepLengthOnly, contextSettings, resolved) == eOverride::Valid, "step length only");
			assertTrue(nearlyEqual(resolved.m_dStepLengthInMM, 0.25) && !resolved.m_bAlwaysSubdivide && nearlyEqual(resolved.m_dToleranceInWatts, 0.001), "only the step length is replaced");

			sProfileValues always = { false, 0.0, true, 1.0, false, 0.0 };
			assertTrue(CPowerRamp::resolveSegmentSettings(always, contextSettings, resolved) == eOverride::Valid, "subdivision always");
			assertTrue(resolved.m_bAlwaysSubdivide && nearlyEqual(resolved.m_dStepLengthInMM, 0.1), "subdivision 1 is always");

			sSettings alwaysContext = { 0.1, true, 0.001 };
			sProfileValues onPowerChange = { false, 0.0, true, 0.0, true, 0.0 };
			assertTrue(CPowerRamp::resolveSegmentSettings(onPowerChange, alwaysContext, resolved) == eOverride::Valid, "subdivision on power change");
			assertTrue(!resolved.m_bAlwaysSubdivide && nearlyEqual(resolved.m_dToleranceInWatts, 0.0), "subdivision 0 and a tolerance of 0 are valid");

			// The resolved settings drive the step computation.
			sProfileValues allValues = { true, 0.125, true, 1.0, true, 5.0 };
			assertTrue(CPowerRamp::resolveSegmentSettings(allValues, contextSettings, resolved) == eOverride::Valid, "all values");
			std::vector<sStep> steps;
			CPowerRamp::computeSteps(1.0, 100.0, 100.0, nullptr, 0, resolved, steps);
			assertStepsCoverVector(steps);
			assertTrue(steps.size() == 8, "constant hatch split with the profile step length");

			sProfileValues coarseTolerance = { false, 0.0, false, 0.0, true, 1.0 };
			assertTrue(CPowerRamp::resolveSegmentSettings(coarseTolerance, contextSettings, resolved) == eOverride::Valid, "tolerance only");
			CPowerRamp::computeSteps(1.0, 100.0, 100.5, nullptr, 0, resolved, steps);
			assertTrue(steps.size() == 1, "power change within the profile tolerance");
		}

		void testInvalidProfileOverride()
		{
			sSettings contextSettings = { 0.1, false, 0.001 };
			sSettings untouched = { 7.0, true, 7.0 };

			struct sCase {
				sProfileValues m_Values;
				eOverride m_Expected;
				const char* m_pszName;
			};

			sCase cases[] = {
				{ { true, 0.0, false, 0.0, false, 0.0 }, eOverride::InvalidStepLength, "step length 0" },
				{ { true, -0.1, false, 0.0, false, 0.0 }, eOverride::InvalidStepLength, "negative step length" },
				{ { true, std::nan(""), false, 0.0, false, 0.0 }, eOverride::InvalidStepLength, "step length NaN" },
				{ { true, HUGE_VAL, false, 0.0, false, 0.0 }, eOverride::InvalidStepLength, "infinite step length" },
				{ { false, 0.0, true, 2.0, false, 0.0 }, eOverride::InvalidSubdivision, "subdivision 2" },
				{ { false, 0.0, true, -1.0, false, 0.0 }, eOverride::InvalidSubdivision, "subdivision -1" },
				{ { false, 0.0, true, 0.5, false, 0.0 }, eOverride::InvalidSubdivision, "subdivision 0.5" },
				{ { false, 0.0, true, std::nan(""), false, 0.0 }, eOverride::InvalidSubdivision, "subdivision NaN" },
				{ { false, 0.0, false, 0.0, true, -0.001 }, eOverride::InvalidTolerance, "negative tolerance" },
				{ { false, 0.0, false, 0.0, true, HUGE_VAL }, eOverride::InvalidTolerance, "infinite tolerance" },
				{ { true, 0.2, true, 1.0, true, -1.0 }, eOverride::InvalidTolerance, "valid values do not hide an invalid one" },
			};

			for (auto& testCase : cases) {
				sSettings resolved = untouched;
				assertTrue(CPowerRamp::resolveSegmentSettings(testCase.m_Values, contextSettings, resolved) == testCase.m_Expected, testCase.m_pszName);
				assertTrue(nearlyEqual(resolved.m_dStepLengthInMM, 7.0) && resolved.m_bAlwaysSubdivide && nearlyEqual(resolved.m_dToleranceInWatts, 7.0), std::string("result untouched: ") + testCase.m_pszName);
				assertTrue(!CPowerRamp::getOverrideErrorMessage(testCase.m_Expected, testCase.m_Values).empty(), std::string("error message: ") + testCase.m_pszName);
			}

			sProfileValues noValues = { false, 0.0, false, 0.0, false, 0.0 };
			assertTrue(CPowerRamp::getOverrideErrorMessage(eOverride::Valid, noValues).empty(), "no message for valid values");
		}

		void testReadProfileValues()
		{
			CUnitTestPowerRampProfileLayer layer;
			auto emptyValues = CPowerRamp::readProfileValues(&layer, 0);
			assertTrue(!emptyValues.m_bHasStepLength && !emptyValues.m_bHasSubdivision && !emptyValues.m_bHasTolerance, "empty profile");

			// Values of the same name in other namespaces are not read.
			layer.setValue("", "steplength", 5.0);
			layer.setValue("http://schemas.scanlab.com/jump/2026/10", "tolerance", 5.0);
			auto foreignValues = CPowerRamp::readProfileValues(&layer, 0);
			assertTrue(!foreignValues.m_bHasStepLength && !foreignValues.m_bHasTolerance, "other namespaces are ignored");

			layer.setValue("http://schemas.scanlab.com/powerramp/2026/12", "steplength", 0.2);
			layer.setValue("http://schemas.scanlab.com/powerramp/2026/12", "subdivision", 1.0);
			layer.setValue("http://schemas.scanlab.com/powerramp/2026/12", "tolerance", 0.5);
			auto values = CPowerRamp::readProfileValues(&layer, 0);
			assertTrue(values.m_bHasStepLength && nearlyEqual(values.m_dStepLengthInMM, 0.2), "step length");
			assertTrue(values.m_bHasSubdivision && nearlyEqual(values.m_dSubdivision, 1.0), "subdivision");
			assertTrue(values.m_bHasTolerance && nearlyEqual(values.m_dToleranceInWatts, 0.5), "tolerance");
		}

	};

}

#endif // __AMCTEST_UNITTEST_SCANLAB_POWERRAMP
