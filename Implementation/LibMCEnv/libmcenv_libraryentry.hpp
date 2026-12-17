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


#ifndef __LIBMCENV_LIBRARYENTRY
#define __LIBMCENV_LIBRARYENTRY

#include "libmcenv_interfaces.hpp"

#include "libmcenv_base.hpp"
#include "libmcenv_iterator.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

#include "libmcenv_librarycommon.hpp"

namespace LibMCEnv {
namespace Impl {

class CLibraryEntry : public virtual ILibraryEntry, public virtual CBase {
private:

	sLibraryEnvironment m_Environment;
	LibMCData::PLibraryKind m_pKind;
	LibMCData::PLibraryEntry m_pEntry;

	// Throws if the version does not belong to the entry or is not on the branch of the runtime schema version.
	LibMCData::PLibraryEntryVersion findRuntimeBranchVersion(const std::string& sVersionUUID);

public:

	CLibraryEntry(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry);

	virtual ~CLibraryEntry();

	const sLibraryEnvironment& getEnvironment();
	LibMCData::PLibraryKind getDataKind();
	LibMCData::PLibraryEntry getDataEntry();

	std::string GetUUID() override;

	std::string GetName() override;

	std::string GetDescription() override;

	std::string GetGroupUUID() override;

	bool IsArchived() override;

	std::string GetTimestamp() override;

	void Update(const std::string& sName, const std::string& sDescription, const std::string& sGroupUUID, const bool bArchived) override;

	ILibraryEntryWorkingCopy* CreateWorkingCopy() override;

	ILibraryEntryVersionIterator* ListVersions() override;

	ILibraryEntryVersion* FindVersion(const std::string& sVersionUUID) override;

	std::string GetBranchHeadUUID(const LibMCEnv_uint32 nSchemaVersion) override;

	std::string GetReleasedVersionUUID(const LibMCEnv_uint32 nSchemaVersion) override;

	void ReleaseVersion(const std::string& sVersionUUID) override;

	ILibraryEntryVersion* RestoreVersion(const std::string& sVersionUUID, const std::string& sUserUUID) override;

	void SwitchBranchHead(const std::string& sVersionUUID) override;

	std::string Export(const std::string& sVersionUUID) override;

};

class CLibraryEntryIterator : public virtual ILibraryEntryIterator, public virtual CIterator {
public:

	CLibraryEntryIterator();

	virtual ~CLibraryEntryIterator();

	IIterator* Clone() override;

	void addEntry(std::shared_ptr<CLibraryEntry> pEntry);

	ILibraryEntry* GetCurrent() override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_LIBRARYENTRY
