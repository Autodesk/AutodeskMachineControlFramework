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


#ifndef __LIBMCENV_LIBRARYGROUP
#define __LIBMCENV_LIBRARYGROUP

#include "libmcenv_interfaces.hpp"

#include "libmcenv_base.hpp"
#include "libmcenv_iterator.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

#include "libmcdata_dynamic.hpp"

namespace LibMCEnv {
namespace Impl {

class CLibraryGroup : public virtual ILibraryGroup, public virtual CBase {
private:

	LibMCData::PLibraryGroup m_pGroup;

public:

	CLibraryGroup(LibMCData::PLibraryGroup pGroup);

	virtual ~CLibraryGroup();

	LibMCData::PLibraryGroup getDataGroup();

	std::string GetUUID() override;

	std::string GetName() override;

	LibMCEnv_int64 GetSortOrder() override;

};

class CLibraryGroupIterator : public virtual ILibraryGroupIterator, public virtual CIterator {
public:

	CLibraryGroupIterator(LibMCData::PLibraryGroupIterator pIterator);

	CLibraryGroupIterator();

	virtual ~CLibraryGroupIterator();

	IIterator* Clone() override;

	ILibraryGroup* GetCurrent() override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_LIBRARYGROUP
