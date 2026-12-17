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


#ifndef __LIBMCENV_LIBRARYKIND
#define __LIBMCENV_LIBRARYKIND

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

class CLibraryKind : public virtual ILibraryKind, public virtual CBase {
private:

	sLibraryEnvironment m_Environment;
	LibMCData::PLibraryKind m_pKind;

	AMC::PConfigurationRegistry getRegistry();

	LibMCData::PLibraryEntry findEntryInternal(const std::string& sEntryUUID);

	std::vector<AMC::sLibrarySlot> getSlots();

	void addMigrationStep(const AMC::sConfigurationMigrationStep& step);

public:

	CLibraryKind(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind);

	virtual ~CLibraryKind();

	const sLibraryEnvironment& getEnvironment();
	LibMCData::PLibraryKind getDataKind();

	std::string GetUUID() override;

	std::string GetSchemaType() override;

	std::string GetName() override;

	bool EnsureXSDVersion(const std::string& sXSDString, const LibMCEnv_uint32 nSchemaVersion, const LibMCEnv_uint32 nMinReaderVersion, const std::string& sDefaultSettingsXML) override;

	bool EnsureXSDVersionFromParameterDefaults(const std::string& sXSDString, const LibMCEnv_uint32 nSchemaVersion, const LibMCEnv_uint32 nMinReaderVersion) override;

	LibMCEnv_uint32 GetRuntimeSchemaVersion() override;

	void AddMoveMigrationStep(const LibMCEnv_uint32 nTargetSchemaVersion, const std::string& sFromPath, const std::string& sToPath) override;

	void AddLinearConversionMigrationStep(const LibMCEnv_uint32 nTargetSchemaVersion, const std::string& sPath, const LibMCEnv_double dFactor, const LibMCEnv_double dOffset) override;

	void RegisterSlot(const std::string& sSlotName, const std::string& sStateMachine, const bool bRequired, const std::string& sDefaultResourceName) override;

	LibMCEnv_uint32 GetSlotCount() override;

	std::string GetSlotName(const LibMCEnv_uint32 nIndex) override;

	std::string GetSlotStateMachine(const std::string& sSlotName) override;

	std::string CreateGroup(const std::string& sName, const LibMCEnv_int64 nSortOrder) override;

	void UpdateGroup(const std::string& sGroupUUID, const std::string& sName, const LibMCEnv_int64 nSortOrder) override;

	void DeleteGroup(const std::string& sGroupUUID) override;

	ILibraryGroupIterator* ListGroups() override;

	ILibraryEntry* CreateEntry(const std::string& sName, const std::string& sDescription, const std::string& sGroupUUID, const std::string& sUserUUID) override;

	ILibraryEntry* DuplicateEntry(const std::string& sSourceEntryUUID, const std::string& sName, const std::string& sUserUUID) override;

	ILibraryEntry* FindEntry(const std::string& sEntryUUID) override;

	ILibraryEntryIterator* ListEntries(const bool bIncludeArchived) override;

	ILibraryEntry* ImportEntry(const std::string& sPackageXML, const std::string& sUserUUID) override;

	std::string GetSelectedEntryUUID() override;

	void SelectEntry(const std::string& sEntryUUID) override;

	void LoadEntry(const std::string& sEntryUUID, const bool bReleasedOnly) override;

	bool LoadSelectedEntry(const bool bReleasedOnly) override;

	void LoadEntryVersion(const std::string& sEntryUUID, const std::string& sVersionUUID) override;

	void UnloadEntry() override;

	bool IsEntryLoaded() override;

	std::string GetLoadedEntryUUID() override;

	std::string GetLoadedVersionUUID() override;

	LibMCEnv_uint32 ElevateAllEntries(const std::string& sUserUUID) override;

};

class CLibraryKindIterator : public virtual ILibraryKindIterator, public virtual CIterator {
public:

	CLibraryKindIterator(const sLibraryEnvironment& environment, LibMCData::PLibraryKindIterator pIterator);

	CLibraryKindIterator();

	virtual ~CLibraryKindIterator();

	IIterator* Clone() override;

	ILibraryKind* GetCurrent() override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_LIBRARYKIND
