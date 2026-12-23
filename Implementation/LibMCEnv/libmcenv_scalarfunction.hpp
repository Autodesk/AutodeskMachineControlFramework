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


Abstract: This is the class declaration of CScalarFunction

*/


#ifndef __LIBMCENV_SCALARFUNCTION
#define __LIBMCENV_SCALARFUNCTION

#include "libmcenv_interfaces.hpp"

// Parent classes
#include "libmcenv_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.
#include "amc_scalarfunction.hpp"

#include <functional>

namespace LibMCEnv {
namespace Impl {


/*************************************************************************************************************************
 Class declaration of CScalarFunction 
**************************************************************************************************************************/

class CScalarFunction : public virtual IScalarFunction, public virtual CBase {
private:

	AMC::PScalarFunction m_pScalarFunction;

public:

	CScalarFunction(AMC::PScalarFunction pScalarFunction);

	virtual ~CScalarFunction();

	AMC::PScalarFunction getScalarFunctionInstance();

	// Runs a core scalar function operation and translates its exceptions into LibMCEnv errors.
	static void translateScalarFunctionErrors(const std::function<void()>& operation);

	static AMC::PScalarFunction makeFromArrays(const LibMCEnv_uint64 nXValuesBufferSize, const LibMCEnv_double* pXValuesBuffer, const LibMCEnv_uint64 nYValuesBufferSize, const LibMCEnv_double* pYValuesBuffer);

	LibMCEnv_uint32 GetPointCount() override;

	void GetPoint(const LibMCEnv_uint32 nIndex, LibMCEnv_double & dX, LibMCEnv_double & dY) override;

	void GetPoints(LibMCEnv_uint64 nXValuesBufferSize, LibMCEnv_uint64* pXValuesNeededCount, LibMCEnv_double * pXValuesBuffer, LibMCEnv_uint64 nYValuesBufferSize, LibMCEnv_uint64* pYValuesNeededCount, LibMCEnv_double * pYValuesBuffer) override;

	void GetDomain(LibMCEnv_double & dMinX, LibMCEnv_double & dMaxX) override;

	void GetRange(LibMCEnv_double & dMinY, LibMCEnv_double & dMaxY) override;

	LibMCEnv::eScalarFunctionMonotonicity GetMonotonicity() override;

	LibMCEnv::eScalarFunctionInterpolation GetInterpolation() override;

	LibMCEnv::eScalarFunctionExtrapolation GetExtrapolation() override;

	LibMCEnv_double Evaluate(const LibMCEnv_double dX) override;

	bool IsInvertible() override;

	LibMCEnv_double EvaluateInverse(const LibMCEnv_double dY) override;

	std::string ToJSON() override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_SCALARFUNCTION
