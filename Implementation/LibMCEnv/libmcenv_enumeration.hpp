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


Abstract: This is the class declaration of CEnumeration

*/


#ifndef __LIBMCENV_ENUMERATION
#define __LIBMCENV_ENUMERATION

#include "libmcenv_interfaces.hpp"

// Parent classes
#include "libmcenv_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.
#include "amc_enumdefinition.hpp"

#include <functional>

namespace LibMCEnv {
namespace Impl {


/*************************************************************************************************************************
 Class declaration of CEnumeration 
**************************************************************************************************************************/

class CEnumeration : public virtual IEnumeration, public virtual CBase {
private:

	AMC::PEnumDefinition m_pEnumDefinition;

public:

	CEnumeration(AMC::PEnumDefinition pEnumDefinition);

	virtual ~CEnumeration();

	// Runs a core enumeration operation and translates its exceptions into LibMCEnv errors.
	static void translateEnumErrors(const std::function<void()>& operation);

	static LibMCEnv::eEnumerationOptionStatus convertStatus(AMC::eEnumOptionStatus status);

	std::string GetName() override;

	std::string GetDescription() override;

	LibMCEnv_uint32 GetOptionCount() override;

	void GetOption(const LibMCEnv_uint32 nIndex, std::string & sValue, std::string & sCaption, LibMCEnv::eEnumerationOptionStatus & eStatus) override;

	bool HasOption(const std::string & sValue) override;

	LibMCEnv::eEnumerationOptionStatus GetOptionStatus(const std::string & sValue) override;

	std::string GetOptionCaption(const std::string & sValue) override;

	std::string ResolveValue(const std::string & sValue) override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_ENUMERATION
