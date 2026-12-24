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

#include "libmcenv_machineconfigurationasset.hpp"
#include "libmcenv_interfaceexception.hpp"

// Include custom headers here.
#include "libmcenv_workingdirectory.hpp"
#include "common_utils.hpp"

using namespace LibMCEnv::Impl;

/*************************************************************************************************************************
 Class definition of CMachineConfigurationAsset 
**************************************************************************************************************************/

CMachineConfigurationAsset::CMachineConfigurationAsset(LibMCData::PMachineConfigurationAsset pDataAsset, LibMCData::PDataModel pDataModel)
	: m_pDataAsset(pDataAsset), m_pDataModel(pDataModel)
{
	if (pDataAsset.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
}

CMachineConfigurationAsset::~CMachineConfigurationAsset()
{
}

LibMCData::PMachineConfigurationAsset CMachineConfigurationAsset::getDataAsset()
{
	return m_pDataAsset;
}

void CMachineConfigurationAsset::readVerifiedContent(LibMCData::PMachineConfigurationAsset pDataAsset, LibMCData::PDataModel pDataModel, std::vector<uint8_t>& buffer)
{
	if ((pDataAsset.get() == nullptr) || (pDataModel.get() == nullptr))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "machine configuration asset content is not available in this environment");

	auto pStorage = pDataModel->CreateStorage();
	auto pStream = pStorage->RetrieveStream(pDataAsset->GetStreamUUID());
	pStream->GetContent(buffer);

	std::string sSHA256 = AMCCommon::CUtils::calculateSHA256FromData(buffer.data(), buffer.size());
	if ((sSHA256 != AMCCommon::CUtils::normalizeSHA256String(pDataAsset->GetSHA256())) || (buffer.size() != pDataAsset->GetSize()))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETCHECKSUMMISMATCH, "asset " + pDataAsset->GetUUID() + " (" + pDataAsset->GetFileName() + ")");
}

std::string CMachineConfigurationAsset::GetUUID()
{
	return m_pDataAsset->GetUUID();
}

std::string CMachineConfigurationAsset::GetTypeUUID()
{
	return m_pDataAsset->GetTypeUUID();
}

std::string CMachineConfigurationAsset::GetAssetClass()
{
	return m_pDataAsset->GetAssetClass();
}

std::string CMachineConfigurationAsset::GetFileName()
{
	return m_pDataAsset->GetFileName();
}

std::string CMachineConfigurationAsset::GetMimeType()
{
	return m_pDataAsset->GetMimeType();
}

LibMCEnv_uint64 CMachineConfigurationAsset::GetSize()
{
	return m_pDataAsset->GetSize();
}

std::string CMachineConfigurationAsset::GetSHA256()
{
	return m_pDataAsset->GetSHA256();
}

std::string CMachineConfigurationAsset::GetOrigin()
{
	return m_pDataAsset->GetOrigin();
}

std::string CMachineConfigurationAsset::GetUserUUID()
{
	return m_pDataAsset->GetUserUUID();
}

std::string CMachineConfigurationAsset::GetTimestamp()
{
	return m_pDataAsset->GetTimestamp();
}

std::string CMachineConfigurationAsset::GetDescription()
{
	return m_pDataAsset->GetDescription();
}

std::string CMachineConfigurationAsset::GetStreamUUID()
{
	return m_pDataAsset->GetStreamUUID();
}

void CMachineConfigurationAsset::ReadData(LibMCEnv_uint64 nBufferBufferSize, LibMCEnv_uint64* pBufferNeededCount, LibMCEnv_uint8 * pBufferBuffer)
{
	LibMCEnv_uint64 nSize = m_pDataAsset->GetSize();
	if (pBufferNeededCount != nullptr)
		*pBufferNeededCount = nSize;

	if (pBufferBuffer != nullptr) {
		if (nBufferBufferSize < nSize)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_BUFFERTOOSMALL);

		std::vector<uint8_t> buffer;
		readVerifiedContent(m_pDataAsset, m_pDataModel, buffer);
		for (size_t nIndex = 0; nIndex < buffer.size(); nIndex++)
			pBufferBuffer[nIndex] = buffer[nIndex];
	}
}

IWorkingFile * CMachineConfigurationAsset::WriteToWorkingDirectory(IWorkingDirectory* pWorkingDirectory, const std::string & sFileName)
{
	if (pWorkingDirectory == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

	std::vector<uint8_t> buffer;
	readVerifiedContent(m_pDataAsset, m_pDataModel, buffer);

	std::string sTargetName = sFileName.empty() ? m_pDataAsset->GetFileName() : sFileName;
	return pWorkingDirectory->StoreCustomData(sTargetName, buffer.size(), buffer.data());
}
