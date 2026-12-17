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

Abstract: Implementation of the library storage (kinds, schemas, groups, entries, entry versions and assets)

*/

#include "libmcdata_library.hpp"
#include "libmcdata_interfaceexception.hpp"

#include "common_utils.hpp"
#include "common_chrono.hpp"

#include <vector>
#include <cctype>

using namespace LibMCData::Impl;

#define LIBRARY_MAXNAMELENGTH 256
#define LIBRARY_MAXDESCRIPTIONLENGTH 1024
#define LIBRARY_MAXSCHEMATYPELENGTH 256

namespace {

	const char* const sXSDColumns = "uuid, kinduuid, schemaversion, minreaderversion, xsdstring, timestamp";
	const char* const sGroupColumns = "uuid, kinduuid, name, sortorder, timestamp";
	const char* const sEntryColumns = "uuid, kinduuid, groupuuid, name, description, archived, useruuid, timestamp";
	const char* const sVersionColumns = "uuid, entryuuid, xsduuid, schemaversion, versionnumber, parentversionuuid, restoredfromuuid, elevatedfromuuid, name, released, settingsxml, sequencesxml, sha256, useruuid, timestamp";
	const char* const sAssetColumns = "uuid, kinduuid, streamuuid, sha256, filename, mimetype, size, useruuid, timestamp";
	const char* const sKindColumns = "uuid, schematype, name, timestamp";

	std::string normalizeOptionalUUID(const std::string& sUUID)
	{
		if (sUUID.empty())
			return "";
		return AMCCommon::CUtils::normalizeUUIDString(sUUID);
	}

	std::string readOptionalUUID(AMCData::PSQLStatement pStatement, uint32_t nColumn)
	{
		if (pStatement->columnIsNull(nColumn))
			return "";
		return normalizeOptionalUUID(pStatement->getColumnString(nColumn));
	}

	std::string checkLibraryName(const std::string& sName)
	{
		std::string sTrimmed = AMCCommon::CUtils::trimString(sName);
		if (sTrimmed.empty() || (sTrimmed.length() > LIBRARY_MAXNAMELENGTH))
			throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDLIBRARYNAME, sName);
		return sTrimmed;
	}

	std::string checkLibraryDescription(const std::string& sDescription)
	{
		if (sDescription.length() > LIBRARY_MAXDESCRIPTIONLENGTH)
			throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDLIBRARYDESCRIPTION);
		return sDescription;
	}

	void checkSchemaType(const std::string& sSchemaType)
	{
		if (sSchemaType.empty() || (sSchemaType.length() > LIBRARY_MAXSCHEMATYPELENGTH))
			throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDLIBRARYSCHEMATYPE, sSchemaType);

		for (char cChar : sSchemaType) {
			bool bValid = std::isalnum(static_cast<unsigned char>(cChar)) || (cChar == '.') || (cChar == '_') || (cChar == '-');
			if (!bValid)
				throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDLIBRARYSCHEMATYPE, sSchemaType);
		}
	}

	sLibraryXSDData readXSD(AMCData::PSQLStatement pStatement)
	{
		sLibraryXSDData data;
		data.m_sUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(1));
		data.m_sKindUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(2));
		data.m_nSchemaVersion = static_cast<uint32_t>(pStatement->getColumnInt(3));
		data.m_nMinReaderVersion = static_cast<uint32_t>(pStatement->getColumnInt(4));
		if ((data.m_nMinReaderVersion == 0) || (data.m_nMinReaderVersion > data.m_nSchemaVersion))
			data.m_nMinReaderVersion = data.m_nSchemaVersion;
		data.m_sXSDString = pStatement->getColumnString(5);
		data.m_sTimestamp = pStatement->getColumnString(6);
		return data;
	}

	sLibraryGroupData readGroup(AMCData::PSQLStatement pStatement)
	{
		sLibraryGroupData data;
		data.m_sUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(1));
		data.m_sKindUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(2));
		data.m_sName = pStatement->getColumnString(3);
		data.m_nSortOrder = pStatement->getColumnInt64(4);
		data.m_sTimestamp = pStatement->getColumnString(5);
		return data;
	}

	sLibraryEntryData readEntry(AMCData::PSQLStatement pStatement)
	{
		sLibraryEntryData data;
		data.m_sUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(1));
		data.m_sKindUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(2));
		data.m_sGroupUUID = readOptionalUUID(pStatement, 3);
		data.m_sName = pStatement->getColumnString(4);
		data.m_sDescription = pStatement->getColumnString(5);
		data.m_bArchived = (pStatement->getColumnInt(6) != 0);
		data.m_sUserUUID = readOptionalUUID(pStatement, 7);
		data.m_sTimestamp = pStatement->getColumnString(8);
		return data;
	}

	sLibraryEntryVersionData readVersion(AMCData::PSQLStatement pStatement)
	{
		sLibraryEntryVersionData data;
		data.m_sUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(1));
		data.m_sEntryUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(2));
		data.m_sXSDUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(3));
		data.m_nSchemaVersion = static_cast<uint32_t>(pStatement->getColumnInt(4));
		data.m_nVersionNumber = static_cast<uint32_t>(pStatement->getColumnInt(5));
		data.m_sParentUUID = readOptionalUUID(pStatement, 6);
		data.m_sRestoredFromUUID = readOptionalUUID(pStatement, 7);
		data.m_sElevatedFromUUID = readOptionalUUID(pStatement, 8);
		data.m_sName = pStatement->getColumnString(9);
		data.m_bReleased = (pStatement->getColumnInt(10) != 0);
		data.m_sSettingsXML = pStatement->getColumnString(11);
		data.m_sSequencesXML = pStatement->getColumnString(12);
		data.m_sSHA256 = pStatement->getColumnString(13);
		data.m_sUserUUID = readOptionalUUID(pStatement, 14);
		data.m_sTimestamp = pStatement->getColumnString(15);
		return data;
	}

	sLibraryAssetData readAsset(AMCData::PSQLStatement pStatement)
	{
		sLibraryAssetData data;
		data.m_sUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(1));
		data.m_sKindUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(2));
		data.m_sStreamUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(3));
		data.m_sSHA256 = pStatement->getColumnString(4);
		data.m_sFileName = pStatement->getColumnString(5);
		data.m_sMimeType = pStatement->getColumnString(6);
		data.m_nSize = static_cast<uint64_t>(pStatement->getColumnInt64(7));
		data.m_sUserUUID = readOptionalUUID(pStatement, 8);
		data.m_sTimestamp = pStatement->getColumnString(9);
		return data;
	}

	sLibraryKindData readKind(AMCData::PSQLStatement pStatement)
	{
		sLibraryKindData data;
		data.m_sUUID = AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(1));
		data.m_sSchemaType = pStatement->getColumnString(2);
		data.m_sName = pStatement->getColumnString(3);
		data.m_sTimestamp = pStatement->getColumnString(4);
		return data;
	}

	void copySchemaVersions(const std::vector<LibMCData_uint32>& schemaVersions, LibMCData_uint64 nBufferSize, LibMCData_uint64* pNeededCount, LibMCData_uint32* pBuffer)
	{
		if (pNeededCount != nullptr)
			*pNeededCount = schemaVersions.size();

		if (pBuffer != nullptr) {
			if (nBufferSize < schemaVersions.size())
				throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_BUFFERTOOSMALL);
			for (size_t nIndex = 0; nIndex < schemaVersions.size(); nIndex++)
				pBuffer[nIndex] = schemaVersions[nIndex];
		}
	}

	template <class CItemClass, class CDataType> std::shared_ptr<CItemClass> getCurrentItem(std::vector<std::shared_ptr<CBase>>& list, int32_t nCurrentIndex)
	{
		if ((nCurrentIndex < 0) || (nCurrentIndex >= (int32_t)list.size()))
			throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDITERATOR);

		auto pItem = std::dynamic_pointer_cast<CItemClass> (list[nCurrentIndex]);
		if (pItem.get() == nullptr)
			throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDCAST);

		return pItem;
	}

}

/*************************************************************************************************************************
 CLibraryXSD
**************************************************************************************************************************/

CLibraryXSD::CLibraryXSD(const sLibraryXSDData& data)
	: m_Data(data)
{
}

std::string CLibraryXSD::GetUUID()
{
	return m_Data.m_sUUID;
}

std::string CLibraryXSD::GetKindUUID()
{
	return m_Data.m_sKindUUID;
}

LibMCData_uint32 CLibraryXSD::GetSchemaVersion()
{
	return m_Data.m_nSchemaVersion;
}

LibMCData_uint32 CLibraryXSD::GetMinReaderVersion()
{
	return m_Data.m_nMinReaderVersion;
}

std::string CLibraryXSD::GetXSDString()
{
	return m_Data.m_sXSDString;
}

std::string CLibraryXSD::GetTimestamp()
{
	return m_Data.m_sTimestamp;
}

void CLibraryXSDIterator::addData(const sLibraryXSDData& data)
{
	m_List.push_back(std::make_shared<CLibraryXSD>(data));
}

ILibraryXSD* CLibraryXSDIterator::GetCurrent()
{
	auto pItem = getCurrentItem<CLibraryXSD, sLibraryXSDData>(m_List, m_nCurrentIndex);
	return new CLibraryXSD(pItem->getData());
}

ILibraryXSDIterator* CLibraryXSDIterator::Clone()
{
	throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_NOTIMPLEMENTED);
}

/*************************************************************************************************************************
 CLibraryGroup
**************************************************************************************************************************/

CLibraryGroup::CLibraryGroup(const sLibraryGroupData& data)
	: m_Data(data)
{
}

std::string CLibraryGroup::GetUUID()
{
	return m_Data.m_sUUID;
}

std::string CLibraryGroup::GetKindUUID()
{
	return m_Data.m_sKindUUID;
}

std::string CLibraryGroup::GetName()
{
	return m_Data.m_sName;
}

LibMCData_int64 CLibraryGroup::GetSortOrder()
{
	return m_Data.m_nSortOrder;
}

std::string CLibraryGroup::GetTimestamp()
{
	return m_Data.m_sTimestamp;
}

void CLibraryGroupIterator::addData(const sLibraryGroupData& data)
{
	m_List.push_back(std::make_shared<CLibraryGroup>(data));
}

ILibraryGroup* CLibraryGroupIterator::GetCurrent()
{
	auto pItem = getCurrentItem<CLibraryGroup, sLibraryGroupData>(m_List, m_nCurrentIndex);
	return new CLibraryGroup(pItem->getData());
}

ILibraryGroupIterator* CLibraryGroupIterator::Clone()
{
	throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_NOTIMPLEMENTED);
}

/*************************************************************************************************************************
 CLibraryEntryVersion
**************************************************************************************************************************/

CLibraryEntryVersion::CLibraryEntryVersion(const sLibraryEntryVersionData& data)
	: m_Data(data)
{
}

std::string CLibraryEntryVersion::GetUUID()
{
	return m_Data.m_sUUID;
}

std::string CLibraryEntryVersion::GetEntryUUID()
{
	return m_Data.m_sEntryUUID;
}

std::string CLibraryEntryVersion::GetXSDUUID()
{
	return m_Data.m_sXSDUUID;
}

LibMCData_uint32 CLibraryEntryVersion::GetSchemaVersion()
{
	return m_Data.m_nSchemaVersion;
}

LibMCData_uint32 CLibraryEntryVersion::GetVersionNumber()
{
	return m_Data.m_nVersionNumber;
}

std::string CLibraryEntryVersion::GetParentUUID()
{
	return m_Data.m_sParentUUID;
}

std::string CLibraryEntryVersion::GetRestoredFromUUID()
{
	return m_Data.m_sRestoredFromUUID;
}

std::string CLibraryEntryVersion::GetElevatedFromUUID()
{
	return m_Data.m_sElevatedFromUUID;
}

std::string CLibraryEntryVersion::GetName()
{
	return m_Data.m_sName;
}

bool CLibraryEntryVersion::IsReleased()
{
	return m_Data.m_bReleased;
}

std::string CLibraryEntryVersion::GetSettingsXML()
{
	return m_Data.m_sSettingsXML;
}

std::string CLibraryEntryVersion::GetSequencesXML()
{
	return m_Data.m_sSequencesXML;
}

std::string CLibraryEntryVersion::GetSHA256()
{
	return m_Data.m_sSHA256;
}

std::string CLibraryEntryVersion::GetUserUUID()
{
	return m_Data.m_sUserUUID;
}

std::string CLibraryEntryVersion::GetTimestamp()
{
	return m_Data.m_sTimestamp;
}

void CLibraryEntryVersionIterator::addData(const sLibraryEntryVersionData& data)
{
	m_List.push_back(std::make_shared<CLibraryEntryVersion>(data));
}

ILibraryEntryVersion* CLibraryEntryVersionIterator::GetCurrent()
{
	auto pItem = getCurrentItem<CLibraryEntryVersion, sLibraryEntryVersionData>(m_List, m_nCurrentIndex);
	return new CLibraryEntryVersion(pItem->getData());
}

ILibraryEntryVersionIterator* CLibraryEntryVersionIterator::Clone()
{
	throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_NOTIMPLEMENTED);
}

/*************************************************************************************************************************
 CLibraryEntry
**************************************************************************************************************************/

CLibraryEntry::CLibraryEntry(AMCData::PSQLHandler pSQLHandler, const sLibraryEntryData& data)
	: m_pSQLHandler(pSQLHandler), m_Data(data)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);
}

sLibraryEntryVersionData CLibraryEntry::findVersionData(AMCData::PSQLHandler pSQLHandler, const std::string& sEntryUUID, const std::string& sVersionUUID, bool& bFound)
{
	bFound = false;
	auto pStatement = pSQLHandler->prepareStatement(std::string("SELECT ") + sVersionColumns + " FROM library_entryversions WHERE uuid = ? AND entryuuid = ?");
	pStatement->setString(1, AMCCommon::CUtils::normalizeUUIDString(sVersionUUID));
	pStatement->setString(2, sEntryUUID);
	if (!pStatement->nextRow())
		return sLibraryEntryVersionData();

	bFound = true;
	return readVersion(pStatement);
}

std::string CLibraryEntry::GetUUID()
{
	return m_Data.m_sUUID;
}

std::string CLibraryEntry::GetKindUUID()
{
	return m_Data.m_sKindUUID;
}

std::string CLibraryEntry::GetGroupUUID()
{
	return m_Data.m_sGroupUUID;
}

std::string CLibraryEntry::GetName()
{
	return m_Data.m_sName;
}

std::string CLibraryEntry::GetDescription()
{
	return m_Data.m_sDescription;
}

bool CLibraryEntry::IsArchived()
{
	return m_Data.m_bArchived;
}

std::string CLibraryEntry::GetUserUUID()
{
	return m_Data.m_sUserUUID;
}

std::string CLibraryEntry::GetTimestamp()
{
	return m_Data.m_sTimestamp;
}

void CLibraryEntry::Update(const std::string& sName, const std::string& sDescription, const std::string& sGroupUUID, const bool bArchived)
{
	std::string sCheckedName = checkLibraryName(sName);
	std::string sCheckedDescription = checkLibraryDescription(sDescription);
	std::string sNormalizedGroupUUID = normalizeOptionalUUID(sGroupUUID);

	if (!sNormalizedGroupUUID.empty()) {
		auto pGroupStatement = m_pSQLHandler->prepareStatement("SELECT uuid FROM library_groups WHERE uuid = ? AND kinduuid = ?");
		pGroupStatement->setString(1, sNormalizedGroupUUID);
		pGroupStatement->setString(2, m_Data.m_sKindUUID);
		if (!pGroupStatement->nextRow())
			throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYGROUPNOTFOUND, sNormalizedGroupUUID);
	}

	auto pStatement = m_pSQLHandler->prepareStatement("UPDATE library_entries SET name = ?, description = ?, groupuuid = ?, archived = ? WHERE uuid = ?");
	pStatement->setString(1, sCheckedName);
	pStatement->setString(2, sCheckedDescription);
	pStatement->setString(3, sNormalizedGroupUUID);
	pStatement->setInt(4, bArchived ? 1 : 0);
	pStatement->setString(5, m_Data.m_sUUID);
	pStatement->execute();

	m_Data.m_sName = sCheckedName;
	m_Data.m_sDescription = sCheckedDescription;
	m_Data.m_sGroupUUID = sNormalizedGroupUUID;
	m_Data.m_bArchived = bArchived;
}

ILibraryEntryVersion* CLibraryEntry::CreateVersion(const std::string& sXSDUUID, const std::string& sParentUUID, const std::string& sRestoredFromUUID, const std::string& sElevatedFromUUID, const std::string& sName, const std::string& sSettingsXML, const std::string& sSequencesXML, const std::string& sUserUUID, const bool bReleased, const bool bUpdateBranchHead)
{
	if (sSettingsXML.empty())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM, "Empty library settings XML");

	std::string sCheckedName = checkLibraryName(sName);
	std::string sNormalizedXSDUUID = AMCCommon::CUtils::normalizeUUIDString(sXSDUUID);
	std::string sNormalizedParentUUID = normalizeOptionalUUID(sParentUUID);
	std::string sNormalizedRestoredFromUUID = normalizeOptionalUUID(sRestoredFromUUID);
	std::string sNormalizedElevatedFromUUID = normalizeOptionalUUID(sElevatedFromUUID);
	std::string sNormalizedUserUUID = normalizeOptionalUUID(sUserUUID);

	auto pTransaction = m_pSQLHandler->beginTransaction();

	auto pXSDStatement = pTransaction->prepareStatement("SELECT kinduuid, schemaversion FROM library_xsds WHERE uuid = ?");
	pXSDStatement->setString(1, sNormalizedXSDUUID);
	if (!pXSDStatement->nextRow())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYXSDNOTFOUND, sNormalizedXSDUUID);
	if (AMCCommon::CUtils::normalizeUUIDString(pXSDStatement->getColumnString(1)) != m_Data.m_sKindUUID)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYXSDKINDMISMATCH, sNormalizedXSDUUID);
	uint32_t nSchemaVersion = static_cast<uint32_t>(pXSDStatement->getColumnInt(2));
	pXSDStatement = nullptr;

	for (auto sReferencedUUID : { sNormalizedParentUUID, sNormalizedRestoredFromUUID, sNormalizedElevatedFromUUID }) {
		if (!sReferencedUUID.empty()) {
			auto pReferenceStatement = pTransaction->prepareStatement("SELECT uuid FROM library_entryversions WHERE uuid = ? AND entryuuid = ?");
			pReferenceStatement->setString(1, sReferencedUUID);
			pReferenceStatement->setString(2, m_Data.m_sUUID);
			if (!pReferenceStatement->nextRow())
				throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYENTRYVERSIONNOTFOUND, sReferencedUUID);
		}
	}

	std::string sCurrentHeadUUID;
	std::string sCurrentReleasedUUID;
	bool bBranchExists = false;
	auto pBranchStatement = pTransaction->prepareStatement("SELECT headversionuuid, releasedversionuuid FROM library_entrybranches WHERE entryuuid = ? AND schemaversion = ?");
	pBranchStatement->setString(1, m_Data.m_sUUID);
	pBranchStatement->setInt(2, nSchemaVersion);
	if (pBranchStatement->nextRow()) {
		bBranchExists = true;
		sCurrentHeadUUID = readOptionalUUID(pBranchStatement, 1);
		sCurrentReleasedUUID = readOptionalUUID(pBranchStatement, 2);
	}
	pBranchStatement = nullptr;

	// A commit must build on the current head of its branch; everything else is a lost update.
	if (bUpdateBranchHead && !sCurrentHeadUUID.empty() && (sCurrentHeadUUID != sNormalizedParentUUID))
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYBRANCHCONFLICT, "head is " + sCurrentHeadUUID + ", parent is " + sNormalizedParentUUID);

	uint32_t nVersionNumber = 1;
	auto pMaxStatement = pTransaction->prepareStatement("SELECT MAX(versionnumber) FROM library_entryversions WHERE entryuuid = ?");
	pMaxStatement->setString(1, m_Data.m_sUUID);
	if (pMaxStatement->nextRow() && !pMaxStatement->columnIsNull(1))
		nVersionNumber = static_cast<uint32_t>(pMaxStatement->getColumnInt(1)) + 1;
	pMaxStatement = nullptr;

	sLibraryEntryVersionData data;
	data.m_sUUID = AMCCommon::CUtils::createUUID();
	data.m_sEntryUUID = m_Data.m_sUUID;
	data.m_sXSDUUID = sNormalizedXSDUUID;
	data.m_nSchemaVersion = nSchemaVersion;
	data.m_nVersionNumber = nVersionNumber;
	data.m_sParentUUID = sNormalizedParentUUID;
	data.m_sRestoredFromUUID = sNormalizedRestoredFromUUID;
	data.m_sElevatedFromUUID = sNormalizedElevatedFromUUID;
	data.m_sName = sCheckedName;
	data.m_bReleased = bReleased;
	data.m_sSettingsXML = sSettingsXML;
	data.m_sSequencesXML = sSequencesXML;
	data.m_sSHA256 = AMCCommon::CUtils::calculateSHA256FromString(sSettingsXML + "\n" + sSequencesXML);
	data.m_sUserUUID = sNormalizedUserUUID;
	data.m_sTimestamp = AMCCommon::CChrono().getUTCTimeInISO8601();

	auto pInsert = pTransaction->prepareStatement(std::string("INSERT INTO library_entryversions (") + sVersionColumns + ") VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
	pInsert->setString(1, data.m_sUUID);
	pInsert->setString(2, data.m_sEntryUUID);
	pInsert->setString(3, data.m_sXSDUUID);
	pInsert->setInt(4, data.m_nSchemaVersion);
	pInsert->setInt(5, data.m_nVersionNumber);
	pInsert->setString(6, data.m_sParentUUID);
	pInsert->setString(7, data.m_sRestoredFromUUID);
	pInsert->setString(8, data.m_sElevatedFromUUID);
	pInsert->setString(9, data.m_sName);
	pInsert->setInt(10, data.m_bReleased ? 1 : 0);
	pInsert->setString(11, data.m_sSettingsXML);
	pInsert->setString(12, data.m_sSequencesXML);
	pInsert->setString(13, data.m_sSHA256);
	pInsert->setString(14, data.m_sUserUUID);
	pInsert->setString(15, data.m_sTimestamp);
	pInsert->execute();
	pInsert = nullptr;

	if (bUpdateBranchHead || bReleased) {
		std::string sNewHeadUUID = bUpdateBranchHead ? data.m_sUUID : sCurrentHeadUUID;
		std::string sNewReleasedUUID = bReleased ? data.m_sUUID : sCurrentReleasedUUID;

		if (bBranchExists) {
			auto pUpdate = pTransaction->prepareStatement("UPDATE library_entrybranches SET headversionuuid = ?, releasedversionuuid = ?, timestamp = ? WHERE entryuuid = ? AND schemaversion = ?");
			pUpdate->setString(1, sNewHeadUUID);
			pUpdate->setString(2, sNewReleasedUUID);
			pUpdate->setString(3, data.m_sTimestamp);
			pUpdate->setString(4, m_Data.m_sUUID);
			pUpdate->setInt(5, nSchemaVersion);
			pUpdate->execute();
		}
		else {
			auto pBranchInsert = pTransaction->prepareStatement("INSERT INTO library_entrybranches (entryuuid, schemaversion, headversionuuid, releasedversionuuid, timestamp) VALUES (?, ?, ?, ?, ?)");
			pBranchInsert->setString(1, m_Data.m_sUUID);
			pBranchInsert->setInt(2, nSchemaVersion);
			pBranchInsert->setString(3, sNewHeadUUID);
			pBranchInsert->setString(4, sNewReleasedUUID);
			pBranchInsert->setString(5, data.m_sTimestamp);
			pBranchInsert->execute();
		}
	}

	pTransaction->commit();

	return new CLibraryEntryVersion(data);
}

ILibraryEntryVersionIterator* CLibraryEntry::ListVersions()
{
	auto pIterator = std::make_unique<CLibraryEntryVersionIterator>();

	auto pStatement = m_pSQLHandler->prepareStatement(std::string("SELECT ") + sVersionColumns + " FROM library_entryversions WHERE entryuuid = ? ORDER BY versionnumber ASC");
	pStatement->setString(1, m_Data.m_sUUID);
	while (pStatement->nextRow())
		pIterator->addData(readVersion(pStatement));

	return pIterator.release();
}

ILibraryEntryVersion* CLibraryEntry::FindVersion(const std::string& sVersionUUID)
{
	bool bFound = false;
	auto data = findVersionData(m_pSQLHandler, m_Data.m_sUUID, sVersionUUID, bFound);
	if (!bFound)
		return nullptr;

	return new CLibraryEntryVersion(data);
}

std::string CLibraryEntry::GetBranchHeadUUID(const LibMCData_uint32 nSchemaVersion)
{
	auto pStatement = m_pSQLHandler->prepareStatement("SELECT headversionuuid FROM library_entrybranches WHERE entryuuid = ? AND schemaversion = ?");
	pStatement->setString(1, m_Data.m_sUUID);
	pStatement->setInt(2, nSchemaVersion);
	if (!pStatement->nextRow())
		return "";

	return readOptionalUUID(pStatement, 1);
}

void CLibraryEntry::SetBranchHead(const LibMCData_uint32 nSchemaVersion, const std::string& sHeadVersionUUID)
{
	bool bFound = false;
	auto versionData = findVersionData(m_pSQLHandler, m_Data.m_sUUID, sHeadVersionUUID, bFound);
	if (!bFound)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYENTRYVERSIONNOTFOUND, sHeadVersionUUID);
	if (versionData.m_nSchemaVersion != nSchemaVersion)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM, "version " + versionData.m_sUUID + " has schema version " + std::to_string(versionData.m_nSchemaVersion) + ", not " + std::to_string(nSchemaVersion));

	std::string sTimestamp = AMCCommon::CChrono().getUTCTimeInISO8601();

	auto pTransaction = m_pSQLHandler->beginTransaction();
	auto pUpdate = pTransaction->prepareStatement("UPDATE library_entrybranches SET headversionuuid = ?, timestamp = ? WHERE entryuuid = ? AND schemaversion = ?");
	pUpdate->setString(1, versionData.m_sUUID);
	pUpdate->setString(2, sTimestamp);
	pUpdate->setString(3, m_Data.m_sUUID);
	pUpdate->setInt(4, nSchemaVersion);
	pUpdate->execute();
	pUpdate = nullptr;

	auto pCheck = pTransaction->prepareStatement("SELECT headversionuuid FROM library_entrybranches WHERE entryuuid = ? AND schemaversion = ?");
	pCheck->setString(1, m_Data.m_sUUID);
	pCheck->setInt(2, nSchemaVersion);
	bool bBranchExists = pCheck->nextRow();
	pCheck = nullptr;

	if (!bBranchExists) {
		auto pInsert = pTransaction->prepareStatement("INSERT INTO library_entrybranches (entryuuid, schemaversion, headversionuuid, releasedversionuuid, timestamp) VALUES (?, ?, ?, ?, ?)");
		pInsert->setString(1, m_Data.m_sUUID);
		pInsert->setInt(2, nSchemaVersion);
		pInsert->setString(3, versionData.m_sUUID);
		pInsert->setString(4, "");
		pInsert->setString(5, sTimestamp);
		pInsert->execute();
	}

	pTransaction->commit();
}

std::string CLibraryEntry::GetReleasedVersionUUID(const LibMCData_uint32 nSchemaVersion)
{
	auto pStatement = m_pSQLHandler->prepareStatement("SELECT releasedversionuuid FROM library_entrybranches WHERE entryuuid = ? AND schemaversion = ?");
	pStatement->setString(1, m_Data.m_sUUID);
	pStatement->setInt(2, nSchemaVersion);
	if (!pStatement->nextRow())
		return "";

	return readOptionalUUID(pStatement, 1);
}

void CLibraryEntry::ReleaseVersion(const std::string& sVersionUUID)
{
	bool bFound = false;
	auto versionData = findVersionData(m_pSQLHandler, m_Data.m_sUUID, sVersionUUID, bFound);
	if (!bFound)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYENTRYVERSIONNOTFOUND, sVersionUUID);

	std::string sTimestamp = AMCCommon::CChrono().getUTCTimeInISO8601();

	auto pTransaction = m_pSQLHandler->beginTransaction();

	auto pRelease = pTransaction->prepareStatement("UPDATE library_entryversions SET released = 1 WHERE uuid = ?");
	pRelease->setString(1, versionData.m_sUUID);
	pRelease->execute();
	pRelease = nullptr;

	auto pCheck = pTransaction->prepareStatement("SELECT headversionuuid FROM library_entrybranches WHERE entryuuid = ? AND schemaversion = ?");
	pCheck->setString(1, m_Data.m_sUUID);
	pCheck->setInt(2, versionData.m_nSchemaVersion);
	bool bBranchExists = pCheck->nextRow();
	pCheck = nullptr;

	if (bBranchExists) {
		auto pUpdate = pTransaction->prepareStatement("UPDATE library_entrybranches SET releasedversionuuid = ?, timestamp = ? WHERE entryuuid = ? AND schemaversion = ?");
		pUpdate->setString(1, versionData.m_sUUID);
		pUpdate->setString(2, sTimestamp);
		pUpdate->setString(3, m_Data.m_sUUID);
		pUpdate->setInt(4, versionData.m_nSchemaVersion);
		pUpdate->execute();
	}
	else {
		auto pInsert = pTransaction->prepareStatement("INSERT INTO library_entrybranches (entryuuid, schemaversion, headversionuuid, releasedversionuuid, timestamp) VALUES (?, ?, ?, ?, ?)");
		pInsert->setString(1, m_Data.m_sUUID);
		pInsert->setInt(2, versionData.m_nSchemaVersion);
		pInsert->setString(3, versionData.m_sUUID);
		pInsert->setString(4, versionData.m_sUUID);
		pInsert->setString(5, sTimestamp);
		pInsert->execute();
	}

	pTransaction->commit();
}

void CLibraryEntry::ListBranchSchemaVersions(LibMCData_uint64 nSchemaVersionsBufferSize, LibMCData_uint64* pSchemaVersionsNeededCount, LibMCData_uint32* pSchemaVersionsBuffer)
{
	std::vector<LibMCData_uint32> schemaVersions;
	auto pStatement = m_pSQLHandler->prepareStatement("SELECT schemaversion FROM library_entrybranches WHERE entryuuid = ? ORDER BY schemaversion ASC");
	pStatement->setString(1, m_Data.m_sUUID);
	while (pStatement->nextRow())
		schemaVersions.push_back(static_cast<LibMCData_uint32>(pStatement->getColumnInt(1)));

	copySchemaVersions(schemaVersions, nSchemaVersionsBufferSize, pSchemaVersionsNeededCount, pSchemaVersionsBuffer);
}

CLibraryEntryIterator::CLibraryEntryIterator(AMCData::PSQLHandler pSQLHandler)
	: m_pSQLHandler(pSQLHandler)
{
}

void CLibraryEntryIterator::addData(const sLibraryEntryData& data)
{
	m_List.push_back(std::make_shared<CLibraryEntry>(m_pSQLHandler, data));
}

ILibraryEntry* CLibraryEntryIterator::GetCurrent()
{
	auto pItem = getCurrentItem<CLibraryEntry, sLibraryEntryData>(m_List, m_nCurrentIndex);
	return new CLibraryEntry(m_pSQLHandler, pItem->getData());
}

ILibraryEntryIterator* CLibraryEntryIterator::Clone()
{
	throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_NOTIMPLEMENTED);
}

/*************************************************************************************************************************
 CLibraryAsset
**************************************************************************************************************************/

CLibraryAsset::CLibraryAsset(const sLibraryAssetData& data)
	: m_Data(data)
{
}

std::string CLibraryAsset::GetUUID()
{
	return m_Data.m_sUUID;
}

std::string CLibraryAsset::GetKindUUID()
{
	return m_Data.m_sKindUUID;
}

std::string CLibraryAsset::GetStreamUUID()
{
	return m_Data.m_sStreamUUID;
}

std::string CLibraryAsset::GetSHA256()
{
	return m_Data.m_sSHA256;
}

std::string CLibraryAsset::GetFileName()
{
	return m_Data.m_sFileName;
}

std::string CLibraryAsset::GetMimeType()
{
	return m_Data.m_sMimeType;
}

LibMCData_uint64 CLibraryAsset::GetSize()
{
	return m_Data.m_nSize;
}

std::string CLibraryAsset::GetUserUUID()
{
	return m_Data.m_sUserUUID;
}

std::string CLibraryAsset::GetTimestamp()
{
	return m_Data.m_sTimestamp;
}

/*************************************************************************************************************************
 CLibraryKind
**************************************************************************************************************************/

CLibraryKind::CLibraryKind(AMCData::PSQLHandler pSQLHandler, const sLibraryKindData& data)
	: m_pSQLHandler(pSQLHandler), m_Data(data)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);
}

ILibraryKindIterator* CLibraryKind::listKinds(AMCData::PSQLHandler pSQLHandler)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	auto pIterator = std::make_unique<CLibraryKindIterator>(pSQLHandler);
	auto pStatement = pSQLHandler->prepareStatement(std::string("SELECT ") + sKindColumns + " FROM library_kinds ORDER BY name ASC");
	while (pStatement->nextRow())
		pIterator->addData(readKind(pStatement));

	return pIterator.release();
}

CLibraryKind* CLibraryKind::findKind(AMCData::PSQLHandler pSQLHandler, const std::string& sColumn, const std::string& sValue)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);
	if ((sColumn != "uuid") && (sColumn != "schematype"))
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	auto pStatement = pSQLHandler->prepareStatement(std::string("SELECT ") + sKindColumns + " FROM library_kinds WHERE " + sColumn + " = ?");
	pStatement->setString(1, sValue);
	if (!pStatement->nextRow())
		return nullptr;

	return new CLibraryKind(pSQLHandler, readKind(pStatement));
}

CLibraryKind* CLibraryKind::createKind(AMCData::PSQLHandler pSQLHandler, const std::string& sSchemaType, const std::string& sName)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	checkSchemaType(sSchemaType);

	sLibraryKindData data;
	data.m_sUUID = AMCCommon::CUtils::createUUID();
	data.m_sSchemaType = sSchemaType;
	data.m_sName = checkLibraryName(sName);
	data.m_sTimestamp = AMCCommon::CChrono().getUTCTimeInISO8601();

	auto pTransaction = pSQLHandler->beginTransaction();

	auto pCheck = pTransaction->prepareStatement("SELECT uuid FROM library_kinds WHERE schematype = ?");
	pCheck->setString(1, sSchemaType);
	if (pCheck->nextRow())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYKINDALREADYEXISTS, sSchemaType);
	pCheck = nullptr;

	auto pInsert = pTransaction->prepareStatement("INSERT INTO library_kinds (uuid, schematype, name, selectedentryuuid, timestamp) VALUES (?, ?, ?, ?, ?)");
	pInsert->setString(1, data.m_sUUID);
	pInsert->setString(2, data.m_sSchemaType);
	pInsert->setString(3, data.m_sName);
	pInsert->setString(4, "");
	pInsert->setString(5, data.m_sTimestamp);
	pInsert->execute();
	pInsert = nullptr;

	pTransaction->commit();

	return new CLibraryKind(pSQLHandler, data);
}

std::string CLibraryKind::GetUUID()
{
	return m_Data.m_sUUID;
}

std::string CLibraryKind::GetSchemaType()
{
	return m_Data.m_sSchemaType;
}

std::string CLibraryKind::GetName()
{
	return m_Data.m_sName;
}

std::string CLibraryKind::GetTimestamp()
{
	return m_Data.m_sTimestamp;
}

std::string CLibraryKind::GetSelectedEntryUUID()
{
	auto pStatement = m_pSQLHandler->prepareStatement("SELECT selectedentryuuid FROM library_kinds WHERE uuid = ?");
	pStatement->setString(1, m_Data.m_sUUID);
	if (!pStatement->nextRow())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYKINDNOTFOUND, m_Data.m_sUUID);

	return readOptionalUUID(pStatement, 1);
}

void CLibraryKind::SetSelectedEntryUUID(const std::string& sEntryUUID)
{
	std::string sNormalizedEntryUUID = normalizeOptionalUUID(sEntryUUID);
	if (!sNormalizedEntryUUID.empty()) {
		auto pCheck = m_pSQLHandler->prepareStatement("SELECT uuid FROM library_entries WHERE uuid = ? AND kinduuid = ?");
		pCheck->setString(1, sNormalizedEntryUUID);
		pCheck->setString(2, m_Data.m_sUUID);
		if (!pCheck->nextRow())
			throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYENTRYNOTFOUND, sNormalizedEntryUUID);
	}

	auto pStatement = m_pSQLHandler->prepareStatement("UPDATE library_kinds SET selectedentryuuid = ? WHERE uuid = ?");
	pStatement->setString(1, sNormalizedEntryUUID);
	pStatement->setString(2, m_Data.m_sUUID);
	pStatement->execute();
}

ILibraryXSD* CLibraryKind::RegisterXSD(const std::string& sXSDString, const LibMCData_uint32 nSchemaVersion, const LibMCData_uint32 nMinReaderVersion)
{
	if (sXSDString.empty())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM, "Empty library XSD string");
	if (nSchemaVersion == 0)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM, "Library schema version must be larger than 0");
	if ((nMinReaderVersion == 0) || (nMinReaderVersion > nSchemaVersion))
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDMINREADERVERSION, std::to_string(nMinReaderVersion));

	sLibraryXSDData data;
	data.m_sUUID = AMCCommon::CUtils::createUUID();
	data.m_sKindUUID = m_Data.m_sUUID;
	data.m_nSchemaVersion = nSchemaVersion;
	data.m_nMinReaderVersion = nMinReaderVersion;
	data.m_sXSDString = sXSDString;
	data.m_sTimestamp = AMCCommon::CChrono().getUTCTimeInISO8601();

	auto pTransaction = m_pSQLHandler->beginTransaction();

	auto pCheck = pTransaction->prepareStatement("SELECT uuid FROM library_xsds WHERE kinduuid = ? AND schemaversion = ?");
	pCheck->setString(1, m_Data.m_sUUID);
	pCheck->setInt(2, nSchemaVersion);
	if (pCheck->nextRow())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYXSDALREADYEXISTS, std::to_string(nSchemaVersion));
	pCheck = nullptr;

	auto pInsert = pTransaction->prepareStatement(std::string("INSERT INTO library_xsds (") + sXSDColumns + ") VALUES (?, ?, ?, ?, ?, ?)");
	pInsert->setString(1, data.m_sUUID);
	pInsert->setString(2, data.m_sKindUUID);
	pInsert->setInt(3, data.m_nSchemaVersion);
	pInsert->setInt(4, data.m_nMinReaderVersion);
	pInsert->setString(5, data.m_sXSDString);
	pInsert->setString(6, data.m_sTimestamp);
	pInsert->execute();
	pInsert = nullptr;

	pTransaction->commit();

	return new CLibraryXSD(data);
}

ILibraryXSD* CLibraryKind::FindXSDBySchemaVersion(const LibMCData_uint32 nSchemaVersion)
{
	auto pStatement = m_pSQLHandler->prepareStatement(std::string("SELECT ") + sXSDColumns + " FROM library_xsds WHERE kinduuid = ? AND schemaversion = ?");
	pStatement->setString(1, m_Data.m_sUUID);
	pStatement->setInt(2, nSchemaVersion);
	if (!pStatement->nextRow())
		return nullptr;

	return new CLibraryXSD(readXSD(pStatement));
}

ILibraryXSD* CLibraryKind::FindXSDByUUID(const std::string& sXSDUUID)
{
	auto pStatement = m_pSQLHandler->prepareStatement(std::string("SELECT ") + sXSDColumns + " FROM library_xsds WHERE kinduuid = ? AND uuid = ?");
	pStatement->setString(1, m_Data.m_sUUID);
	pStatement->setString(2, AMCCommon::CUtils::normalizeUUIDString(sXSDUUID));
	if (!pStatement->nextRow())
		return nullptr;

	return new CLibraryXSD(readXSD(pStatement));
}

ILibraryXSDIterator* CLibraryKind::ListXSDs()
{
	auto pIterator = std::make_unique<CLibraryXSDIterator>();
	auto pStatement = m_pSQLHandler->prepareStatement(std::string("SELECT ") + sXSDColumns + " FROM library_xsds WHERE kinduuid = ? ORDER BY schemaversion ASC");
	pStatement->setString(1, m_Data.m_sUUID);
	while (pStatement->nextRow())
		pIterator->addData(readXSD(pStatement));

	return pIterator.release();
}

void CLibraryKind::checkGroupBelongsToKind(const std::string& sGroupUUID)
{
	auto pStatement = m_pSQLHandler->prepareStatement("SELECT uuid FROM library_groups WHERE uuid = ? AND kinduuid = ?");
	pStatement->setString(1, sGroupUUID);
	pStatement->setString(2, m_Data.m_sUUID);
	if (!pStatement->nextRow())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYGROUPNOTFOUND, sGroupUUID);
}

ILibraryGroup* CLibraryKind::CreateGroup(const std::string& sName, const LibMCData_int64 nSortOrder)
{
	sLibraryGroupData data;
	data.m_sUUID = AMCCommon::CUtils::createUUID();
	data.m_sKindUUID = m_Data.m_sUUID;
	data.m_sName = checkLibraryName(sName);
	data.m_nSortOrder = nSortOrder;
	data.m_sTimestamp = AMCCommon::CChrono().getUTCTimeInISO8601();

	auto pInsert = m_pSQLHandler->prepareStatement(std::string("INSERT INTO library_groups (") + sGroupColumns + ") VALUES (?, ?, ?, ?, ?)");
	pInsert->setString(1, data.m_sUUID);
	pInsert->setString(2, data.m_sKindUUID);
	pInsert->setString(3, data.m_sName);
	pInsert->setInt64(4, data.m_nSortOrder);
	pInsert->setString(5, data.m_sTimestamp);
	pInsert->execute();

	return new CLibraryGroup(data);
}

void CLibraryKind::UpdateGroup(const std::string& sGroupUUID, const std::string& sName, const LibMCData_int64 nSortOrder)
{
	std::string sNormalizedGroupUUID = AMCCommon::CUtils::normalizeUUIDString(sGroupUUID);
	std::string sCheckedName = checkLibraryName(sName);
	checkGroupBelongsToKind(sNormalizedGroupUUID);

	auto pStatement = m_pSQLHandler->prepareStatement("UPDATE library_groups SET name = ?, sortorder = ? WHERE uuid = ?");
	pStatement->setString(1, sCheckedName);
	pStatement->setInt64(2, nSortOrder);
	pStatement->setString(3, sNormalizedGroupUUID);
	pStatement->execute();
}

void CLibraryKind::DeleteGroup(const std::string& sGroupUUID)
{
	std::string sNormalizedGroupUUID = AMCCommon::CUtils::normalizeUUIDString(sGroupUUID);
	checkGroupBelongsToKind(sNormalizedGroupUUID);

	auto pTransaction = m_pSQLHandler->beginTransaction();

	auto pCheck = pTransaction->prepareStatement("SELECT uuid FROM library_entries WHERE groupuuid = ?");
	pCheck->setString(1, sNormalizedGroupUUID);
	if (pCheck->nextRow())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYGROUPNOTEMPTY, sNormalizedGroupUUID);
	pCheck = nullptr;

	auto pDelete = pTransaction->prepareStatement("DELETE FROM library_groups WHERE uuid = ?");
	pDelete->setString(1, sNormalizedGroupUUID);
	pDelete->execute();
	pDelete = nullptr;

	pTransaction->commit();
}

ILibraryGroup* CLibraryKind::FindGroup(const std::string& sGroupUUID)
{
	auto pStatement = m_pSQLHandler->prepareStatement(std::string("SELECT ") + sGroupColumns + " FROM library_groups WHERE uuid = ? AND kinduuid = ?");
	pStatement->setString(1, AMCCommon::CUtils::normalizeUUIDString(sGroupUUID));
	pStatement->setString(2, m_Data.m_sUUID);
	if (!pStatement->nextRow())
		return nullptr;

	return new CLibraryGroup(readGroup(pStatement));
}

ILibraryGroupIterator* CLibraryKind::ListGroups()
{
	auto pIterator = std::make_unique<CLibraryGroupIterator>();
	auto pStatement = m_pSQLHandler->prepareStatement(std::string("SELECT ") + sGroupColumns + " FROM library_groups WHERE kinduuid = ? ORDER BY sortorder ASC, name ASC");
	pStatement->setString(1, m_Data.m_sUUID);
	while (pStatement->nextRow())
		pIterator->addData(readGroup(pStatement));

	return pIterator.release();
}

ILibraryEntry* CLibraryKind::CreateEntry(const std::string& sEntryUUID, const std::string& sName, const std::string& sDescription, const std::string& sGroupUUID, const std::string& sUserUUID)
{
	sLibraryEntryData data;
	data.m_sUUID = sEntryUUID.empty() ? AMCCommon::CUtils::createUUID() : AMCCommon::CUtils::normalizeUUIDString(sEntryUUID);
	data.m_sKindUUID = m_Data.m_sUUID;
	data.m_sGroupUUID = normalizeOptionalUUID(sGroupUUID);
	data.m_sName = checkLibraryName(sName);
	data.m_sDescription = checkLibraryDescription(sDescription);
	data.m_bArchived = false;
	data.m_sUserUUID = normalizeOptionalUUID(sUserUUID);
	data.m_sTimestamp = AMCCommon::CChrono().getUTCTimeInISO8601();

	if (!data.m_sGroupUUID.empty())
		checkGroupBelongsToKind(data.m_sGroupUUID);

	auto pTransaction = m_pSQLHandler->beginTransaction();

	auto pCheck = pTransaction->prepareStatement("SELECT uuid FROM library_entries WHERE uuid = ?");
	pCheck->setString(1, data.m_sUUID);
	if (pCheck->nextRow())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYENTRYALREADYEXISTS, data.m_sUUID);
	pCheck = nullptr;

	auto pInsert = pTransaction->prepareStatement(std::string("INSERT INTO library_entries (") + sEntryColumns + ") VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
	pInsert->setString(1, data.m_sUUID);
	pInsert->setString(2, data.m_sKindUUID);
	pInsert->setString(3, data.m_sGroupUUID);
	pInsert->setString(4, data.m_sName);
	pInsert->setString(5, data.m_sDescription);
	pInsert->setInt(6, 0);
	pInsert->setString(7, data.m_sUserUUID);
	pInsert->setString(8, data.m_sTimestamp);
	pInsert->execute();
	pInsert = nullptr;

	pTransaction->commit();

	return new CLibraryEntry(m_pSQLHandler, data);
}

ILibraryEntry* CLibraryKind::FindEntry(const std::string& sEntryUUID)
{
	auto pStatement = m_pSQLHandler->prepareStatement(std::string("SELECT ") + sEntryColumns + " FROM library_entries WHERE uuid = ? AND kinduuid = ?");
	pStatement->setString(1, AMCCommon::CUtils::normalizeUUIDString(sEntryUUID));
	pStatement->setString(2, m_Data.m_sUUID);
	if (!pStatement->nextRow())
		return nullptr;

	return new CLibraryEntry(m_pSQLHandler, readEntry(pStatement));
}

ILibraryEntryIterator* CLibraryKind::ListEntries()
{
	auto pIterator = std::make_unique<CLibraryEntryIterator>(m_pSQLHandler);
	auto pStatement = m_pSQLHandler->prepareStatement(std::string("SELECT ") + sEntryColumns + " FROM library_entries WHERE kinduuid = ? ORDER BY name ASC");
	pStatement->setString(1, m_Data.m_sUUID);
	while (pStatement->nextRow())
		pIterator->addData(readEntry(pStatement));

	return pIterator.release();
}

ILibraryAsset* CLibraryKind::CreateAsset(const std::string& sStreamUUID, const std::string& sSHA256, const std::string& sFileName, const std::string& sMimeType, const LibMCData_uint64 nSize, const std::string& sUserUUID)
{
	sLibraryAssetData data;
	data.m_sUUID = AMCCommon::CUtils::createUUID();
	data.m_sKindUUID = m_Data.m_sUUID;
	data.m_sStreamUUID = AMCCommon::CUtils::normalizeUUIDString(sStreamUUID);
	data.m_sSHA256 = AMCCommon::CUtils::normalizeSHA256String(sSHA256);
	data.m_sFileName = sFileName;
	data.m_sMimeType = sMimeType;
	data.m_nSize = nSize;
	data.m_sUserUUID = normalizeOptionalUUID(sUserUUID);
	data.m_sTimestamp = AMCCommon::CChrono().getUTCTimeInISO8601();

	auto pTransaction = m_pSQLHandler->beginTransaction();

	auto pCheck = pTransaction->prepareStatement("SELECT uuid FROM library_assets WHERE kinduuid = ? AND sha256 = ?");
	pCheck->setString(1, data.m_sKindUUID);
	pCheck->setString(2, data.m_sSHA256);
	if (pCheck->nextRow())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_LIBRARYASSETALREADYEXISTS, data.m_sSHA256);
	pCheck = nullptr;

	auto pInsert = pTransaction->prepareStatement(std::string("INSERT INTO library_assets (") + sAssetColumns + ") VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)");
	pInsert->setString(1, data.m_sUUID);
	pInsert->setString(2, data.m_sKindUUID);
	pInsert->setString(3, data.m_sStreamUUID);
	pInsert->setString(4, data.m_sSHA256);
	pInsert->setString(5, data.m_sFileName);
	pInsert->setString(6, data.m_sMimeType);
	pInsert->setInt64(7, static_cast<int64_t>(data.m_nSize));
	pInsert->setString(8, data.m_sUserUUID);
	pInsert->setString(9, data.m_sTimestamp);
	pInsert->execute();
	pInsert = nullptr;

	pTransaction->commit();

	return new CLibraryAsset(data);
}

ILibraryAsset* CLibraryKind::findAsset(const std::string& sColumn, const std::string& sValue)
{
	if ((sColumn != "uuid") && (sColumn != "sha256"))
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	auto pStatement = m_pSQLHandler->prepareStatement(std::string("SELECT ") + sAssetColumns + " FROM library_assets WHERE kinduuid = ? AND " + sColumn + " = ?");
	pStatement->setString(1, m_Data.m_sUUID);
	pStatement->setString(2, sValue);
	if (!pStatement->nextRow())
		return nullptr;

	return new CLibraryAsset(readAsset(pStatement));
}

ILibraryAsset* CLibraryKind::FindAssetByUUID(const std::string& sAssetUUID)
{
	return findAsset("uuid", AMCCommon::CUtils::normalizeUUIDString(sAssetUUID));
}

ILibraryAsset* CLibraryKind::FindAssetBySHA256(const std::string& sSHA256)
{
	return findAsset("sha256", AMCCommon::CUtils::normalizeSHA256String(sSHA256));
}

CLibraryKindIterator::CLibraryKindIterator(AMCData::PSQLHandler pSQLHandler)
	: m_pSQLHandler(pSQLHandler)
{
}

void CLibraryKindIterator::addData(const sLibraryKindData& data)
{
	m_List.push_back(std::make_shared<CLibraryKind>(m_pSQLHandler, data));
}

ILibraryKind* CLibraryKindIterator::GetCurrent()
{
	auto pItem = getCurrentItem<CLibraryKind, sLibraryKindData>(m_List, m_nCurrentIndex);
	return new CLibraryKind(m_pSQLHandler, pItem->getData());
}

ILibraryKindIterator* CLibraryKindIterator::Clone()
{
	throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_NOTIMPLEMENTED);
}
