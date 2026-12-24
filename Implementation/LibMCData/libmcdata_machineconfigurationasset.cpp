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


Abstract: This is a stub class definition of CMachineConfigurationAsset

*/

#include "libmcdata_machineconfigurationasset.hpp"
#include "libmcdata_interfaceexception.hpp"

// Include custom headers here.
#include "common_utils.hpp"

using namespace LibMCData::Impl;

/*************************************************************************************************************************
 Class definition of CMachineConfigurationAsset 
**************************************************************************************************************************/

CMachineConfigurationAsset::CMachineConfigurationAsset(const std::string& sUUID, const std::string& sTypeUUID, const std::string& sStreamUUID, const std::string& sSHA256, const std::string& sAssetClass,
	const std::string& sFileName, const std::string& sMimeType, uint64_t nSize, const std::string& sDescription, const std::string& sOrigin, const std::string& sUserUUID, const std::string& sTimestamp)
	: m_sUUID(AMCCommon::CUtils::normalizeUUIDString(sUUID)),
	m_sTypeUUID(AMCCommon::CUtils::normalizeUUIDString(sTypeUUID)),
	m_sStreamUUID(AMCCommon::CUtils::normalizeUUIDString(sStreamUUID)),
	m_sSHA256(sSHA256),
	m_sAssetClass(sAssetClass),
	m_sFileName(sFileName),
	m_sMimeType(sMimeType),
	m_nSize(nSize),
	m_sDescription(sDescription),
	m_sOrigin(sOrigin),
	m_sUserUUID(sUserUUID),
	m_sTimestamp(sTimestamp)
{
}

CMachineConfigurationAsset::~CMachineConfigurationAsset()
{
}

CMachineConfigurationAsset* CMachineConfigurationAsset::makeFrom(CMachineConfigurationAsset* pAsset)
{
	if (pAsset == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	return new CMachineConfigurationAsset(pAsset->m_sUUID, pAsset->m_sTypeUUID, pAsset->m_sStreamUUID, pAsset->m_sSHA256, pAsset->m_sAssetClass,
		pAsset->m_sFileName, pAsset->m_sMimeType, pAsset->m_nSize, pAsset->m_sDescription, pAsset->m_sOrigin, pAsset->m_sUserUUID, pAsset->m_sTimestamp);
}

std::string CMachineConfigurationAsset::getSelectColumns()
{
	return "uuid, typeuuid, streamuuid, sha256, assetclass, filename, mimetype, size, description, origin, useruuid, timestamp";
}

std::shared_ptr<CMachineConfigurationAsset> CMachineConfigurationAsset::makeFromStatement(AMCData::CSQLStatement* pStatement)
{
	if (pStatement == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	return std::make_shared<CMachineConfigurationAsset>(
		pStatement->getColumnString(1),
		pStatement->getColumnString(2),
		pStatement->getColumnString(3),
		pStatement->getColumnString(4),
		pStatement->getColumnString(5),
		pStatement->getColumnString(6),
		pStatement->getColumnString(7),
		(uint64_t)pStatement->getColumnInt64(8),
		pStatement->getColumnString(9),
		pStatement->getColumnString(10),
		pStatement->getColumnString(11),
		pStatement->getColumnString(12));
}

std::shared_ptr<CMachineConfigurationAsset> CMachineConfigurationAsset::findByUUID(AMCData::PSQLHandler pSQLHandler, const std::string& sTypeUUID, const std::string& sAssetUUID)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	auto pStatement = pSQLHandler->prepareStatement("SELECT " + getSelectColumns() + " FROM machineconfiguration_assets WHERE uuid = ? AND typeuuid = ?");
	pStatement->setString(1, AMCCommon::CUtils::normalizeUUIDString(sAssetUUID));
	pStatement->setString(2, AMCCommon::CUtils::normalizeUUIDString(sTypeUUID));

	if (!pStatement->nextRow())
		return nullptr;

	return makeFromStatement(pStatement.get());
}

std::shared_ptr<CMachineConfigurationAsset> CMachineConfigurationAsset::findBySHA256(AMCData::PSQLHandler pSQLHandler, const std::string& sTypeUUID, const std::string& sSHA256)
{
	if (pSQLHandler.get() == nullptr)
		throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

	auto pStatement = pSQLHandler->prepareStatement("SELECT " + getSelectColumns() + " FROM machineconfiguration_assets WHERE sha256 = ? AND typeuuid = ?");
	pStatement->setString(1, AMCCommon::CUtils::normalizeSHA256String(sSHA256));
	pStatement->setString(2, AMCCommon::CUtils::normalizeUUIDString(sTypeUUID));

	if (!pStatement->nextRow())
		return nullptr;

	return makeFromStatement(pStatement.get());
}

std::string CMachineConfigurationAsset::GetUUID()
{
	return m_sUUID;
}

std::string CMachineConfigurationAsset::GetTypeUUID()
{
	return m_sTypeUUID;
}

std::string CMachineConfigurationAsset::GetStreamUUID()
{
	return m_sStreamUUID;
}

std::string CMachineConfigurationAsset::GetSHA256()
{
	return m_sSHA256;
}

std::string CMachineConfigurationAsset::GetAssetClass()
{
	return m_sAssetClass;
}

std::string CMachineConfigurationAsset::GetFileName()
{
	return m_sFileName;
}

std::string CMachineConfigurationAsset::GetMimeType()
{
	return m_sMimeType;
}

LibMCData_uint64 CMachineConfigurationAsset::GetSize()
{
	return m_nSize;
}

std::string CMachineConfigurationAsset::GetDescription()
{
	return m_sDescription;
}

std::string CMachineConfigurationAsset::GetOrigin()
{
	return m_sOrigin;
}

std::string CMachineConfigurationAsset::GetUserUUID()
{
	return m_sUserUUID;
}

std::string CMachineConfigurationAsset::GetTimestamp()
{
	return m_sTimestamp;
}
