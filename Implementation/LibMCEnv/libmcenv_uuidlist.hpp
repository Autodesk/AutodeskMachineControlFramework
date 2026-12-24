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


Abstract: This is the class declaration of CUUIDList

*/


#ifndef __LIBMCENV_UUIDLIST
#define __LIBMCENV_UUIDLIST

#include "libmcenv_interfaces.hpp"

// Parent classes
#include "libmcenv_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.
#include "amc_uuidlist.hpp"

#include <functional>
#include <vector>
#include <string>

namespace LibMCEnv {
namespace Impl {


/*************************************************************************************************************************
 Class declaration of CUUIDList 
**************************************************************************************************************************/

class CUUIDList : public virtual IUUIDList, public virtual CBase {
private:

	// Canonical, distinct UUIDs. Validated against a declaration only when the list is set.
	std::vector<std::string> m_Items;

public:

	CUUIDList();

	CUUIDList(AMC::PUUIDList pUUIDList);

	virtual ~CUUIDList();

	// Runs a core UUID list operation and translates its exceptions into LibMCEnv errors.
	static void translateUUIDListErrors(const std::function<void()>& operation);

	// Validates and canonicalizes the list against a declaration (may be nullptr).
	AMC::PUUIDList makeUUIDList(const AMC::CUUIDListDefinition* pDefinition);

	LibMCEnv_uint32 GetCount() override;

	std::string GetUUID(const LibMCEnv_uint32 nIndex) override;

	bool Contains(const std::string & sUUID) override;

	void Add(const std::string & sUUID) override;

	bool Remove(const std::string & sUUID) override;

	void Clear() override;

	std::string ToJSON() override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_UUIDLIST
