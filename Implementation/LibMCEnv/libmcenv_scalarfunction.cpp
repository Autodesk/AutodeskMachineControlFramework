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


Abstract: This is a stub class definition of CScalarFunction

*/

#include "libmcenv_scalarfunction.hpp"
#include "libmcenv_interfaceexception.hpp"

// Include custom headers here.
#include "libmc_exceptiontypes.hpp"

using namespace LibMCEnv::Impl;

/*************************************************************************************************************************
 Class definition of CScalarFunction 
**************************************************************************************************************************/

CScalarFunction::CScalarFunction(AMC::PScalarFunction pScalarFunction)
	: m_pScalarFunction(pScalarFunction)
{
	if (pScalarFunction.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
}

CScalarFunction::~CScalarFunction()
{
}

AMC::PScalarFunction CScalarFunction::getScalarFunctionInstance()
{
	return m_pScalarFunction;
}

void CScalarFunction::translateScalarFunctionErrors(const std::function<void()>& operation)
{
	try {
		operation();
	}
	catch (ELibMCInterfaceException& E) {
		switch (E.getErrorCode()) {
		case LIBMC_ERROR_SCALARFUNCTIONNOTINVERTIBLE:
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_SCALARFUNCTIONNOTINVERTIBLE, E.what());
		case LIBMC_ERROR_SCALARFUNCTIONVALUEOUTOFDOMAIN:
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_SCALARFUNCTIONVALUEOUTOFDOMAIN, E.what());
		case LIBMC_ERROR_INVALIDINDEX:
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDSCALARFUNCTIONPOINTINDEX, E.what());
		case LIBMC_ERROR_INVALIDPARAM:
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, E.what());
		default:
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, E.what());
		}
	}
}

AMC::PScalarFunction CScalarFunction::makeFromArrays(const LibMCEnv_uint64 nXValuesBufferSize, const LibMCEnv_double* pXValuesBuffer, const LibMCEnv_uint64 nYValuesBufferSize, const LibMCEnv_double* pYValuesBuffer)
{
	if ((nXValuesBufferSize == 0) || (pXValuesBuffer == nullptr) || (pYValuesBuffer == nullptr))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, "a scalar function needs at least one point");
	if (nXValuesBufferSize != nYValuesBufferSize)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, "x and y arrays must have the same number of values");
	if (nXValuesBufferSize > AMC_SCALARFUNCTION_MAXPOINTS)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, "a scalar function allows at most " + std::to_string(AMC_SCALARFUNCTION_MAXPOINTS) + " points");

	std::vector<AMC::sScalarFunctionPoint> points;
	points.resize((size_t)nXValuesBufferSize);
	for (size_t nIndex = 0; nIndex < points.size(); nIndex++) {
		points[nIndex].m_dX = pXValuesBuffer[nIndex];
		points[nIndex].m_dY = pYValuesBuffer[nIndex];
	}

	AMC::PScalarFunction pScalarFunction;
	translateScalarFunctionErrors([&]() {
		pScalarFunction = std::make_shared<AMC::CScalarFunction>(points, nullptr);
	});
	return pScalarFunction;
}

LibMCEnv_uint32 CScalarFunction::GetPointCount()
{
	return (LibMCEnv_uint32)m_pScalarFunction->getPointCount();
}

void CScalarFunction::GetPoint(const LibMCEnv_uint32 nIndex, LibMCEnv_double & dX, LibMCEnv_double & dY)
{
	translateScalarFunctionErrors([&]() {
		auto point = m_pScalarFunction->getPoint(nIndex);
		dX = point.m_dX;
		dY = point.m_dY;
	});
}

void CScalarFunction::GetPoints(LibMCEnv_uint64 nXValuesBufferSize, LibMCEnv_uint64* pXValuesNeededCount, LibMCEnv_double * pXValuesBuffer, LibMCEnv_uint64 nYValuesBufferSize, LibMCEnv_uint64* pYValuesNeededCount, LibMCEnv_double * pYValuesBuffer)
{
	auto& points = m_pScalarFunction->getPoints();
	LibMCEnv_uint64 nCount = points.size();

	if (pXValuesNeededCount != nullptr)
		*pXValuesNeededCount = nCount;
	if (pYValuesNeededCount != nullptr)
		*pYValuesNeededCount = nCount;

	// Report both required counts, but only publish coordinates if both destinations fit.
	if (((pXValuesBuffer != nullptr) && (nXValuesBufferSize < nCount)) ||
		((pYValuesBuffer != nullptr) && (nYValuesBufferSize < nCount)))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_BUFFERTOOSMALL);

	if (pXValuesBuffer != nullptr) {
		for (size_t nIndex = 0; nIndex < points.size(); nIndex++)
			pXValuesBuffer[nIndex] = points[nIndex].m_dX;
	}

	if (pYValuesBuffer != nullptr) {
		for (size_t nIndex = 0; nIndex < points.size(); nIndex++)
			pYValuesBuffer[nIndex] = points[nIndex].m_dY;
	}
}

void CScalarFunction::GetDomain(LibMCEnv_double & dMinX, LibMCEnv_double & dMaxX)
{
	m_pScalarFunction->getDomain(dMinX, dMaxX);
}

void CScalarFunction::GetRange(LibMCEnv_double & dMinY, LibMCEnv_double & dMaxY)
{
	m_pScalarFunction->getRange(dMinY, dMaxY);
}

LibMCEnv::eScalarFunctionMonotonicity CScalarFunction::GetMonotonicity()
{
	switch (m_pScalarFunction->getMonotonicity()) {
	case AMC::eScalarFunctionMonotonicity::Increasing: return LibMCEnv::eScalarFunctionMonotonicity::Increasing;
	case AMC::eScalarFunctionMonotonicity::StrictlyIncreasing: return LibMCEnv::eScalarFunctionMonotonicity::StrictlyIncreasing;
	case AMC::eScalarFunctionMonotonicity::Decreasing: return LibMCEnv::eScalarFunctionMonotonicity::Decreasing;
	case AMC::eScalarFunctionMonotonicity::StrictlyDecreasing: return LibMCEnv::eScalarFunctionMonotonicity::StrictlyDecreasing;
	default: return LibMCEnv::eScalarFunctionMonotonicity::None;
	}
}

LibMCEnv::eScalarFunctionInterpolation CScalarFunction::GetInterpolation()
{
	switch (m_pScalarFunction->getInterpolation()) {
	case AMC::eScalarFunctionInterpolation::Step: return LibMCEnv::eScalarFunctionInterpolation::Step;
	default: return LibMCEnv::eScalarFunctionInterpolation::Linear;
	}
}

LibMCEnv::eScalarFunctionExtrapolation CScalarFunction::GetExtrapolation()
{
	switch (m_pScalarFunction->getExtrapolation()) {
	case AMC::eScalarFunctionExtrapolation::Linear: return LibMCEnv::eScalarFunctionExtrapolation::Linear;
	case AMC::eScalarFunctionExtrapolation::Error: return LibMCEnv::eScalarFunctionExtrapolation::Error;
	default: return LibMCEnv::eScalarFunctionExtrapolation::Clamp;
	}
}

LibMCEnv_double CScalarFunction::Evaluate(const LibMCEnv_double dX)
{
	double dResult = 0.0;
	translateScalarFunctionErrors([&]() {
		dResult = m_pScalarFunction->evaluate(dX);
	});
	return dResult;
}

bool CScalarFunction::IsInvertible()
{
	return m_pScalarFunction->isInvertible();
}

LibMCEnv_double CScalarFunction::EvaluateInverse(const LibMCEnv_double dY)
{
	double dResult = 0.0;
	translateScalarFunctionErrors([&]() {
		dResult = m_pScalarFunction->evaluateInverse(dY);
	});
	return dResult;
}

std::string CScalarFunction::ToJSON()
{
	return m_pScalarFunction->toJSON();
}
