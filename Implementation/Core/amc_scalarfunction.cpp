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


#include "amc_scalarfunction.hpp"
#include "amc_jsonwriter.hpp"

#include "libmc_exceptiontypes.hpp"

#include "RapidJSON/document.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>

#define AMC_SCALARFUNCTION_FIXEDXRELATIVEEPSILON 1.0E-9

namespace AMC {

	static std::string scalarfunctionPointCaption(size_t nIndex)
	{
		return "point " + std::to_string(nIndex + 1);
	}

	static bool scalarfunctionValuesAreEqual(double dA, double dB)
	{
		double dScale = std::max(1.0, std::max(std::fabs(dA), std::fabs(dB)));
		return std::fabs(dA - dB) <= AMC_SCALARFUNCTION_FIXEDXRELATIVEEPSILON * dScale;
	}

	CScalarFunctionDefinition::CScalarFunctionDefinition()
		: m_bHasMinX(false), m_bHasMaxX(false), m_bHasMinY(false), m_bHasMaxY(false),
		m_dMinX(0.0), m_dMaxX(0.0), m_dMinY(0.0), m_dMaxY(0.0),
		m_bSpanXDomain(false),
		m_Monotonicity(eScalarFunctionMonotonicity::None),
		m_dTolerance(0.0),
		m_Interpolation(eScalarFunctionInterpolation::Linear),
		m_Extrapolation(eScalarFunctionExtrapolation::Clamp),
		m_bFixedX(false),
		m_nMinPoints(AMC_SCALARFUNCTION_DEFAULTMINPOINTS),
		m_nMaxPoints(AMC_SCALARFUNCTION_MAXPOINTS)
	{
	}

	CScalarFunctionDefinition::~CScalarFunctionDefinition()
	{
	}

	void CScalarFunctionDefinition::setXLimits(bool bHasMinX, double dMinX, bool bHasMaxX, double dMaxX)
	{
		if ((bHasMinX && !std::isfinite(dMinX)) || (bHasMaxX && !std::isfinite(dMaxX)))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "xmin and xmax must be finite numbers");
		if (bHasMinX && bHasMaxX && (dMinX >= dMaxX))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "xmin must be smaller than xmax");

		m_bHasMinX = bHasMinX;
		m_dMinX = bHasMinX ? dMinX : 0.0;
		m_bHasMaxX = bHasMaxX;
		m_dMaxX = bHasMaxX ? dMaxX : 0.0;
	}

	void CScalarFunctionDefinition::setYLimits(bool bHasMinY, double dMinY, bool bHasMaxY, double dMaxY)
	{
		if ((bHasMinY && !std::isfinite(dMinY)) || (bHasMaxY && !std::isfinite(dMaxY)))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "ymin and ymax must be finite numbers");
		if (bHasMinY && bHasMaxY && (dMinY > dMaxY))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "ymin must not be larger than ymax");

		m_bHasMinY = bHasMinY;
		m_dMinY = bHasMinY ? dMinY : 0.0;
		m_bHasMaxY = bHasMaxY;
		m_dMaxY = bHasMaxY ? dMaxY : 0.0;
	}

	bool CScalarFunctionDefinition::hasMinX() { return m_bHasMinX; }
	bool CScalarFunctionDefinition::hasMaxX() { return m_bHasMaxX; }
	bool CScalarFunctionDefinition::hasMinY() { return m_bHasMinY; }
	bool CScalarFunctionDefinition::hasMaxY() { return m_bHasMaxY; }
	double CScalarFunctionDefinition::getMinX() { return m_dMinX; }
	double CScalarFunctionDefinition::getMaxX() { return m_dMaxX; }
	double CScalarFunctionDefinition::getMinY() { return m_dMinY; }
	double CScalarFunctionDefinition::getMaxY() { return m_dMaxY; }

	void CScalarFunctionDefinition::setSpanXDomain(bool bSpanXDomain)
	{
		m_bSpanXDomain = bSpanXDomain;
	}

	bool CScalarFunctionDefinition::getSpanXDomain()
	{
		return m_bSpanXDomain;
	}

	void CScalarFunctionDefinition::setMonotonicity(eScalarFunctionMonotonicity monotonicity, double dTolerance)
	{
		if (!std::isfinite(dTolerance) || (dTolerance < 0.0))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "tolerance must be a non-negative number");

		m_Monotonicity = monotonicity;
		m_dTolerance = dTolerance;
	}

	eScalarFunctionMonotonicity CScalarFunctionDefinition::getMonotonicity()
	{
		return m_Monotonicity;
	}

	double CScalarFunctionDefinition::getTolerance()
	{
		return m_dTolerance;
	}

	void CScalarFunctionDefinition::setInterpolation(eScalarFunctionInterpolation interpolation)
	{
		m_Interpolation = interpolation;
	}

	eScalarFunctionInterpolation CScalarFunctionDefinition::getInterpolation()
	{
		return m_Interpolation;
	}

	void CScalarFunctionDefinition::setExtrapolation(eScalarFunctionExtrapolation extrapolation)
	{
		m_Extrapolation = extrapolation;
	}

	eScalarFunctionExtrapolation CScalarFunctionDefinition::getExtrapolation()
	{
		return m_Extrapolation;
	}

	void CScalarFunctionDefinition::setFixedX(bool bFixedX)
	{
		m_bFixedX = bFixedX;
		if (!bFixedX)
			m_FixedXValues.clear();
	}

	bool CScalarFunctionDefinition::getFixedX()
	{
		return m_bFixedX;
	}

	void CScalarFunctionDefinition::setPointLimits(uint32_t nMinPoints, uint32_t nMaxPoints)
	{
		if ((nMinPoints < 1) || (nMaxPoints > AMC_SCALARFUNCTION_MAXPOINTS) || (nMinPoints > nMaxPoints))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "point limits must satisfy 1 <= minpoints <= maxpoints <= " + std::to_string(AMC_SCALARFUNCTION_MAXPOINTS));

		m_nMinPoints = nMinPoints;
		m_nMaxPoints = nMaxPoints;
	}

	uint32_t CScalarFunctionDefinition::getMinPoints()
	{
		return m_nMinPoints;
	}

	uint32_t CScalarFunctionDefinition::getMaxPoints()
	{
		return m_nMaxPoints;
	}

	void CScalarFunctionDefinition::setCaptions(const std::string& sXCaption, const std::string& sYCaption)
	{
		m_sXCaption = sXCaption;
		m_sYCaption = sYCaption;
	}

	void CScalarFunctionDefinition::setUnits(const std::string& sXUnit, const std::string& sYUnit)
	{
		m_sXUnit = sXUnit;
		m_sYUnit = sYUnit;
	}

	std::string CScalarFunctionDefinition::getXCaption() { return m_sXCaption; }
	std::string CScalarFunctionDefinition::getYCaption() { return m_sYCaption; }
	std::string CScalarFunctionDefinition::getXUnit() { return m_sXUnit; }
	std::string CScalarFunctionDefinition::getYUnit() { return m_sYUnit; }

	void CScalarFunctionDefinition::setDefaultPoints(const std::vector<sScalarFunctionPoint>& points)
	{
		if (m_bSpanXDomain && !(m_bHasMinX && m_bHasMaxX))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "spanxdomain requires xmin and xmax");

		CScalarFunction::validateBasicRules(points);

		m_FixedXValues.clear();

		try {
			validatePoints(points);
		}
		catch (ELibMCCustomException& E) {
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, std::string("default points violate the declaration: ") + E.what());
		}

		m_DefaultPoints = points;
		if (m_bFixedX) {
			for (auto& point : points)
				m_FixedXValues.push_back(point.m_dX);
		}
	}

	const std::vector<sScalarFunctionPoint>& CScalarFunctionDefinition::getDefaultPoints()
	{
		return m_DefaultPoints;
	}

	std::string CScalarFunctionDefinition::getDefaultJSON()
	{
		return CScalarFunction::pointsToJSON(m_DefaultPoints);
	}

	void CScalarFunctionDefinition::validatePoints(const std::vector<sScalarFunctionPoint>& points)
	{
		CScalarFunction::validateBasicRules(points);

		size_t nCount = points.size();
		if (nCount < m_nMinPoints)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, "the scalar function needs at least " + std::to_string(m_nMinPoints) + " points, but has " + std::to_string(nCount));
		if (nCount > m_nMaxPoints)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, "the scalar function allows at most " + std::to_string(m_nMaxPoints) + " points, but has " + std::to_string(nCount));

		if (m_bFixedX && !m_FixedXValues.empty()) {
			if (nCount != m_FixedXValues.size())
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, "the set points are fixed: the scalar function must have exactly " + std::to_string(m_FixedXValues.size()) + " points");
			for (size_t nIndex = 0; nIndex < nCount; nIndex++) {
				if (!scalarfunctionValuesAreEqual(points[nIndex].m_dX, m_FixedXValues[nIndex]))
					throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": the set points are fixed, x must be " + CScalarFunction::formatNumber(m_FixedXValues[nIndex]));
			}
		}

		for (size_t nIndex = 0; nIndex < nCount; nIndex++) {
			auto& point = points[nIndex];
			if (m_bHasMinX && (point.m_dX < m_dMinX))
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": x is below the minimum of " + CScalarFunction::formatNumber(m_dMinX));
			if (m_bHasMaxX && (point.m_dX > m_dMaxX))
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": x is above the maximum of " + CScalarFunction::formatNumber(m_dMaxX));
			if (m_bHasMinY && (point.m_dY < m_dMinY))
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": y is below the minimum of " + CScalarFunction::formatNumber(m_dMinY));
			if (m_bHasMaxY && (point.m_dY > m_dMaxY))
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": y is above the maximum of " + CScalarFunction::formatNumber(m_dMaxY));
		}

		if (m_bSpanXDomain) {
			if (m_bHasMinX && !scalarfunctionValuesAreEqual(points.front().m_dX, m_dMinX))
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, "the first point must lie on x = " + CScalarFunction::formatNumber(m_dMinX));
			if (m_bHasMaxX && !scalarfunctionValuesAreEqual(points.back().m_dX, m_dMaxX))
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, "the last point must lie on x = " + CScalarFunction::formatNumber(m_dMaxX));
		}

		for (size_t nIndex = 1; nIndex < nCount; nIndex++) {
			double dDeltaY = points[nIndex].m_dY - points[nIndex - 1].m_dY;
			switch (m_Monotonicity) {
			case eScalarFunctionMonotonicity::Increasing:
				if (dDeltaY < 0.0)
					throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": y must not decrease");
				break;
			case eScalarFunctionMonotonicity::StrictlyIncreasing:
				if ((dDeltaY <= 0.0) || (dDeltaY < m_dTolerance))
					throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": y must increase by at least " + CScalarFunction::formatNumber(m_dTolerance));
				break;
			case eScalarFunctionMonotonicity::Decreasing:
				if (dDeltaY > 0.0)
					throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": y must not increase");
				break;
			case eScalarFunctionMonotonicity::StrictlyDecreasing:
				if ((dDeltaY >= 0.0) || (-dDeltaY < m_dTolerance))
					throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": y must decrease by at least " + CScalarFunction::formatNumber(m_dTolerance));
				break;
			default:
				break;
			}
		}
	}

	std::string CScalarFunctionDefinition::toJSON()
	{
		CJSONWriter writer;
		if (m_bHasMinX)
			writer.addDouble("xmin", m_dMinX);
		if (m_bHasMaxX)
			writer.addDouble("xmax", m_dMaxX);
		if (m_bHasMinY)
			writer.addDouble("ymin", m_dMinY);
		if (m_bHasMaxY)
			writer.addDouble("ymax", m_dMaxY);
		writer.addBoolean("spanxdomain", m_bSpanXDomain);
		writer.addString("monotonicity", monotonicityToString(m_Monotonicity));
		writer.addDouble("tolerance", m_dTolerance);
		writer.addString("interpolation", interpolationToString(m_Interpolation));
		writer.addString("extrapolation", extrapolationToString(m_Extrapolation));
		writer.addBoolean("fixedx", m_bFixedX);
		writer.addInteger("minpoints", m_nMinPoints);
		writer.addInteger("maxpoints", m_nMaxPoints);
		writer.addString("xcaption", m_sXCaption);
		writer.addString("ycaption", m_sYCaption);
		writer.addString("xunit", m_sXUnit);
		writer.addString("yunit", m_sYUnit);

		CJSONWriterArray defaultArray(writer);
		for (auto& point : m_DefaultPoints) {
			CJSONWriterArray pointArray(writer);
			pointArray.addDouble("", point.m_dX);
			pointArray.addDouble("", point.m_dY);
			defaultArray.addArray(pointArray);
		}
		writer.addArray("defaultpoints", defaultArray);

		return writer.saveToString();
	}

	eScalarFunctionMonotonicity CScalarFunctionDefinition::stringToMonotonicity(const std::string& sValue)
	{
		if (sValue.empty() || (sValue == "none"))
			return eScalarFunctionMonotonicity::None;
		if (sValue == "increasing")
			return eScalarFunctionMonotonicity::Increasing;
		if (sValue == "strictlyincreasing")
			return eScalarFunctionMonotonicity::StrictlyIncreasing;
		if (sValue == "decreasing")
			return eScalarFunctionMonotonicity::Decreasing;
		if (sValue == "strictlydecreasing")
			return eScalarFunctionMonotonicity::StrictlyDecreasing;

		throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "invalid monotonicity: " + sValue);
	}

	std::string CScalarFunctionDefinition::monotonicityToString(eScalarFunctionMonotonicity monotonicity)
	{
		switch (monotonicity) {
		case eScalarFunctionMonotonicity::Increasing: return "increasing";
		case eScalarFunctionMonotonicity::StrictlyIncreasing: return "strictlyincreasing";
		case eScalarFunctionMonotonicity::Decreasing: return "decreasing";
		case eScalarFunctionMonotonicity::StrictlyDecreasing: return "strictlydecreasing";
		default: return "none";
		}
	}

	eScalarFunctionInterpolation CScalarFunctionDefinition::stringToInterpolation(const std::string& sValue)
	{
		if (sValue.empty() || (sValue == "linear"))
			return eScalarFunctionInterpolation::Linear;
		if (sValue == "step")
			return eScalarFunctionInterpolation::Step;

		throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "invalid interpolation: " + sValue);
	}

	std::string CScalarFunctionDefinition::interpolationToString(eScalarFunctionInterpolation interpolation)
	{
		switch (interpolation) {
		case eScalarFunctionInterpolation::Step: return "step";
		default: return "linear";
		}
	}

	eScalarFunctionExtrapolation CScalarFunctionDefinition::stringToExtrapolation(const std::string& sValue)
	{
		if (sValue.empty() || (sValue == "clamp"))
			return eScalarFunctionExtrapolation::Clamp;
		if (sValue == "linear")
			return eScalarFunctionExtrapolation::Linear;
		if (sValue == "error")
			return eScalarFunctionExtrapolation::Error;

		throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "invalid extrapolation: " + sValue);
	}

	std::string CScalarFunctionDefinition::extrapolationToString(eScalarFunctionExtrapolation extrapolation)
	{
		switch (extrapolation) {
		case eScalarFunctionExtrapolation::Linear: return "linear";
		case eScalarFunctionExtrapolation::Error: return "error";
		default: return "clamp";
		}
	}


	CScalarFunction::CScalarFunction(const std::vector<sScalarFunctionPoint>& points, PScalarFunctionDefinition pDefinition)
		: m_Points(points), m_pDefinition(pDefinition)
	{
		if (pDefinition.get() != nullptr)
			pDefinition->validatePoints(points);
		else
			validateBasicRules(points);
	}

	CScalarFunction::~CScalarFunction()
	{
	}

	PScalarFunction CScalarFunction::makeFromJSON(const std::string& sJSON, PScalarFunctionDefinition pDefinition)
	{
		return std::make_shared<CScalarFunction>(parseJSON(sJSON), pDefinition);
	}

	std::vector<sScalarFunctionPoint> CScalarFunction::parseJSON(const std::string& sJSON)
	{
		rapidjson::Document document;
		document.Parse(sJSON.c_str());
		if (document.HasParseError() || !document.IsArray())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, "a scalar function must be a JSON array of [x, y] pairs");

		if (document.Size() > AMC_SCALARFUNCTION_MAXPOINTS)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, "a scalar function allows at most " + std::to_string(AMC_SCALARFUNCTION_MAXPOINTS) + " points");

		std::vector<sScalarFunctionPoint> points;
		points.reserve(document.Size());

		for (rapidjson::SizeType nIndex = 0; nIndex < document.Size(); nIndex++) {
			auto& entry = document[nIndex];
			if (!entry.IsArray() || (entry.Size() != 2) || !entry[0].IsNumber() || !entry[1].IsNumber())
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": expected a pair of numbers [x, y]");

			sScalarFunctionPoint point;
			point.m_dX = entry[0].GetDouble();
			point.m_dY = entry[1].GetDouble();
			points.push_back(point);
		}

		return points;
	}

	std::string CScalarFunction::formatNumber(double dValue)
	{
		if (dValue == 0.0)
			return "0";

		char buffer[64];
		snprintf(buffer, sizeof(buffer), "%.15g", dValue);
		if (strtod(buffer, nullptr) != dValue)
			snprintf(buffer, sizeof(buffer), "%.17g", dValue);

		return std::string(buffer);
	}

	std::string CScalarFunction::pointsToJSON(const std::vector<sScalarFunctionPoint>& points)
	{
		std::string sJSON = "[";
		bool bFirst = true;
		for (auto& point : points) {
			if (!bFirst)
				sJSON += ",";
			bFirst = false;
			sJSON += "[" + formatNumber(point.m_dX) + "," + formatNumber(point.m_dY) + "]";
		}
		sJSON += "]";
		return sJSON;
	}

	void CScalarFunction::validateBasicRules(const std::vector<sScalarFunctionPoint>& points)
	{
		if (points.empty())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, "a scalar function needs at least one point");
		if (points.size() > AMC_SCALARFUNCTION_MAXPOINTS)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, "a scalar function allows at most " + std::to_string(AMC_SCALARFUNCTION_MAXPOINTS) + " points");

		for (size_t nIndex = 0; nIndex < points.size(); nIndex++) {
			auto& point = points[nIndex];
			if (!std::isfinite(point.m_dX) || !std::isfinite(point.m_dY))
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": x and y must be finite numbers");
			if ((nIndex > 0) && (point.m_dX <= points[nIndex - 1].m_dX))
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTION, scalarfunctionPointCaption(nIndex) + ": x must be larger than the x of the previous point");
		}
	}

	std::string CScalarFunction::canonicalizeJSON(const std::string& sJSON, PScalarFunctionDefinition pDefinition)
	{
		auto pScalarFunction = makeFromJSON(sJSON, pDefinition);
		return pScalarFunction->toJSON();
	}

	const std::vector<sScalarFunctionPoint>& CScalarFunction::getPoints()
	{
		return m_Points;
	}

	size_t CScalarFunction::getPointCount()
	{
		return m_Points.size();
	}

	sScalarFunctionPoint CScalarFunction::getPoint(size_t nIndex)
	{
		if (nIndex >= m_Points.size())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDINDEX, "scalar function point index " + std::to_string(nIndex));
		return m_Points[nIndex];
	}

	PScalarFunctionDefinition CScalarFunction::getDefinition()
	{
		return m_pDefinition;
	}

	eScalarFunctionMonotonicity CScalarFunction::getMonotonicity()
	{
		if (m_pDefinition.get() != nullptr)
			return m_pDefinition->getMonotonicity();
		return eScalarFunctionMonotonicity::None;
	}

	eScalarFunctionInterpolation CScalarFunction::getInterpolation()
	{
		if (m_pDefinition.get() != nullptr)
			return m_pDefinition->getInterpolation();
		return eScalarFunctionInterpolation::Linear;
	}

	eScalarFunctionExtrapolation CScalarFunction::getExtrapolation()
	{
		if (m_pDefinition.get() != nullptr)
			return m_pDefinition->getExtrapolation();
		return eScalarFunctionExtrapolation::Clamp;
	}

	void CScalarFunction::getDomain(double& dMinX, double& dMaxX)
	{
		dMinX = m_Points.front().m_dX;
		dMaxX = m_Points.back().m_dX;
	}

	void CScalarFunction::getRange(double& dMinY, double& dMaxY)
	{
		dMinY = m_Points.front().m_dY;
		dMaxY = m_Points.front().m_dY;
		for (auto& point : m_Points) {
			dMinY = std::min(dMinY, point.m_dY);
			dMaxY = std::max(dMaxY, point.m_dY);
		}
	}

	size_t CScalarFunction::findSegment(double dX)
	{
		// Returns i with x[i] <= dX < x[i+1], restricted to [0, count - 2]
		auto iter = std::upper_bound(m_Points.begin(), m_Points.end(), dX, [](double dValue, const sScalarFunctionPoint& point) {
			return dValue < point.m_dX;
		});

		size_t nIndex = (size_t)std::distance(m_Points.begin(), iter);
		if (nIndex > 0)
			nIndex--;
		if (nIndex > m_Points.size() - 2)
			nIndex = m_Points.size() - 2;
		return nIndex;
	}

	double CScalarFunction::evaluate(double dX)
	{
		if (!std::isfinite(dX))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAM, "scalar function evaluation value must be finite");

		size_t nCount = m_Points.size();
		auto& firstPoint = m_Points.front();
		auto& lastPoint = m_Points.back();

		if ((dX < firstPoint.m_dX) || (dX > lastPoint.m_dX)) {
			switch (getExtrapolation()) {
			case eScalarFunctionExtrapolation::Error:
				throw ELibMCCustomException(LIBMC_ERROR_SCALARFUNCTIONVALUEOUTOFDOMAIN, formatNumber(dX));
			case eScalarFunctionExtrapolation::Linear:
				if ((nCount >= 2) && (getInterpolation() == eScalarFunctionInterpolation::Linear)) {
					auto& p0 = (dX < firstPoint.m_dX) ? m_Points[0] : m_Points[nCount - 2];
					auto& p1 = (dX < firstPoint.m_dX) ? m_Points[1] : m_Points[nCount - 1];
					return p0.m_dY + (dX - p0.m_dX) * (p1.m_dY - p0.m_dY) / (p1.m_dX - p0.m_dX);
				}
				return (dX < firstPoint.m_dX) ? firstPoint.m_dY : lastPoint.m_dY;
			default:
				return (dX < firstPoint.m_dX) ? firstPoint.m_dY : lastPoint.m_dY;
			}
		}

		if (nCount == 1)
			return firstPoint.m_dY;

		size_t nSegment = findSegment(dX);
		auto& p0 = m_Points[nSegment];
		auto& p1 = m_Points[nSegment + 1];

		if (getInterpolation() == eScalarFunctionInterpolation::Step)
			return (dX >= p1.m_dX) ? p1.m_dY : p0.m_dY;

		return p0.m_dY + (dX - p0.m_dX) * (p1.m_dY - p0.m_dY) / (p1.m_dX - p0.m_dX);
	}

	bool CScalarFunction::isInvertible()
	{
		if ((m_Points.size() < 2) || (getInterpolation() != eScalarFunctionInterpolation::Linear))
			return false;

		bool bIncreasing = m_Points[1].m_dY > m_Points[0].m_dY;
		for (size_t nIndex = 1; nIndex < m_Points.size(); nIndex++) {
			double dDeltaY = m_Points[nIndex].m_dY - m_Points[nIndex - 1].m_dY;
			if (bIncreasing ? (dDeltaY <= 0.0) : (dDeltaY >= 0.0))
				return false;
		}

		return true;
	}

	double CScalarFunction::evaluateInverse(double dY)
	{
		if (!std::isfinite(dY))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAM, "scalar function evaluation value must be finite");
		if (!isInvertible())
			throw ELibMCInterfaceException(LIBMC_ERROR_SCALARFUNCTIONNOTINVERTIBLE);

		size_t nCount = m_Points.size();
		bool bIncreasing = m_Points[1].m_dY > m_Points[0].m_dY;

		// Lower and upper end of the range, with the neighbouring point for linear extrapolation
		size_t nLowIndex = bIncreasing ? 0 : nCount - 1;
		size_t nLowNeighbour = bIncreasing ? 1 : nCount - 2;
		size_t nHighIndex = bIncreasing ? nCount - 1 : 0;
		size_t nHighNeighbour = bIncreasing ? nCount - 2 : 1;

		auto inverseOnSegment = [](const sScalarFunctionPoint& p0, const sScalarFunctionPoint& p1, double dValue) {
			return p0.m_dX + (dValue - p0.m_dY) * (p1.m_dX - p0.m_dX) / (p1.m_dY - p0.m_dY);
		};

		if ((dY < m_Points[nLowIndex].m_dY) || (dY > m_Points[nHighIndex].m_dY)) {
			bool bBelow = dY < m_Points[nLowIndex].m_dY;
			size_t nEnd = bBelow ? nLowIndex : nHighIndex;
			size_t nNeighbour = bBelow ? nLowNeighbour : nHighNeighbour;

			switch (getExtrapolation()) {
			case eScalarFunctionExtrapolation::Error:
				throw ELibMCCustomException(LIBMC_ERROR_SCALARFUNCTIONVALUEOUTOFDOMAIN, formatNumber(dY));
			case eScalarFunctionExtrapolation::Linear:
				return inverseOnSegment(m_Points[nEnd], m_Points[nNeighbour], dY);
			default:
				return m_Points[nEnd].m_dX;
			}
		}

		for (size_t nIndex = 1; nIndex < nCount; nIndex++) {
			auto& p0 = m_Points[nIndex - 1];
			auto& p1 = m_Points[nIndex];
			double dLow = std::min(p0.m_dY, p1.m_dY);
			double dHigh = std::max(p0.m_dY, p1.m_dY);
			if ((dY >= dLow) && (dY <= dHigh))
				return inverseOnSegment(p0, p1, dY);
		}

		return m_Points[nHighIndex].m_dX;
	}

	std::string CScalarFunction::toJSON()
	{
		return pointsToJSON(m_Points);
	}

}
