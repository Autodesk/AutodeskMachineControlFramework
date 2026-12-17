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


#ifndef __LIBMCENV_LIBRARYENTRYVERSION
#define __LIBMCENV_LIBRARYENTRYVERSION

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

class CLibraryEntryVersion : public virtual ILibraryEntryVersion, public virtual CBase {
private:

	LibMCData::PLibraryEntryVersion m_pVersion;

public:

	CLibraryEntryVersion(LibMCData::PLibraryEntryVersion pVersion);

	virtual ~CLibraryEntryVersion();

	LibMCData::PLibraryEntryVersion getDataVersion();

	std::string GetUUID() override;

	std::string GetEntryUUID() override;

	LibMCEnv_uint32 GetVersionNumber() override;

	LibMCEnv_uint32 GetSchemaVersion() override;

	std::string GetParentUUID() override;

	std::string GetRestoredFromUUID() override;

	std::string GetElevatedFromUUID() override;

	std::string GetName() override;

	bool IsReleased() override;

	std::string GetSettingsXML() override;

	std::string GetSequencesXML() override;

	std::string GetUserUUID() override;

	std::string GetTimestamp() override;

};

class CLibraryEntryVersionIterator : public virtual ILibraryEntryVersionIterator, public virtual CIterator {
public:

	CLibraryEntryVersionIterator(LibMCData::PLibraryEntryVersionIterator pIterator);

	CLibraryEntryVersionIterator();

	virtual ~CLibraryEntryVersionIterator();

	IIterator* Clone() override;

	ILibraryEntryVersion* GetCurrent() override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_LIBRARYENTRYVERSION
