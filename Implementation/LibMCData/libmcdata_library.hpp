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

Abstract: Class declarations of the library storage (kinds, schemas, groups, entries, entry versions and assets)

*/


#ifndef __LIBMCDATA_LIBRARY
#define __LIBMCDATA_LIBRARY

#include "libmcdata_interfaces.hpp"

#include "libmcdata_base.hpp"
#include "libmcdata_iterator.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

#include "amcdata_sqlhandler.hpp"

#include <memory>
#include <string>

namespace LibMCData {
namespace Impl {

	struct sLibraryXSDData {
		std::string m_sUUID;
		std::string m_sKindUUID;
		uint32_t m_nSchemaVersion = 0;
		uint32_t m_nMinReaderVersion = 0;
		std::string m_sXSDString;
		std::string m_sTimestamp;
	};

	struct sLibraryGroupData {
		std::string m_sUUID;
		std::string m_sKindUUID;
		std::string m_sName;
		int64_t m_nSortOrder = 0;
		std::string m_sTimestamp;
	};

	struct sLibraryEntryVersionData {
		std::string m_sUUID;
		std::string m_sEntryUUID;
		std::string m_sXSDUUID;
		uint32_t m_nSchemaVersion = 0;
		uint32_t m_nVersionNumber = 0;
		std::string m_sParentUUID;
		std::string m_sRestoredFromUUID;
		std::string m_sElevatedFromUUID;
		std::string m_sName;
		bool m_bReleased = false;
		std::string m_sSettingsXML;
		std::string m_sSequencesXML;
		std::string m_sSHA256;
		std::string m_sUserUUID;
		std::string m_sTimestamp;
	};

	struct sLibraryEntryData {
		std::string m_sUUID;
		std::string m_sKindUUID;
		std::string m_sGroupUUID;
		std::string m_sName;
		std::string m_sDescription;
		bool m_bArchived = false;
		std::string m_sUserUUID;
		std::string m_sTimestamp;
	};

	struct sLibraryAssetData {
		std::string m_sUUID;
		std::string m_sKindUUID;
		std::string m_sStreamUUID;
		std::string m_sSHA256;
		std::string m_sFileName;
		std::string m_sMimeType;
		uint64_t m_nSize = 0;
		std::string m_sUserUUID;
		std::string m_sTimestamp;
	};

	struct sLibraryKindData {
		std::string m_sUUID;
		std::string m_sSchemaType;
		std::string m_sName;
		std::string m_sTimestamp;
	};

	class CLibraryXSD : public virtual ILibraryXSD, public virtual CBase {
	private:
		sLibraryXSDData m_Data;
	public:
		CLibraryXSD(const sLibraryXSDData& data);
		const sLibraryXSDData& getData() { return m_Data; }
		std::string GetUUID() override;
		std::string GetKindUUID() override;
		LibMCData_uint32 GetSchemaVersion() override;
		LibMCData_uint32 GetMinReaderVersion() override;
		std::string GetXSDString() override;
		std::string GetTimestamp() override;
	};

	class CLibraryXSDIterator : public virtual ILibraryXSDIterator, public virtual CIterator {
	public:
		void addData(const sLibraryXSDData& data);
		ILibraryXSD* GetCurrent() override;
		ILibraryXSDIterator* Clone() override;
	};

	class CLibraryGroup : public virtual ILibraryGroup, public virtual CBase {
	private:
		sLibraryGroupData m_Data;
	public:
		CLibraryGroup(const sLibraryGroupData& data);
		const sLibraryGroupData& getData() { return m_Data; }
		std::string GetUUID() override;
		std::string GetKindUUID() override;
		std::string GetName() override;
		LibMCData_int64 GetSortOrder() override;
		std::string GetTimestamp() override;
	};

	class CLibraryGroupIterator : public virtual ILibraryGroupIterator, public virtual CIterator {
	public:
		void addData(const sLibraryGroupData& data);
		ILibraryGroup* GetCurrent() override;
		ILibraryGroupIterator* Clone() override;
	};

	class CLibraryEntryVersion : public virtual ILibraryEntryVersion, public virtual CBase {
	private:
		sLibraryEntryVersionData m_Data;
	public:
		CLibraryEntryVersion(const sLibraryEntryVersionData& data);
		const sLibraryEntryVersionData& getData() { return m_Data; }
		std::string GetUUID() override;
		std::string GetEntryUUID() override;
		std::string GetXSDUUID() override;
		LibMCData_uint32 GetSchemaVersion() override;
		LibMCData_uint32 GetVersionNumber() override;
		std::string GetParentUUID() override;
		std::string GetRestoredFromUUID() override;
		std::string GetElevatedFromUUID() override;
		std::string GetName() override;
		bool IsReleased() override;
		std::string GetSettingsXML() override;
		std::string GetSequencesXML() override;
		std::string GetSHA256() override;
		std::string GetUserUUID() override;
		std::string GetTimestamp() override;
	};

	class CLibraryEntryVersionIterator : public virtual ILibraryEntryVersionIterator, public virtual CIterator {
	public:
		void addData(const sLibraryEntryVersionData& data);
		ILibraryEntryVersion* GetCurrent() override;
		ILibraryEntryVersionIterator* Clone() override;
	};

	class CLibraryEntry : public virtual ILibraryEntry, public virtual CBase {
	private:
		AMCData::PSQLHandler m_pSQLHandler;
		sLibraryEntryData m_Data;

	public:
		CLibraryEntry(AMCData::PSQLHandler pSQLHandler, const sLibraryEntryData& data);
		const sLibraryEntryData& getData() { return m_Data; }

		static sLibraryEntryVersionData findVersionData(AMCData::PSQLHandler pSQLHandler, const std::string& sEntryUUID, const std::string& sVersionUUID, bool& bFound);

		std::string GetUUID() override;
		std::string GetKindUUID() override;
		std::string GetGroupUUID() override;
		std::string GetName() override;
		std::string GetDescription() override;
		bool IsArchived() override;
		std::string GetUserUUID() override;
		std::string GetTimestamp() override;
		void Update(const std::string& sName, const std::string& sDescription, const std::string& sGroupUUID, const bool bArchived) override;
		ILibraryEntryVersion* CreateVersion(const std::string& sXSDUUID, const std::string& sParentUUID, const std::string& sRestoredFromUUID, const std::string& sElevatedFromUUID, const std::string& sName, const std::string& sSettingsXML, const std::string& sSequencesXML, const std::string& sUserUUID, const bool bReleased, const bool bUpdateBranchHead) override;
		ILibraryEntryVersionIterator* ListVersions() override;
		ILibraryEntryVersion* FindVersion(const std::string& sVersionUUID) override;
		std::string GetBranchHeadUUID(const LibMCData_uint32 nSchemaVersion) override;
		void SetBranchHead(const LibMCData_uint32 nSchemaVersion, const std::string& sHeadVersionUUID) override;
		std::string GetReleasedVersionUUID(const LibMCData_uint32 nSchemaVersion) override;
		void ReleaseVersion(const std::string& sVersionUUID) override;
		void ListBranchSchemaVersions(LibMCData_uint64 nSchemaVersionsBufferSize, LibMCData_uint64* pSchemaVersionsNeededCount, LibMCData_uint32* pSchemaVersionsBuffer) override;
	};

	class CLibraryEntryIterator : public virtual ILibraryEntryIterator, public virtual CIterator {
	private:
		AMCData::PSQLHandler m_pSQLHandler;
	public:
		CLibraryEntryIterator(AMCData::PSQLHandler pSQLHandler);
		void addData(const sLibraryEntryData& data);
		ILibraryEntry* GetCurrent() override;
		ILibraryEntryIterator* Clone() override;
	};

	class CLibraryAsset : public virtual ILibraryAsset, public virtual CBase {
	private:
		sLibraryAssetData m_Data;
	public:
		CLibraryAsset(const sLibraryAssetData& data);
		std::string GetUUID() override;
		std::string GetKindUUID() override;
		std::string GetStreamUUID() override;
		std::string GetSHA256() override;
		std::string GetFileName() override;
		std::string GetMimeType() override;
		LibMCData_uint64 GetSize() override;
		std::string GetUserUUID() override;
		std::string GetTimestamp() override;
	};

	class CLibraryKind : public virtual ILibraryKind, public virtual CBase {
	private:
		AMCData::PSQLHandler m_pSQLHandler;
		sLibraryKindData m_Data;

		void checkGroupBelongsToKind(const std::string& sGroupUUID);
		ILibraryAsset* findAsset(const std::string& sColumn, const std::string& sValue);

	public:
		CLibraryKind(AMCData::PSQLHandler pSQLHandler, const sLibraryKindData& data);
		const sLibraryKindData& getData() { return m_Data; }

		static ILibraryKindIterator* listKinds(AMCData::PSQLHandler pSQLHandler);
		static CLibraryKind* findKind(AMCData::PSQLHandler pSQLHandler, const std::string& sColumn, const std::string& sValue);
		static CLibraryKind* createKind(AMCData::PSQLHandler pSQLHandler, const std::string& sSchemaType, const std::string& sName);

		std::string GetUUID() override;
		std::string GetSchemaType() override;
		std::string GetName() override;
		std::string GetTimestamp() override;
		std::string GetSelectedEntryUUID() override;
		void SetSelectedEntryUUID(const std::string& sEntryUUID) override;
		ILibraryXSD* RegisterXSD(const std::string& sXSDString, const LibMCData_uint32 nSchemaVersion, const LibMCData_uint32 nMinReaderVersion) override;
		ILibraryXSD* FindXSDBySchemaVersion(const LibMCData_uint32 nSchemaVersion) override;
		ILibraryXSD* FindXSDByUUID(const std::string& sXSDUUID) override;
		ILibraryXSDIterator* ListXSDs() override;
		ILibraryGroup* CreateGroup(const std::string& sName, const LibMCData_int64 nSortOrder) override;
		void UpdateGroup(const std::string& sGroupUUID, const std::string& sName, const LibMCData_int64 nSortOrder) override;
		void DeleteGroup(const std::string& sGroupUUID) override;
		ILibraryGroup* FindGroup(const std::string& sGroupUUID) override;
		ILibraryGroupIterator* ListGroups() override;
		ILibraryEntry* CreateEntry(const std::string& sEntryUUID, const std::string& sName, const std::string& sDescription, const std::string& sGroupUUID, const std::string& sUserUUID) override;
		ILibraryEntry* FindEntry(const std::string& sEntryUUID) override;
		ILibraryEntryIterator* ListEntries() override;
		ILibraryAsset* CreateAsset(const std::string& sStreamUUID, const std::string& sSHA256, const std::string& sFileName, const std::string& sMimeType, const LibMCData_uint64 nSize, const std::string& sUserUUID) override;
		ILibraryAsset* FindAssetByUUID(const std::string& sAssetUUID) override;
		ILibraryAsset* FindAssetBySHA256(const std::string& sSHA256) override;
	};

	class CLibraryKindIterator : public virtual ILibraryKindIterator, public virtual CIterator {
	private:
		AMCData::PSQLHandler m_pSQLHandler;
	public:
		CLibraryKindIterator(AMCData::PSQLHandler pSQLHandler);
		void addData(const sLibraryKindData& data);
		ILibraryKind* GetCurrent() override;
		ILibraryKindIterator* Clone() override;
	};

} // namespace Impl
} // namespace LibMCData

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCDATA_LIBRARY
