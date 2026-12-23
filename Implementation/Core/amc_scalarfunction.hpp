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


#ifndef __AMC_SCALARFUNCTION
#define __AMC_SCALARFUNCTION

#include <memory>
#include <string>
#include <vector>
#include <cstdint>

#define AMC_SCALARFUNCTION_MAXPOINTS 4096
#define AMC_SCALARFUNCTION_DEFAULTMINPOINTS 2

// Client variable of a <scalarfunction> form field that names the bound scalar function parameter (instance.group.name).
#define AMC_SCALARFUNCTION_UIPARAMETERREFERENCE "scalarfunctionparameter"

namespace AMC {

	enum class eScalarFunctionMonotonicity : int32_t {
		None = 0,
		Increasing = 1,
		StrictlyIncreasing = 2,
		Decreasing = 3,
		StrictlyDecreasing = 4
	};

	enum class eScalarFunctionInterpolation : int32_t {
		Linear = 0,
		Step = 1
	};

	enum class eScalarFunctionExtrapolation : int32_t {
		Clamp = 0,
		Linear = 1,
		Error = 2
	};

	typedef struct _sScalarFunctionPoint {
		double m_dX;
		double m_dY;
	} sScalarFunctionPoint;

	class CScalarFunctionDefinition;
	typedef std::shared_ptr<CScalarFunctionDefinition> PScalarFunctionDefinition;

	class CScalarFunction;
	typedef std::shared_ptr<CScalarFunction> PScalarFunction;

	class CScalarFunctionDefinition {
	private:

		bool m_bHasMinX;
		bool m_bHasMaxX;
		bool m_bHasMinY;
		bool m_bHasMaxY;
		double m_dMinX;
		double m_dMaxX;
		double m_dMinY;
		double m_dMaxY;

		bool m_bSpanXDomain;
		eScalarFunctionMonotonicity m_Monotonicity;
		double m_dTolerance;
		eScalarFunctionInterpolation m_Interpolation;
		eScalarFunctionExtrapolation m_Extrapolation;

		bool m_bFixedX;
		std::vector<double> m_FixedXValues;

		uint32_t m_nMinPoints;
		uint32_t m_nMaxPoints;

		std::string m_sXCaption;
		std::string m_sYCaption;
		std::string m_sXUnit;
		std::string m_sYUnit;

		std::vector<sScalarFunctionPoint> m_DefaultPoints;

	public:

		CScalarFunctionDefinition();

		virtual ~CScalarFunctionDefinition();

		void setXLimits(bool bHasMinX, double dMinX, bool bHasMaxX, double dMaxX);
		void setYLimits(bool bHasMinY, double dMinY, bool bHasMaxY, double dMaxY);
		bool hasMinX();
		bool hasMaxX();
		bool hasMinY();
		bool hasMaxY();
		double getMinX();
		double getMaxX();
		double getMinY();
		double getMaxY();

		void setSpanXDomain(bool bSpanXDomain);
		bool getSpanXDomain();

		void setMonotonicity(eScalarFunctionMonotonicity monotonicity, double dTolerance);
		eScalarFunctionMonotonicity getMonotonicity();
		double getTolerance();

		void setInterpolation(eScalarFunctionInterpolation interpolation);
		eScalarFunctionInterpolation getInterpolation();

		void setExtrapolation(eScalarFunctionExtrapolation extrapolation);
		eScalarFunctionExtrapolation getExtrapolation();

		void setFixedX(bool bFixedX);
		bool getFixedX();

		void setPointLimits(uint32_t nMinPoints, uint32_t nMaxPoints);
		uint32_t getMinPoints();
		uint32_t getMaxPoints();

		void setCaptions(const std::string& sXCaption, const std::string& sYCaption);
		void setUnits(const std::string& sXUnit, const std::string& sYUnit);
		std::string getXCaption();
		std::string getYCaption();
		std::string getXUnit();
		std::string getYUnit();

		// Sets the default points and checks that the declaration is consistent with them.
		// With fixedx, the default x values become the locked set points.
		void setDefaultPoints(const std::vector<sScalarFunctionPoint>& points);
		const std::vector<sScalarFunctionPoint>& getDefaultPoints();
		std::string getDefaultJSON();

		// Throws LIBMC_ERROR_INVALIDSCALARFUNCTION with a description of the first violated rule.
		void validatePoints(const std::vector<sScalarFunctionPoint>& points);

		std::string toJSON();

		static eScalarFunctionMonotonicity stringToMonotonicity(const std::string& sValue);
		static std::string monotonicityToString(eScalarFunctionMonotonicity monotonicity);
		static eScalarFunctionInterpolation stringToInterpolation(const std::string& sValue);
		static std::string interpolationToString(eScalarFunctionInterpolation interpolation);
		static eScalarFunctionExtrapolation stringToExtrapolation(const std::string& sValue);
		static std::string extrapolationToString(eScalarFunctionExtrapolation extrapolation);

	};

	class CScalarFunction {
	private:

		std::vector<sScalarFunctionPoint> m_Points;
		PScalarFunctionDefinition m_pDefinition;

		size_t findSegment(double dX);

	public:

		// Validates the points against the declaration. A null declaration means
		// linear interpolation, clamped extrapolation and no further constraints.
		CScalarFunction(const std::vector<sScalarFunctionPoint>& points, PScalarFunctionDefinition pDefinition);

		virtual ~CScalarFunction();

		static PScalarFunction makeFromJSON(const std::string& sJSON, PScalarFunctionDefinition pDefinition);

		// Parses a JSON array of [x, y] pairs without validating them.
		static std::vector<sScalarFunctionPoint> parseJSON(const std::string& sJSON);

		static std::string pointsToJSON(const std::vector<sScalarFunctionPoint>& points);

		static std::string formatNumber(double dValue);

		// Always enforced: at least one point, finite values, strictly increasing x, at most AMC_SCALARFUNCTION_MAXPOINTS points.
		static void validateBasicRules(const std::vector<sScalarFunctionPoint>& points);

		// Parses, validates and returns the canonical JSON of a scalar function value.
		static std::string canonicalizeJSON(const std::string& sJSON, PScalarFunctionDefinition pDefinition);

		const std::vector<sScalarFunctionPoint>& getPoints();
		size_t getPointCount();
		sScalarFunctionPoint getPoint(size_t nIndex);

		PScalarFunctionDefinition getDefinition();

		eScalarFunctionMonotonicity getMonotonicity();
		eScalarFunctionInterpolation getInterpolation();
		eScalarFunctionExtrapolation getExtrapolation();

		void getDomain(double& dMinX, double& dMaxX);
		void getRange(double& dMinY, double& dMaxY);

		double evaluate(double dX);

		bool isInvertible();
		double evaluateInverse(double dY);

		std::string toJSON();

	};

}


#endif //__AMC_SCALARFUNCTION
