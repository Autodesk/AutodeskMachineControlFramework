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

#include "amc_api_handler_upload.hpp"
#include "amc_api_jsonrequest.hpp"

#include "libmc_interfaceexception.hpp"
#include "libmc_exceptiontypes.hpp"
#include "libmcdata_dynamic.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_parametergroup.hpp"

#include "common_utils.hpp"

#include <vector>
#include <memory>
#include <string>
#include <iostream>

#include "amc_toolpathentity.hpp"
#include "amc_toolpathhandler.hpp"

using namespace AMC;

CAPIHandler_Upload::CAPIHandler_Upload(PSystemState pSystemState)
	: CAPIHandler(pSystemState->getClientHash()), m_pSystemState(pSystemState)
{
	if (pSystemState.get() == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	m_StreamUploadFields.push_back(CAPIFieldDetails(AMC_API_KEY_UPLOAD_DATASIZE, false, true));
	m_StreamUploadFields.push_back(CAPIFieldDetails(AMC_API_KEY_UPLOAD_DATAOFFSET, false, false));
	m_StreamUploadFields.push_back(CAPIFieldDetails(AMC_API_KEY_UPLOAD_DATA, true, true));
}

CAPIHandler_Upload::~CAPIHandler_Upload()
{
	
}
				
std::string CAPIHandler_Upload::getBaseURI () 
{
	return "api/upload";
}

APIHandler_UploadType CAPIHandler_Upload::parseRequest(const std::string& sURI, const eAPIRequestType requestType, std::string& uploadUUID)
{
	// Leave away base URI
	auto sParameterString = AMCCommon::CUtils::toLowerString (sURI.substr(10));
	uploadUUID = "";
	if (requestType == eAPIRequestType::rtPut) {
		if ((sParameterString.substr(0, 1) == "/") && (sParameterString.length() == 37)) {
			uploadUUID = AMCCommon::CUtils::normalizeUUIDString(sParameterString.substr(1));
			return APIHandler_UploadType::utStreamUpload;
		}
	}


	if (requestType == eAPIRequestType::rtPost) {
		if ((sParameterString == "") || (sParameterString == "/")) {
			return APIHandler_UploadType::utInitUpload;
		}
		else {

			if (sParameterString == "/finish") {
				// This is the legacy finish upload endpoint, might be deprecated in the future
				return APIHandler_UploadType::utFinishUpload;
			}

			if (sParameterString == "/cancel") {
				// Discards an upload that has been started and not finished; the stream is named in the body.
				return APIHandler_UploadType::utCancelUpload;
			}


			if ((sParameterString.substr(0, 1) == "/") && (sParameterString.length() == 44)) {
				std::string sAdditionalPath = sParameterString.substr(37, 7);

				if (sAdditionalPath == "/finish") {
					// this is the /{uploaduuid}/finish endpoint, which replaces /finish
					uploadUUID = AMCCommon::CUtils::normalizeUUIDString(sParameterString.substr(1, 36));
					return APIHandler_UploadType::utFinishUpload;
				}
			}


			if ((sParameterString.substr(0,1) == "/") && (sParameterString.length() == 37)) {
				uploadUUID = AMCCommon::CUtils::normalizeUUIDString(sParameterString.substr(1));
				return APIHandler_UploadType::utStreamUpload;
			}
		}
	
	}

	return APIHandler_UploadType::utUnknown;
}


bool CAPIHandler_Upload::expectsRawBody(const std::string& sURI, const eAPIRequestType requestType)
{
	std::string uploadUUID;

	switch (parseRequest(sURI, requestType, uploadUUID)) {
		case APIHandler_UploadType::utInitUpload:
		case APIHandler_UploadType::utFinishUpload:
		case APIHandler_UploadType::utCancelUpload:
			return true;

		default:
			return false;
	}
}


uint32_t CAPIHandler_Upload::getFormDataFieldCount(const std::string& sURI, const eAPIRequestType requestType)
{
	std::string uploadUUID;
	auto uploadType = parseRequest(sURI, requestType, uploadUUID);

	switch (uploadType) {
		case APIHandler_UploadType::utStreamUpload: return (uint32_t) m_StreamUploadFields.size();
		default: return 0;
	}
	
}

CAPIFieldDetails CAPIHandler_Upload::getFormDataFieldDetails(const std::string& sURI, const eAPIRequestType requestType, const uint32_t nFieldIndex)
{
	std::string uploadUUID;
	auto uploadType = parseRequest(sURI, requestType, uploadUUID);

	switch (uploadType) {
	case APIHandler_UploadType::utStreamUpload:
		if (nFieldIndex >= m_StreamUploadFields.size ())
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDINDEX);

		return m_StreamUploadFields [nFieldIndex];

	default: 
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDINDEX);
	}

	
}


void CAPIHandler_Upload::handleInitUploadRequest(CJSONWriter& writer, const uint8_t* pBodyData, const size_t nBodyDataSize, PAPIAuth pAuth)
{
	if (pBodyData == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
	if (pAuth.get () == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto sUUID = AMCCommon::CUtils::createUUID();

	auto pDataModel = m_pSystemState->getDataModelInstance();
	auto pStorage = pDataModel->CreateStorage();
	auto pGlobalChrono = m_pSystemState->globalChrono();

	CAPIJSONRequest jsonRequest(pBodyData, nBodyDataSize);

	auto sContext = jsonRequest.getNameString(AMC_API_KEY_UPLOAD_CONTEXT, LIBMC_ERROR_INVALIDCONTEXTUUID);
	auto sName = jsonRequest.getRawString(AMC_API_KEY_UPLOAD_NAME, LIBMC_ERROR_INVALIDUPLOADNAME);
	auto sMimeType = jsonRequest.getNameString(AMC_API_KEY_UPLOAD_MIMETYPE, LIBMC_ERROR_INVALIDMIMETYPE);
	auto nSize = jsonRequest.getUint64(AMC_API_KEY_UPLOAD_SIZE, 1, pStorage->GetMaxStreamSize(), LIBMC_ERROR_INVALIDSTREAMSIZE);

	if (sContext == "machineconfigurationasset") {
		// The declaration of the target parameter decides which files are accepted, not the global content type list.
		if (!pAuth->userIsAuthorized())
			throw ELibMCInterfaceException(LIBMC_ERROR_SESSIONNOTAUTHORIZED);

		auto sSchema = jsonRequest.getNameString(AMC_API_KEY_UPLOAD_SCHEMA, LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD);
		auto sPath = jsonRequest.getNameString(AMC_API_KEY_UPLOAD_PATH, LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD);
		if (sMimeType.empty())
			sMimeType = "application/octet-stream";

		checkMachineConfigurationAssetUpload(findMappedAssetDefinition(sSchema, sPath), sName, sMimeType, nSize);
	}
	else {
		if (!pStorage->ContentTypeIsAccepted(sMimeType))
			throw ELibMCInterfaceException(LIBMC_ERROR_CONTENTTYPENOTACCEPTED);
	}

	pStorage->BeginPartialStream (sUUID, sName, sMimeType, nSize, pAuth->getUserUUID (), pGlobalChrono->getUTCTimeStampInMicrosecondsSince1970 ());

	writer.addString(AMC_API_KEY_UPLOAD_STREAMUUID, sUUID);

}

void CAPIHandler_Upload::handleFinishUploadRequest(CJSONWriter& writer, const uint8_t* pBodyData, const size_t nBodyDataSize, PAPIAuth pAuth)
{
	if (pBodyData == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
	if (pAuth.get() == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto pDataModel = m_pSystemState->getDataModelInstance();
	auto pStorage = pDataModel->CreateStorage();

	CAPIJSONRequest jsonRequest(pBodyData, nBodyDataSize);

	auto sUUID = jsonRequest.getUUID(AMC_API_KEY_UPLOAD_STREAMUUID, LIBMC_ERROR_INVALIDSTREAMUUID);

	if (jsonRequest.hasValue(AMC_API_KEY_UPLOAD_SHA256)) {
		auto sSHA256 = jsonRequest.getSHA256(AMC_API_KEY_UPLOAD_SHA256, LIBMC_ERROR_INVALIDSHA256SUM);
		pStorage->FinishPartialStream(sUUID, sSHA256);
	}
	else if (jsonRequest.hasValue(AMC_API_KEY_UPLOAD_SHA256BLOCK64K)) {
		auto sSHA256Block64k = jsonRequest.getSHA256(AMC_API_KEY_UPLOAD_SHA256BLOCK64K, LIBMC_ERROR_INVALIDSHA256SUM);
		pStorage->FinishPartialStreamBlockwiseSHA256(sUUID, sSHA256Block64k);
	}
	else
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDSHA256SUM);


	auto pStreamObject = pStorage->RetrieveStream (sUUID);
	writer.addString(AMC_API_KEY_UPLOAD_UUID, pStreamObject->GetUUID());
	writer.addString(AMC_API_KEY_UPLOAD_NAME, pStreamObject->GetName());
	writer.addString(AMC_API_KEY_UPLOAD_SHA256, pStreamObject->GetSHA2 ());
	writer.addString(AMC_API_KEY_UPLOAD_MIMETYPE, pStreamObject->GetMIMEType());
	writer.addInteger(AMC_API_KEY_UPLOAD_SIZE, pStreamObject->GetSize());
	writer.addString(AMC_API_KEY_UPLOAD_TIMESTAMP, pStreamObject->GetTimeStamp());

	auto sContext = jsonRequest.getNameString(AMC_API_KEY_UPLOAD_CONTEXT, LIBMC_ERROR_MISSINGUPLOADCONTEXT);

	if (sContext == "build") {
		std::string sBuildUUID = createNewBuild(pStreamObject->GetName (), sUUID, pAuth);
		auto pBuildJobHandler = pDataModel->CreateBuildJobHandler();
		auto pBuildJob = pBuildJobHandler->RetrieveJob(sBuildUUID);
		auto pToolpathHandler = m_pSystemState->toolpathHandler();
		auto pGlobalChrono = m_pSystemState->getGlobalChronoInstance();
		
		pBuildJob->StartValidating();

		std::set<std::string> attachmentRelationsToRead;
		CToolpathEntity toolpathEntity(pDataModel, pStreamObject->GetUUID(), pToolpathHandler->getLib3MFWrapper(), pBuildJob->GetName(), true, attachmentRelationsToRead);

		pBuildJob->FinishValidating(toolpathEntity.getLayerCount());

		pBuildJob->AddJobData(pStreamObject->GetContextIdentifier(), pStreamObject->GetName(), pStreamObject, LibMCData::eCustomDataType::Toolpath, pAuth->getUserUUID (), pGlobalChrono->getUTCTimeStampInMicrosecondsSince1970());

		std::vector<uint8_t> thumbNailBuffer;
		std::string thumbNailMimeType;
		if (toolpathEntity.readThumbnail(thumbNailBuffer, thumbNailMimeType)) {
			std::string sThumbnailUUID = AMCCommon::CUtils::createUUID();
			pStorage->StoreNewStream(sThumbnailUUID, "thumbnail", thumbNailMimeType, thumbNailBuffer, pAuth->getUserUUID(), pGlobalChrono->getUTCTimeStampInMicrosecondsSince1970());
			auto pThumbnailStream = pStorage->RetrieveStream (sThumbnailUUID);

			pBuildJob->AddJobData("thumbnail", "thumbnail", pThumbnailStream, LibMCData::eCustomDataType::Thumbnail, pAuth->getUserUUID(), pGlobalChrono->getUTCTimeStampInMicrosecondsSince1970());

			pBuildJob->SetThumbnailStreamUUID(sThumbnailUUID);
		}


		writer.addString(AMC_API_KEY_UPLOAD_CONTEXTUUID, sBuildUUID);
	}
	else if ((sContext == "image") || (sContext == "file")) {
		// The stream itself is the result: the UI event of the upload item receives its UUID.
		writer.addString(AMC_API_KEY_UPLOAD_CONTEXTUUID, sUUID);

		// Nothing but that UI event refers to an uploaded file. The log entry allows to find a file whose
		// event never arrived (the browser was closed in between).
		if (sContext == "file")
			m_pSystemState->logger()->logMessage("File upload finished: " + pStreamObject->GetName() + " (" + std::to_string(pStreamObject->GetSize()) + " bytes) stored as stream " + pStreamObject->GetUUID(), LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
	}
	else if (sContext == "machineconfigurationasset") {
		importMachineConfigurationAsset(writer, jsonRequest, pStreamObject, pAuth);
	}
	else {
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDUPLOADCONTEXT);
	}



}

PAssetDefinition CAPIHandler_Upload::findMappedAssetDefinition(const std::string& sSchema, const std::string& sPath)
{
	auto pStateMachineData = m_pSystemState->getStateMachineData();

	PParameterGroup pGroup;
	std::string sParameterName;
	if (!pStateMachineData->findConfigurationMappedParameter(sSchema, sPath, pGroup, sParameterName))
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD, "no parameter is mapped to " + sSchema + "/" + sPath);

	auto pAssetDefinition = pGroup->getAssetDefinitionByName(sParameterName);
	if (pAssetDefinition.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD, "the parameter mapped to " + sSchema + "/" + sPath + " is not an asset");

	return pAssetDefinition;
}

void CAPIHandler_Upload::checkMachineConfigurationAssetUpload(PAssetDefinition pAssetDefinition, const std::string& sFileName, const std::string& sMimeType, uint64_t nSize)
{
	LibMCAssertNotNull(pAssetDefinition.get());

	if (sFileName.empty() || (sFileName.length() > 256) || (sFileName.find_first_of("/\\") != std::string::npos) || !AMCCommon::CUtils::UTF8StringIsValid(sFileName))
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD, "invalid file name");

	if (!pAssetDefinition->fileNameIsAccepted(sFileName, sMimeType))
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD, "file type is not accepted, allowed: " + pAssetDefinition->getAccept());

	if ((nSize == 0) || (nSize > pAssetDefinition->getMaxSize()))
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD, "file size " + std::to_string(nSize) + " exceeds the limit of " + std::to_string(pAssetDefinition->getMaxSize()) + " bytes");
}

void CAPIHandler_Upload::importMachineConfigurationAsset(CJSONWriter& writer, const CAPIJSONRequest& jsonRequest, LibMCData::PStorageStream pStreamObject, PAPIAuth pAuth)
{
	if (!pAuth->userIsAuthorized())
		throw ELibMCInterfaceException(LIBMC_ERROR_SESSIONNOTAUTHORIZED);

	auto sSchema = jsonRequest.getNameString(AMC_API_KEY_UPLOAD_SCHEMA, LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD);
	auto sPath = jsonRequest.getNameString(AMC_API_KEY_UPLOAD_PATH, LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD);

	auto pAssetDefinition = findMappedAssetDefinition(sSchema, sPath);
	std::string sFileName = pStreamObject->GetName();
	std::string sMimeType = pStreamObject->GetMIMEType();
	uint64_t nSize = pStreamObject->GetSize();
	checkMachineConfigurationAssetUpload(pAssetDefinition, sFileName, sMimeType, nSize);

	auto pDataModel = m_pSystemState->getDataModelInstance();
	auto pDataType = pDataModel->FindConfigurationTypeBySchema(sSchema);
	if (pDataType.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD, "machine configuration type is not registered: " + sSchema);

	std::vector<uint8_t> buffer;
	pStreamObject->GetContent(buffer);
	if (buffer.size() != nSize)
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDMACHINECONFIGURATIONASSETUPLOAD, "uploaded stream size mismatch");

	std::string sSHA256 = AMCCommon::CUtils::calculateSHA256FromData(buffer.data(), buffer.size());
	std::string sAssetClass = pAssetDefinition->getAssetClass();

	bool bDeduplicated = false;
	auto pAsset = pDataType->FindAssetBySHA256(sSHA256);
	if (pAsset.get() != nullptr) {
		if (pAsset->GetAssetClass() != sAssetClass)
			throw ELibMCCustomException(LIBMC_ERROR_MACHINECONFIGURATIONASSETMISMATCH, "identical content is already registered with asset class " + pAsset->GetAssetClass());
		bDeduplicated = true;
	}
	else {
		pAsset = pDataType->CreateAsset(pStreamObject->GetUUID(), sSHA256, sAssetClass, sFileName, sMimeType, nSize, "", "upload", pAuth->getUserUUID());
	}

	writer.addString(AMC_API_KEY_UPLOAD_CONTEXTUUID, pAsset->GetUUID());
	writer.addString(AMC_API_KEY_UPLOAD_ASSETUUID, pAsset->GetUUID());
	writer.addString(AMC_API_KEY_UPLOAD_ASSETCLASS, pAsset->GetAssetClass());
	writer.addString(AMC_API_KEY_UPLOAD_FILENAME, pAsset->GetFileName());
	writer.addBoolean(AMC_API_KEY_UPLOAD_DEDUPLICATED, bDeduplicated);
}

void CAPIHandler_Upload::handleCancelUploadRequest(CJSONWriter& writer, const uint8_t* pBodyData, const size_t nBodyDataSize, PAPIAuth pAuth)
{
	if (pBodyData == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
	if (pAuth.get() == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto pDataModel = m_pSystemState->getDataModelInstance();
	auto pStorage = pDataModel->CreateStorage();

	CAPIJSONRequest jsonRequest(pBodyData, nBodyDataSize);
	auto sUUID = jsonRequest.getUUID(AMC_API_KEY_UPLOAD_STREAMUUID, LIBMC_ERROR_INVALIDSTREAMUUID);

	writer.addString(AMC_API_KEY_UPLOAD_STREAMUUID, sUUID);

	try {
		// Only the user that started the upload cancels it.
		pStorage->DiscardPartialStream(sUUID, pAuth->getUserUUID());

		writer.addBoolean(AMC_API_KEY_UPLOAD_CANCELLED, true);
		writer.addBoolean(AMC_API_KEY_UPLOAD_FINISHED, false);
	}
	catch (const LibMCData::ELibMCDataException& E) {
		// The cancel lost the race against the last chunk: the upload is finished (or is being finished)
		// and stays. The client is told so and goes on as if it had not cancelled. Every other failure is
		// an error of the request.
		if (E.getErrorCode() != LIBMCDATA_ERROR_PARTIALSTREAMALREADYFINISHED)
			throw;

		writer.addBoolean(AMC_API_KEY_UPLOAD_CANCELLED, false);
		writer.addBoolean(AMC_API_KEY_UPLOAD_FINISHED, true);
	}
}

void CAPIHandler_Upload::handleStreamUploadRequest(CJSONWriter& writer, CAPIFormFields & pFormFields, const std::string& sStreamUUID, PAPIAuth pAuth)
{
	if (pAuth.get() == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
	
	auto pData = pFormFields.getDataField(AMC_API_KEY_UPLOAD_DATA);
	uint64_t nSize = pFormFields.getUint64Field(AMC_API_KEY_UPLOAD_DATASIZE);
	uint64_t nOffset = 0;
	if (pFormFields.hasStringField (AMC_API_KEY_UPLOAD_DATAOFFSET))
		nOffset = pFormFields.getUint64Field(AMC_API_KEY_UPLOAD_DATAOFFSET);

	if (nSize != (uint64_t)pData->size())
		throw ELibMCInterfaceException(LIBMC_ERROR_UPLOADSIZEMISMATCH);

	auto pDataModel = m_pSystemState->getDataModelInstance();
	auto pStorage = pDataModel->CreateStorage();
	pStorage->StorePartialStream(sStreamUUID, nOffset, *pData);

}


		
PAPIResponse CAPIHandler_Upload::handleRequest(const std::string& sURI, const eAPIRequestType requestType, CAPIFormFields & pFormFields, const uint8_t* pBodyData, const size_t nBodyDataSize, PAPIAuth pAuth)
{


	if ((requestType == eAPIRequestType::rtPost) || (requestType == eAPIRequestType::rtPut)) {

		std::string sUploadUUID;
		auto uploadType = parseRequest(sURI, requestType, sUploadUUID);

		CJSONWriter writer;
		writeJSONHeader(writer, AMC_API_PROTOCOL_UPLOAD);

		switch (uploadType) {
			case APIHandler_UploadType::utInitUpload:
				handleInitUploadRequest (writer, pBodyData, nBodyDataSize, pAuth);
				break;

			case APIHandler_UploadType::utFinishUpload:
				handleFinishUploadRequest(writer, pBodyData, nBodyDataSize, pAuth);
				break;

			case APIHandler_UploadType::utStreamUpload:
				handleStreamUploadRequest(writer, pFormFields, sUploadUUID, pAuth);
				break;

			case APIHandler_UploadType::utCancelUpload:
				handleCancelUploadRequest(writer, pBodyData, nBodyDataSize, pAuth);
				break;

			default:
				throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		}

		return std::make_shared<CAPIStringResponse>(AMC_API_HTTP_SUCCESS, AMC_API_CONTENTTYPE, writer.saveToString());
	}


	return nullptr;
}


std::string CAPIHandler_Upload::createNewBuild(const std::string& sName, const std::string& sStorageStreamUUID, PAPIAuth pAuth)
{
	if (pAuth.get() == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
	std::string sBuildUUID = AMCCommon::CUtils::createUUID();

	auto pGlobalChrono = m_pSystemState->globalChrono();
	auto pDataModel = m_pSystemState->getDataModelInstance();
	auto pBuildJobHandler = pDataModel->CreateBuildJobHandler();
	pBuildJobHandler->CreateJob(sBuildUUID, sName, pAuth->getUserUUID(), sStorageStreamUUID, pGlobalChrono->getUTCTimeStampInMicrosecondsSince1970 ());

	return sBuildUUID;
}

		

