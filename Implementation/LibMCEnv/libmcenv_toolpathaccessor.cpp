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

*/


#include "libmcenv_toolpathaccessor.hpp"
#include "libmcenv_toolpathlayer.hpp"
#include "libmcenv_toolpathpart.hpp"
#include "libmcenv_interfaceexception.hpp"
#include "libmcenv_xmldocument.hpp"
#include "libmcenv_xmldocumentnode.hpp"

// Include custom headers here.
#include "Common/common_utils.hpp"

using namespace LibMCEnv::Impl;

/*************************************************************************************************************************
 Class definition of CToolpathAccessor 
**************************************************************************************************************************/

CToolpathAccessor::CToolpathAccessor(const std::string& sStorageUUID, const std::string& sBuildUUID, AMC::PToolpathHandler pToolpathHandler, AMC::PMeshHandler pMeshHandler)
	: m_sStorageUUID(AMCCommon::CUtils::normalizeUUIDString(sStorageUUID)), 
	m_sBuildUUID(AMCCommon::CUtils::normalizeUUIDString(sBuildUUID)),	
	m_pMeshHandler(pMeshHandler),
	m_pToolpathHandler(pToolpathHandler)
{
	if (pToolpathHandler.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
	if (pMeshHandler.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
}

CToolpathAccessor::~CToolpathAccessor()
{
}

std::string CToolpathAccessor::GetStorageUUID()
{
	return m_sStorageUUID;
}

std::string CToolpathAccessor::GetBuildUUID()
{
	return m_sBuildUUID;
}

LibMCEnv_uint32 CToolpathAccessor::GetLayerCount()
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	return pToolpathEntity->getLayerCount();

}

void CToolpathAccessor::RegisterCustomSegmentAttribute(const std::string& sNameSpace, const std::string& sAttributeName, const LibMCEnv::eToolpathAttributeType eAttributeType)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	pToolpathEntity->registerCustomSegmentAttribute(sNameSpace, sAttributeName, eAttributeType);

}

IToolpathLayer * CToolpathAccessor::LoadLayer(const LibMCEnv_uint32 nLayerIndex)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);

	if (nLayerIndex >= pToolpathEntity->getLayerCount())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLAYERINDEX);

	return new CToolpathLayer(pToolpathEntity->readLayer (nLayerIndex, m_pToolpathHandler->getDisabledParts (m_sStorageUUID)));
}

LibMCEnv_uint32 CToolpathAccessor::GetProfileCount()
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	return pToolpathEntity->getProfileCount();
}

void CToolpathAccessor::GetProfileInfo(const LibMCEnv_uint32 nProfileIndex, std::string& sUUID, std::string& sName)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	pToolpathEntity->getProfileInfo(nProfileIndex, sUUID, sName);
}

LibMCEnv_uint32 CToolpathAccessor::GetProfileModifierCount(const LibMCEnv_uint32 nProfileIndex)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	return pToolpathEntity->getProfileModifierCount(nProfileIndex);
}

void CToolpathAccessor::GetProfileModifierInfo(const LibMCEnv_uint32 nProfileIndex, const LibMCEnv_uint32 nModifierIndex, std::string& sNamespace, std::string& sValueName, LibMCEnv::eToolpathProfileModificationType& eModificationType, LibMCEnv::eToolpathProfileModificationFactor& eModificationFactor, LibMCEnv_double& dMinValue, LibMCEnv_double& dMaxValue)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	pToolpathEntity->getProfileModifierInfo(nProfileIndex, nModifierIndex, sNamespace, sValueName, eModificationType, eModificationFactor, dMinValue, dMaxValue);
}

bool CToolpathAccessor::ProfileHasValue(const LibMCEnv_uint32 nProfileIndex, const std::string& sNamespace, const std::string& sValueName)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	return pToolpathEntity->profileHasValue(nProfileIndex, sNamespace, sValueName);
}

LibMCEnv_double CToolpathAccessor::GetProfileDoubleValueDef(const LibMCEnv_uint32 nProfileIndex, const std::string& sNamespace, const std::string& sValueName, const LibMCEnv_double dDefaultValue)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	return pToolpathEntity->getProfileDoubleValueDef(nProfileIndex, sNamespace, sValueName, dDefaultValue);
}

bool CToolpathAccessor::GetProfileTypedValueRange(const LibMCEnv_uint32 nProfileIndex, const LibMCEnv::eToolpathProfileValueType eValueType, LibMCEnv_double& dMinValue, LibMCEnv_double& dMaxValue)
{
	if (eValueType == LibMCEnv::eToolpathProfileValueType::Custom)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "profile value type must not be custom");

	std::string sValueName = AMC::CToolpathLayerData::getValueNameByType(eValueType);

	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	return pToolpathEntity->getProfileValueRange(nProfileIndex, "", sValueName, dMinValue, dMaxValue);
}

LibMCEnv_uint32 CToolpathAccessor::FindNonEmptyLayer(const LibMCEnv_uint32 nMinLayerIndex, const LibMCEnv_uint32 nMaxLayerIndex, const bool bFromMinToMax)
{
	if (nMinLayerIndex > nMaxLayerIndex)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "MinLayerIndex must not be larger than MaxLayerIndex");

	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);

	uint32_t nLayerIndex = 0;
	if (!pToolpathEntity->findNonEmptyLayer(nMinLayerIndex, nMaxLayerIndex, bFromMinToMax, nLayerIndex))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NONONEMPTYLAYERFOUND, "no non-empty layer between " + std::to_string(nMinLayerIndex) + " and " + std::to_string(nMaxLayerIndex));

	return nLayerIndex;
}

LibMCEnv_double CToolpathAccessor::GetUnits()
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	return pToolpathEntity->getUnits();
}


LibMCEnv_uint32 CToolpathAccessor::GetPartCount()
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	return pToolpathEntity->getPartCount();
}

IToolpathPart* CToolpathAccessor::GetPart(const LibMCEnv_uint32 nPartIndex)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	auto pPart = pToolpathEntity->getPart(nPartIndex);

	return new CToolpathPart(pPart, m_pMeshHandler, m_pToolpathHandler, m_sStorageUUID);
}

IToolpathPart* CToolpathAccessor::FindPartByUUID(const std::string& sPartUUID)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	auto pPart = pToolpathEntity->findPartByUUID(sPartUUID);
	if (pPart.get() != nullptr)
		return new CToolpathPart(pPart, m_pMeshHandler, m_pToolpathHandler, m_sStorageUUID);

	return nullptr;

}

LibMCEnv_int32 CToolpathAccessor::GetBuildHeightInUnits()
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, true);
	uint32_t nLayerCount = pToolpathEntity->getLayerCount();
	if (nLayerCount == 0)
		return 0;

	return pToolpathEntity->getLayerZInUnits(nLayerCount - 1);

}

LibMCEnv_int32 CToolpathAccessor::GetZValueInUnits(const LibMCEnv_uint32 nLayerIndex)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	uint32_t nLayerCount = pToolpathEntity->getLayerCount();
	if (nLayerCount == 0)
		return 0;

	if (nLayerIndex >= nLayerCount)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLAYERINDEX);

	return pToolpathEntity->getLayerZInUnits(nLayerIndex);

}

LibMCEnv_double CToolpathAccessor::GetBuildHeightInMM()
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	uint32_t nLayerCount = pToolpathEntity->getLayerCount();
	if (nLayerCount == 0)
		return 0.0;

	return pToolpathEntity->getLayerZInUnits(nLayerCount - 1) * pToolpathEntity->getUnits();

}

LibMCEnv_double CToolpathAccessor::GetZValueInMM(const LibMCEnv_uint32 nLayerIndex)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	uint32_t nLayerCount = pToolpathEntity->getLayerCount();
	if (nLayerCount == 0)
		return 0.0;

	if (nLayerIndex >= nLayerCount)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLAYERINDEX);

	return pToolpathEntity->getLayerZInUnits(nLayerIndex) * pToolpathEntity->getUnits();

}

LibMCEnv_uint32 CToolpathAccessor::GetMetaDataCount()
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	return pToolpathEntity->getMetaDataCount();
}

void CToolpathAccessor::GetMetaDataInfo(const LibMCEnv_uint32 nMetaDataIndex, std::string& sNamespace, std::string& sName)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	pToolpathEntity->getMetaDataInfo(nMetaDataIndex, sNamespace, sName);
}

IXMLDocumentNode* CToolpathAccessor::GetMetaDataContent(const LibMCEnv_uint32 nMetaDataIndex)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	auto pXMLDocumentInstance = pToolpathEntity->getMetaData(nMetaDataIndex);
	return new CXMLDocumentNode (pXMLDocumentInstance, pXMLDocumentInstance->GetRootNode ());
}

bool CToolpathAccessor::HasUniqueMetaData(const std::string& sNamespace, const std::string& sName)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	return pToolpathEntity->hasUniqueMetaData(sNamespace, sName);
}

IXMLDocumentNode* CToolpathAccessor::FindUniqueMetaData(const std::string& sNamespace, const std::string& sName)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	auto pXMLDocumentInstance = pToolpathEntity->findUniqueMetaData(sNamespace, sName);
	return new CXMLDocumentNode(pXMLDocumentInstance, pXMLDocumentInstance->GetRootNode());
}

bool CToolpathAccessor::HasBinaryMetaData(const std::string& sPath)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	return pToolpathEntity->hasBinaryMetaData(sPath);

}

void CToolpathAccessor::GetBinaryMetaData(const std::string& sPath, LibMCEnv_uint64 nMetaDataBufferSize, LibMCEnv_uint64* pMetaDataNeededCount, LibMCEnv_uint8* pMetaDataBuffer)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	pToolpathEntity->getBinaryMetaData(sPath, nMetaDataBufferSize, pMetaDataNeededCount, pMetaDataBuffer);

}

std::string CToolpathAccessor::GetBinaryMetaDataAsString(const std::string& sPackagePath)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	return pToolpathEntity->getBinaryMetaDataAsString(sPackagePath);

}

bool CToolpathAccessor::HasBinaryMetaDataSchema(const std::string& sRelationshipSchema)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	return pToolpathEntity->hasUniqueBinaryMetaDataSchema(sRelationshipSchema);

}

void CToolpathAccessor::GetBinaryMetaDataBySchema(const std::string& sRelationshipSchema, LibMCEnv_uint64 nMetaDataBufferSize, LibMCEnv_uint64* pMetaDataNeededCount, LibMCEnv_uint8* pMetaDataBuffer)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	pToolpathEntity->getBinaryMetaDataBySchema(sRelationshipSchema, nMetaDataBufferSize, pMetaDataNeededCount, pMetaDataBuffer);

}

std::string CToolpathAccessor::GetBinaryMetaDataAsStringBySchema(const std::string& sRelationshipSchema)
{
	auto pToolpathEntity = m_pToolpathHandler->findToolpathEntity(m_sStorageUUID, false);
	if (pToolpathEntity == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_TOOLPATHNOTLOADED);

	return pToolpathEntity->getBinaryMetaDataAsStringBySchema(sRelationshipSchema);

}



