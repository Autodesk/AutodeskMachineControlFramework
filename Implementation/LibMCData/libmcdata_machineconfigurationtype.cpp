/*++

Copyright (C) 2020 Autodesk Inc.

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


Abstract: This is a stub class definition of CMachineConfigurationType

*/

#include "libmcdata_machineconfigurationtype.hpp"
#include "libmcdata_interfaceexception.hpp"

// Include custom headers here.
#include "common_utils.hpp"
#include "common_chrono.hpp"

#include "libmcdata_machineconfigurationxsd.hpp"
#include "libmcdata_machineconfigurationversion.hpp"
#include "libmcdata_machineconfigurationversioniterator.hpp"
#include "libmcdata_machineconfigurationtypeiterator.hpp"
#include "libmcdata_machineconfigurationasset.hpp"
#include "libmcdata_machineconfigurationassetiterator.hpp"

#include <memory>
#include <cstdint>

using namespace LibMCData::Impl;

/*************************************************************************************************************************
 Class definition of CMachineConfigurationType 
**************************************************************************************************************************/

CMachineConfigurationType* CMachineConfigurationType::makeFrom(CMachineConfigurationType* pMachineConfigurationType)
{
	if (pMachineConfigurationType == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	return new CMachineConfigurationType(
		pMachineConfigurationType->GetSQLHandler(),
		pMachineConfigurationType->GetUUID(),
		pMachineConfigurationType->GetName(),
		pMachineConfigurationType->GetSchemaType(),
		pMachineConfigurationType->GetTimestamp());
}

CMachineConfigurationType* CMachineConfigurationType::makeBySchema(AMCData::PSQLHandler pSQLHandler, const std::string& sSchemaType)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	if (sSchemaType.empty())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM, "Machine configuration Schema Type is empty.");

	auto pStatement = pSQLHandler->prepareStatement(
		"SELECT uuid, name, schematype, timestamp FROM machineconfiguration_types WHERE schematype = ?");

	pStatement->setString(1, sSchemaType);
	if (pStatement->nextRow()) {
		std::string sDBUUID = pStatement->getColumnString(1);
		std::string sDBName = pStatement->getColumnString(2);
		std::string sDBSchemaType = pStatement->getColumnString(3);
		std::string sDBTimestamp = pStatement->getColumnString(4);

		return new CMachineConfigurationType(pSQLHandler, sDBUUID, sDBName, sDBSchemaType, sDBTimestamp);
	}
	else {
		return nullptr;
	}
}

CMachineConfigurationType* CMachineConfigurationType::makeByUUID(AMCData::PSQLHandler pSQLHandler, const std::string& sUUID)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	if (sUUID.empty())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM, "Machine configuration Type UUID is empty.");

	std::string sNormalizedUUID = AMCCommon::CUtils::normalizeUUIDString(sUUID);

	auto pStatement = pSQLHandler->prepareStatement(
		"SELECT uuid, name, schematype, timestamp FROM machineconfiguration_types WHERE uuid = ?");

	pStatement->setString(1, sNormalizedUUID);

	if (!pStatement->nextRow())
		return nullptr; // Type not found

	std::string sDBUUID = pStatement->getColumnString(1);
	std::string sDBName = pStatement->getColumnString(2);
	std::string sDBSchemaType = pStatement->getColumnString(3);
	std::string sDBTimestamp = pStatement->getColumnString(4);

	return new CMachineConfigurationType(pSQLHandler, sDBUUID, sDBName, sDBSchemaType, sDBTimestamp);
}

CMachineConfigurationType* CMachineConfigurationType::createNewConfigurationType(AMCData::PSQLHandler pSQLHandler, const std::string& sSchemaType, const std::string& sName)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	auto sNewCfgUUID = AMCCommon::CUtils::createUUID();

	AMCCommon::CChrono chrono;
	auto sTimeStamp = chrono.getUTCTimeInISO8601();

	auto pStatement = pSQLHandler->prepareStatement(
		"INSERT INTO machineconfiguration_types (uuid, name, schematype, activeversionuuid, timestamp) "
		"VALUES (?, ?, ?, ?, ?)");
	pStatement->setString(1, sNewCfgUUID);
	pStatement->setString(2, sName);
	pStatement->setString(3, sSchemaType);
	pStatement->setString(4, "00000000-0000-0000-0000-000000000000");
	pStatement->setString(5, sTimeStamp);

	pStatement->execute();
	pStatement = nullptr;

	return makeBySchema(pSQLHandler, sSchemaType);
}

IMachineConfigurationTypeIterator* CMachineConfigurationType::listRegisteredConfigurationTypes(AMCData::PSQLHandler pSQLHandler)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	auto pStatement = pSQLHandler->prepareStatement(
		"SELECT uuid, name, schematype, timestamp FROM machineconfiguration_types "
		"ORDER BY name ASC");

	auto pIterator = std::make_unique<CMachineConfigurationTypeIterator>();

	while (pStatement->nextRow()) {
		std::string sUUID = pStatement->getColumnString(1);
		std::string sName = pStatement->getColumnString(2);
		std::string sSchemaType = pStatement->getColumnString(3);
		std::string sTimestamp = pStatement->getColumnString(4);

		auto pType = std::make_shared<CMachineConfigurationType>(pSQLHandler, sUUID, sName, sSchemaType, sTimestamp);

		pIterator->AddType(pType);
	}

	return pIterator.release();
}

CMachineConfigurationType::CMachineConfigurationType(AMCData::PSQLHandler pSQLHandler, const std::string& sUUID, const std::string& sName, const std::string& sSchemaType, const std::string& sTimestamp)
: m_pSQLHandler (pSQLHandler), 
	m_sUUID (AMCCommon::CUtils::normalizeUUIDString(sUUID)),
	m_sName (sName),
	m_sSchemaType (sSchemaType),
	m_sTimestamp(sTimestamp)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);
}

CMachineConfigurationType::~CMachineConfigurationType()
{
}

AMCData::PSQLHandler CMachineConfigurationType::GetSQLHandler()
{
	if (m_pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	return m_pSQLHandler;
}

std::string CMachineConfigurationType::GetUUID()
{
	return m_sUUID;
}

std::string CMachineConfigurationType::GetName()
{
	return m_sName;
}

std::string CMachineConfigurationType::GetSchemaType()
{
	return m_sSchemaType;
}

std::string CMachineConfigurationType::GetTimestamp()
{
	return m_sTimestamp;
}

IMachineConfigurationXSD* CMachineConfigurationType::GetLatestXSD()
{
	return CMachineConfigurationXSD::getLatestXSDForType(m_pSQLHandler, m_sUUID);
}

IMachineConfigurationXSDIterator* CMachineConfigurationType::ListXSDVersions()
{
	return CMachineConfigurationXSD::listConfigurationXSDVersions(m_pSQLHandler, m_sUUID);
}

LibMCData_uint32 CMachineConfigurationType::GetLatestXSDNumericVersion()
{	
	return CMachineConfigurationXSD::getLatestXSDNumericVersionForType(m_pSQLHandler, m_sUUID);
}

IMachineConfigurationXSD* CMachineConfigurationType::FindXSDByUUID(const std::string & sXSDUUID)
{
	return CMachineConfigurationXSD::findXSDByUUID(m_pSQLHandler, sXSDUUID);
}

IMachineConfigurationXSD* CMachineConfigurationType::FindXSDByNumericVersion(const LibMCData_uint32 nXSDNumericVersion)
{
	return CMachineConfigurationXSD::findXSDByNumericVersion(m_pSQLHandler, m_sUUID, nXSDNumericVersion);
}

IMachineConfigurationXSD* CMachineConfigurationType::RegisterXSDVersion(const std::string& sXSDString, const LibMCData_uint32 nXSDVersion, const LibMCData_uint32 nMinReaderVersion)
{
	return CMachineConfigurationXSD::registerXSDVersionForType(m_pSQLHandler, m_sUUID, sXSDString, nXSDVersion, nMinReaderVersion);
}

bool CMachineConfigurationType::HasXSDVersion(const LibMCData_uint32 nXSDVersion)
{
	auto pStatement = m_pSQLHandler->prepareStatement("SELECT uuid FROM machineconfiguration_xsds WHERE typeuuid = ? AND schemaversionnumber = ?");
	pStatement->setString(1, m_sUUID);
	pStatement->setInt(2, nXSDVersion);
	return pStatement->nextRow();
}

std::string CMachineConfigurationType::GetBranchHeadUUID(const LibMCData_uint32 nSchemaVersion)
{
	auto pStatement = m_pSQLHandler->prepareStatement("SELECT headversionuuid FROM machineconfiguration_branches WHERE typeuuid = ? AND schemaversion = ?");
	pStatement->setString(1, m_sUUID);
	pStatement->setInt(2, nSchemaVersion);
	if (!pStatement->nextRow())
		return "";

	return AMCCommon::CUtils::normalizeUUIDString(pStatement->getColumnString(1));
}

void CMachineConfigurationType::SetBranchHead(const LibMCData_uint32 nSchemaVersion, const std::string& sHeadVersionUUID)
{
	std::string sNormalizedUUID = AMCCommon::CUtils::normalizeUUIDString(sHeadVersionUUID);

	std::unique_ptr<CMachineConfigurationVersion> pVersion(CMachineConfigurationVersion::findConfigurationVersionByUUID(m_pSQLHandler, sNormalizedUUID));
	if (pVersion.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_COULDNOTFINDMACHINECONFIGURATIONVERSIONBYUUID, sNormalizedUUID);

	std::unique_ptr<CMachineConfigurationXSD> pXSD(CMachineConfigurationXSD::findXSDByUUID(m_pSQLHandler, pVersion->GetXSDUUID()));
	if (pXSD->GetTypeUUID() != m_sUUID)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_MACHINECONFIGURATIONTYPEMISMATCH, sNormalizedUUID);
	if (pXSD->GetXSDVersion() != nSchemaVersion)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM, "version " + sNormalizedUUID + " has schema version " + std::to_string(pXSD->GetXSDVersion()) + ", not " + std::to_string(nSchemaVersion));

	std::string sTimestamp = AMCCommon::CChrono().getUTCTimeInISO8601();

	auto pTransaction = m_pSQLHandler->beginTransaction();

	auto pDelete = pTransaction->prepareStatement("DELETE FROM machineconfiguration_branches WHERE typeuuid = ? AND schemaversion = ?");
	pDelete->setString(1, m_sUUID);
	pDelete->setInt(2, nSchemaVersion);
	pDelete->execute();
	pDelete = nullptr;

	auto pInsert = pTransaction->prepareStatement("INSERT INTO machineconfiguration_branches (typeuuid, schemaversion, headversionuuid, timestamp) VALUES (?, ?, ?, ?)");
	pInsert->setString(1, m_sUUID);
	pInsert->setInt(2, nSchemaVersion);
	pInsert->setString(3, sNormalizedUUID);
	pInsert->setString(4, sTimestamp);
	pInsert->execute();
	pInsert = nullptr;

	auto pActive = pTransaction->prepareStatement("UPDATE machineconfiguration_types SET activeversionuuid = ? WHERE uuid = ?");
	pActive->setString(1, sNormalizedUUID);
	pActive->setString(2, m_sUUID);
	pActive->execute();
	pActive = nullptr;

	pTransaction->commit();
}

void CMachineConfigurationType::ListBranchSchemaVersions(LibMCData_uint64 nSchemaVersionsBufferSize, LibMCData_uint64* pSchemaVersionsNeededCount, LibMCData_uint32* pSchemaVersionsBuffer)
{
	std::vector<LibMCData_uint32> schemaVersions;
	auto pStatement = m_pSQLHandler->prepareStatement("SELECT schemaversion FROM machineconfiguration_branches WHERE typeuuid = ? ORDER BY schemaversion ASC");
	pStatement->setString(1, m_sUUID);
	while (pStatement->nextRow())
		schemaVersions.push_back(static_cast<LibMCData_uint32>(pStatement->getColumnInt(1)));

	if (pSchemaVersionsNeededCount != nullptr)
		*pSchemaVersionsNeededCount = schemaVersions.size();

	if (pSchemaVersionsBuffer != nullptr) {
		if (nSchemaVersionsBufferSize < schemaVersions.size())
			throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_BUFFERTOOSMALL);
		for (size_t nIndex = 0; nIndex < schemaVersions.size(); nIndex++)
			pSchemaVersionsBuffer[nIndex] = schemaVersions[nIndex];
	}
}

IMachineConfigurationXSD* CMachineConfigurationType::RegisterNewXSD(const std::string & sXSDString, const LibMCData_uint32 nXSDVersion)
{
	return CMachineConfigurationXSD::createNewXSDForType(m_pSQLHandler, m_sUUID, sXSDString, nXSDVersion);
}

IMachineConfigurationVersion* CMachineConfigurationType::CreateDefaultConfiguration(const std::string& sXSDUUID, const std::string& sDefaultXML, const std::string& sTimeStampUTC)
{
	return CMachineConfigurationVersion::createDefaultConfigurationForXSD(m_pSQLHandler, sXSDUUID, sDefaultXML, sTimeStampUTC);
}

IMachineConfigurationVersionIterator* CMachineConfigurationType::ListAllConfigurationVersions()
{	
	auto pReturnIterator = std::make_unique<CMachineConfigurationVersionIterator>();

	auto pXSDIterator = ListXSDVersions();
	while (pXSDIterator->MoveNext()) {
		auto pXSDVersion = pXSDIterator->GetCurrent();
		if (pXSDVersion != nullptr) {
			auto pVersionIterator = ListConfigurationVersionsForXSD(pXSDVersion->GetUUID());
			while (pVersionIterator->MoveNext()) {
				auto pConfigurationVersion = dynamic_cast<CMachineConfigurationVersion*>(pVersionIterator->GetCurrent());
				if (pConfigurationVersion != nullptr)
					pReturnIterator->AddVersion(CMachineConfigurationVersion::makeSharedFrom(pConfigurationVersion));
			}
		}
	}

	return pReturnIterator.release();
}

IMachineConfigurationVersionIterator* CMachineConfigurationType::ListConfigurationVersionsForXSD(const std::string& sXSDUUID)
{
	return CMachineConfigurationVersion::listConfigurationVersionsForXSD(m_pSQLHandler, sXSDUUID);
}

IMachineConfigurationVersion* CMachineConfigurationType::FindConfigurationVersionByUUID(const std::string & sVersionUUID)
{
	return CMachineConfigurationVersion::findConfigurationVersionByUUID(m_pSQLHandler, sVersionUUID);
}

IMachineConfigurationVersion* CMachineConfigurationType::GetActiveConfigurationVersion()
{
	if (m_pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	auto pStatement = m_pSQLHandler->prepareStatement(
		"SELECT activeversionuuid FROM machineconfiguration_types WHERE uuid = ?"
	);
	pStatement->setString(1, m_sUUID);

	if (!pStatement->nextRow())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_COULDNOTFINDMACHINECONFIGURATIONTYPE, m_sUUID);

	std::string sActiveVersionUUID = pStatement->getColumnString(1);
	sActiveVersionUUID = AMCCommon::CUtils::normalizeUUIDString(sActiveVersionUUID);

	if (sActiveVersionUUID.empty() || sActiveVersionUUID == "00000000-0000-0000-0000-000000000000")
		return nullptr;

	// Create instance of MachineConfigurationVersion from UUID
	return CMachineConfigurationVersion::findConfigurationVersionByUUID(m_pSQLHandler, sActiveVersionUUID);
}

IMachineConfigurationVersion* CMachineConfigurationType::GetLatestConfigurationVersion()
{
	// Wrap the returned raw pointer to avoid leaking it and to guard against a
	// type that has been registered but has no XSD version yet (returns null).
	std::unique_ptr<IMachineConfigurationXSD> pLatestXSD(CMachineConfigurationXSD::getLatestXSDForType(m_pSQLHandler, m_sUUID));
	if (pLatestXSD.get() == nullptr)
		return nullptr;

	return CMachineConfigurationVersion::getLatestConfigurationVersionForXSD(m_pSQLHandler, pLatestXSD->GetUUID());
}

void CMachineConfigurationType::SetActiveConfigurationVersion(const std::string& sVersionUUID)
{
	if (m_pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	std::string sNormalizedUUID = AMCCommon::CUtils::normalizeUUIDString(sVersionUUID);

	// Validate if the configuration version exists and matches this type
	auto pVersion = CMachineConfigurationVersion::findConfigurationVersionByUUID(m_pSQLHandler, sNormalizedUUID);
	if (pVersion == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_COULDNOTFINDMACHINECONFIGURATIONVERSIONBYUUID, "Configuration version with UUID =  " + sVersionUUID + " is not found");

	// Ensure this version belongs to the current configuration type
	std::string sVersionXSDUUID = pVersion->GetXSDUUID();
	auto pXSD = CMachineConfigurationXSD::findXSDByUUID(m_pSQLHandler, sVersionXSDUUID);
	if (pXSD == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_COULDNOTFINDMACHINECONFIGURATIONXSDBYUUID, "Configuration XSD with UUID =  " + sVersionXSDUUID + " is not found");

	std::string sXSDTypeUUID = pXSD->GetTypeUUID();
	if (sXSDTypeUUID != m_sUUID)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_MACHINECONFIGURATIONTYPEMISMATCH, "Configuration XSD for requested version has type " + pXSD->GetTypeUUID() + " but current type is " + m_sUUID);

	// Perform the update
	auto pStatement = m_pSQLHandler->prepareStatement(
		"UPDATE machineconfiguration_types SET activeversionuuid = ? WHERE uuid = ?"
	);

	pStatement->setString(1, sNormalizedUUID);
	pStatement->setString(2, m_sUUID);
	pStatement->execute();
}

IMachineConfigurationAsset* CMachineConfigurationType::CreateAsset(const std::string& sStreamUUID, const std::string& sSHA256, const std::string& sAssetClass, const std::string& sFileName, const std::string& sMimeType, const LibMCData_uint64 nSize, const std::string& sDescription, const std::string& sOrigin, const std::string& sUserUUID)
{
	if (m_pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	std::string sNormalizedStreamUUID = AMCCommon::CUtils::normalizeUUIDString(sStreamUUID);
	std::string sNormalizedUserUUID = AMCCommon::CUtils::normalizeUUIDString(sUserUUID);
	std::string sNormalizedSHA256;
	try {
		sNormalizedSHA256 = AMCCommon::CUtils::normalizeSHA256String(sSHA256);
	}
	catch (...) {
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDMACHINECONFIGURATIONASSET, "invalid SHA256: " + sSHA256);
	}
	if (sAssetClass.empty() || (sAssetClass.length() > 256))
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDMACHINECONFIGURATIONASSET, "invalid asset class");
	if (sFileName.empty() || (sFileName.length() > 256))
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDMACHINECONFIGURATIONASSET, "invalid file name");
	if (sMimeType.empty() || (sMimeType.length() > 256))
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDMACHINECONFIGURATIONASSET, "invalid mime type");
	if ((sDescription.length() > 1024) || (sOrigin.length() > 256))
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDMACHINECONFIGURATIONASSET, "description or origin too long");
	if (nSize > (LibMCData_uint64)INT64_MAX)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDMACHINECONFIGURATIONASSET, "invalid size");

	auto pStreamStatement = m_pSQLHandler->prepareStatement("SELECT uuid FROM storage_streams WHERE uuid = ?");
	pStreamStatement->setString(1, sNormalizedStreamUUID);
	if (!pStreamStatement->nextRow())
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDMACHINECONFIGURATIONASSET, "storage stream not found: " + sNormalizedStreamUUID);
	pStreamStatement = nullptr;

	if (CMachineConfigurationAsset::findBySHA256(m_pSQLHandler, m_sUUID, sNormalizedSHA256).get() != nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_MACHINECONFIGURATIONASSETALREADYEXISTS, sNormalizedSHA256);

	std::string sNewUUID = AMCCommon::CUtils::createUUID();
	AMCCommon::CChrono chrono;
	std::string sTimestamp = chrono.getUTCTimeInISO8601();

	auto pInsert = m_pSQLHandler->prepareStatement(
		"INSERT INTO machineconfiguration_assets (uuid, typeuuid, streamuuid, sha256, assetclass, filename, mimetype, size, description, origin, useruuid, timestamp) "
		"VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
	pInsert->setString(1, sNewUUID);
	pInsert->setString(2, m_sUUID);
	pInsert->setString(3, sNormalizedStreamUUID);
	pInsert->setString(4, sNormalizedSHA256);
	pInsert->setString(5, sAssetClass);
	pInsert->setString(6, sFileName);
	pInsert->setString(7, sMimeType);
	pInsert->setInt64(8, (int64_t)nSize);
	pInsert->setString(9, sDescription);
	pInsert->setString(10, sOrigin);
	pInsert->setString(11, sNormalizedUserUUID);
	pInsert->setString(12, sTimestamp);
	pInsert->execute();

	return new CMachineConfigurationAsset(sNewUUID, m_sUUID, sNormalizedStreamUUID, sNormalizedSHA256, sAssetClass, sFileName, sMimeType, nSize, sDescription, sOrigin, sNormalizedUserUUID, sTimestamp);
}

IMachineConfigurationAsset* CMachineConfigurationType::FindAssetByUUID(const std::string& sAssetUUID)
{
	auto pAsset = CMachineConfigurationAsset::findByUUID(m_pSQLHandler, m_sUUID, sAssetUUID);
	if (pAsset.get() == nullptr)
		return nullptr;

	return CMachineConfigurationAsset::makeFrom(pAsset.get());
}

IMachineConfigurationAsset* CMachineConfigurationType::FindAssetBySHA256(const std::string& sSHA256)
{
	auto pAsset = CMachineConfigurationAsset::findBySHA256(m_pSQLHandler, m_sUUID, sSHA256);
	if (pAsset.get() == nullptr)
		return nullptr;

	return CMachineConfigurationAsset::makeFrom(pAsset.get());
}

IMachineConfigurationAssetIterator* CMachineConfigurationType::ListAssets(const std::string& sAssetClass)
{
	if (m_pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	std::string sQuery = "SELECT " + CMachineConfigurationAsset::getSelectColumns() + " FROM machineconfiguration_assets WHERE typeuuid = ?";
	if (!sAssetClass.empty())
		sQuery += " AND assetclass = ?";
	sQuery += " ORDER BY timestamp DESC";

	auto pStatement = m_pSQLHandler->prepareStatement(sQuery);
	pStatement->setString(1, m_sUUID);
	if (!sAssetClass.empty())
		pStatement->setString(2, sAssetClass);

	auto pIterator = std::make_unique<CMachineConfigurationAssetIterator>();
	while (pStatement->nextRow())
		pIterator->AddAsset(CMachineConfigurationAsset::makeFromStatement(pStatement.get()));

	return pIterator.release();
}

IMachineConfigurationVersionIterator* CMachineConfigurationType::ListVersionsReferencingAsset(const std::string& sAssetUUID)
{
	if (m_pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	auto pAsset = CMachineConfigurationAsset::findByUUID(m_pSQLHandler, m_sUUID, sAssetUUID);
	if (pAsset.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_COULDNOTFINDMACHINECONFIGURATIONASSET, sAssetUUID);

	auto pStatement = m_pSQLHandler->prepareStatement(
		"SELECT DISTINCT v.uuid, v.xsduuid, v.configurationversionnumber, v.parentversionuuid, v.configurationxmlstring, v.useruuid, v.timestamp, v.name "
		"FROM machineconfiguration_assetreferences r "
		"JOIN machineconfiguration_versions v ON v.uuid = r.versionuuid "
		"WHERE r.assetuuid = ? "
		"ORDER BY v.timestamp ASC, v.configurationversionnumber ASC");
	pStatement->setString(1, pAsset->GetUUID());

	auto pIterator = std::make_unique<CMachineConfigurationVersionIterator>();
	while (pStatement->nextRow()) {
		auto pVersion = std::make_shared<CMachineConfigurationVersion>(m_pSQLHandler,
			pStatement->getColumnString(1), pStatement->getColumnString(2), (LibMCData_uint32)pStatement->getColumnInt(3),
			pStatement->getColumnString(4), pStatement->getColumnString(5), pStatement->getColumnString(6),
			pStatement->getColumnString(7), pStatement->getColumnString(8));
		pIterator->AddVersion(pVersion);
	}

	return pIterator.release();
}