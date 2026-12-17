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

#include "amc_api_handler_configurations.hpp"
#include "amc_logger.hpp"
#include "libmc_interfaceexception.hpp"
#include "libmc_exceptiontypes.hpp"
#include "libmcdata_dynamic.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_parametergroup.hpp"
#include "amc_scalarfunction.hpp"
#include "amc_xmldocument.hpp"
#include "amc_xmldocumentnode.hpp"
#include "amc_xmldocumentattribute.hpp"
#include "common_utils.hpp"

#include <vector>
#include <memory>
#include <string>
#include <map>

using namespace AMC;

CAPIHandler_Configurations::CAPIHandler_Configurations(PSystemState pSystemState)
	: CAPIHandler(pSystemState->getClientHash()), m_pSystemState(pSystemState)
{
	if (pSystemState.get() == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
}

CAPIHandler_Configurations::~CAPIHandler_Configurations()
{
}

std::string CAPIHandler_Configurations::getBaseURI()
{
	return "api/configurations";
}

void CAPIHandler_Configurations::handleListConfigurationsRequest(CJSONWriter& writer, const std::string& sSchema)
{
	auto pDataModel = m_pSystemState->getDataModelInstance();

	CJSONWriterArray configArray(writer);

	if (!sSchema.empty()) {
		auto pConfigurationType = pDataModel->FindConfigurationTypeBySchema(sSchema);

		if (pConfigurationType.get() != nullptr) {
			auto pVersionIterator = pConfigurationType->ListAllConfigurationVersions();
			uint32_t nRuntimeSchemaVersion = m_pSystemState->getStateMachineData()->getConfigurationRegistry()->getRuntimeSchemaVersion(sSchema);

			std::string sActiveUUID;
			if (nRuntimeSchemaVersion != 0) {
				sActiveUUID = pConfigurationType->GetBranchHeadUUID(nRuntimeSchemaVersion);
			}
			else {
				auto pActiveVersion = pConfigurationType->GetActiveConfigurationVersion();
				if (pActiveVersion.get() != nullptr)
					sActiveUUID = pActiveVersion->GetVersionUUID();
			}

			std::vector<LibMCData_uint32> branchSchemaVersions;
			pConfigurationType->ListBranchSchemaVersions(branchSchemaVersions);
			std::map<std::string, uint32_t> branchHeads;
			CJSONWriterArray branchArray(writer);
			for (auto nBranchSchemaVersion : branchSchemaVersions) {
				std::string sHeadUUID = pConfigurationType->GetBranchHeadUUID(nBranchSchemaVersion);
				branchHeads.insert(std::make_pair(sHeadUUID, nBranchSchemaVersion));

				CJSONWriterObject branchObject(writer);
				branchObject.addInteger("schemaversion", nBranchSchemaVersion);
				branchObject.addString("headuuid", sHeadUUID);
				branchArray.addObject(branchObject);
			}
			writer.addArray("branches", branchArray);
			writer.addInteger("runtimeschemaversion", nRuntimeSchemaVersion);

			// Resolve author user UUIDs to their (login) names for display. Unknown or
			// system-created versions (empty/zero UUID) are reported as "system".
			auto pLoginHandler = pDataModel->CreateLoginHandler();

			// Cache resolved user names per UUID: a configuration type can have many
			// versions authored by the same few users, so this avoids a login-handler
			// lookup (and DB round-trip) for every single version.
			std::map<std::string, std::string> userNameCache;

			while (pVersionIterator->MoveNext()) {
				auto pVersion = pVersionIterator->GetCurrent();

				std::string sUserName = resolveUserName(pLoginHandler, pVersion->GetUserUUID(), userNameCache);

				// Versions created before names were introduced have no name.
				std::string sVersionName = pVersion->GetName();
				if (sVersionName.empty())
					sVersionName = "Version " + std::to_string(pVersion->GetNumericVersion());

				CJSONWriterObject entryObject(writer);
				entryObject.addBool("configurationactive", pVersion->GetVersionUUID() == sActiveUUID);
				entryObject.addInteger("configurationversion", pVersion->GetNumericVersion());
				entryObject.addString("configurationname", sVersionName);
				entryObject.addString("username", sUserName);
				entryObject.addString("configurationuuid", pVersion->GetVersionUUID());
				entryObject.addString("configurationtimestamp", pVersion->GetTimestamp());
				entryObject.addInteger("schemaversion", pVersion->GetSchemaVersion());
				entryObject.addString("parentuuid", pVersion->GetParentUUID());
				entryObject.addString("restoredfromuuid", pVersion->GetRestoredFromUUID());
				entryObject.addString("elevatedfromuuid", pVersion->GetElevatedFromUUID());
				entryObject.addBool("branchhead", branchHeads.find(pVersion->GetVersionUUID()) != branchHeads.end());

				configArray.addObject(entryObject);
			}
		}
	}

	writer.addArray("configurations", configArray);
}

std::string CAPIHandler_Configurations::resolveUserName(LibMCData::PLoginHandler pLoginHandler, const std::string& sUserUUID, std::map<std::string, std::string>& userNameCache)
{
	if (sUserUUID.empty() || (sUserUUID == "00000000-0000-0000-0000-000000000000"))
		return "system";

	auto iCacheEntry = userNameCache.find(sUserUUID);
	if (iCacheEntry != userNameCache.end())
		return iCacheEntry->second;

	std::string sUserName;
	try {
		sUserName = pLoginHandler->GetUsernameByUUID(sUserUUID);
	}
	catch (...) {
		// User could not be resolved (e.g. deleted/inactive) - fall back to
		// the raw UUID and log it so the mismatch is visible on the console.
		sUserName = sUserUUID;
		auto pLogger = m_pSystemState->logger();
		if (pLogger != nullptr)
			pLogger->logMessage("could not resolve configuration author to a username, falling back to UUID: " + sUserUUID, "api", AMC::eLogLevel::Warning);
	}
	userNameCache.insert(std::make_pair(sUserUUID, sUserName));
	return sUserName;
}

void CAPIHandler_Configurations::handleListAssetsRequest(CJSONWriter& writer, const std::string& sSchema, const std::string& sPath)
{
	PParameterGroup pGroup;
	std::string sParameterName;
	if (!m_pSystemState->getStateMachineData()->findConfigurationMappedParameter(sSchema, sPath, pGroup, sParameterName))
		throw ELibMCCustomException(LIBMC_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, "no parameter is mapped to " + sSchema + "/" + sPath);

	auto pAssetDefinition = pGroup->getAssetDefinitionByName(sParameterName);
	if (pAssetDefinition.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_PARAMETERISNOTANASSET, "the parameter mapped to " + sSchema + "/" + sPath + " is not an asset");

	writer.addString("schema", sSchema);
	writer.addString("path", sPath);
	writer.addString("assetclass", pAssetDefinition->getAssetClass());
	writer.addString("accept", pAssetDefinition->getAccept());
	writer.addInteger("maxsize", pAssetDefinition->getMaxSize());
	writer.addString("defaultresource", pAssetDefinition->getDefaultResource());

	CJSONWriterArray assetArray(writer);

	auto pDataModel = m_pSystemState->getDataModelInstance();
	auto pConfigurationType = pDataModel->FindConfigurationTypeBySchema(sSchema);
	if (pConfigurationType.get() != nullptr) {
		auto pActiveVersion = pConfigurationType->GetActiveConfigurationVersion();
		std::string sActiveUUID;
		if (pActiveVersion.get() != nullptr)
			sActiveUUID = pActiveVersion->GetVersionUUID();

		auto pLoginHandler = pDataModel->CreateLoginHandler();
		std::map<std::string, std::string> userNameCache;

		auto pAssetIterator = pConfigurationType->ListAssets(pAssetDefinition->getAssetClass());
		while (pAssetIterator->MoveNext()) {
			auto pAsset = pAssetIterator->GetCurrent();

			CJSONWriterObject assetObject(writer);
			assetObject.addString("uuid", pAsset->GetUUID());
			assetObject.addString("filename", pAsset->GetFileName());
			assetObject.addString("mimetype", pAsset->GetMimeType());
			assetObject.addInteger("size", pAsset->GetSize());
			assetObject.addString("sha256", pAsset->GetSHA256());
			assetObject.addString("origin", pAsset->GetOrigin());
			assetObject.addString("username", resolveUserName(pLoginHandler, pAsset->GetUserUUID(), userNameCache));
			assetObject.addString("timestamp", pAsset->GetTimestamp());

			bool bUsedByActiveVersion = false;
			CJSONWriterArray versionArray(writer);
			auto pVersionIterator = pConfigurationType->ListVersionsReferencingAsset(pAsset->GetUUID());
			while (pVersionIterator->MoveNext()) {
				auto pVersion = pVersionIterator->GetCurrent();
				bool bIsActive = (pVersion->GetVersionUUID() == sActiveUUID);
				bUsedByActiveVersion = bUsedByActiveVersion || bIsActive;

				CJSONWriterObject versionObject(writer);
				versionObject.addString("uuid", pVersion->GetVersionUUID());
				versionObject.addInteger("version", pVersion->GetNumericVersion());
				versionObject.addString("name", pVersion->GetName());
				versionObject.addBool("active", bIsActive);
				versionArray.addObject(versionObject);
			}
			assetObject.addArray("versions", versionArray);
			assetObject.addBool("active", bUsedByActiveVersion);

			assetArray.addObject(assetObject);
		}
	}

	writer.addArray("assets", assetArray);
}

namespace {

	// Returns the scalar function points stored at sPath, or false if the version has no valid scalar function there.
	bool readScalarFunctionAtPath(const std::string& sXMLString, const std::string& sPath, std::vector<sScalarFunctionPoint>& points)
	{
		points.clear();
		try {
			auto pDocument = std::make_shared<CXMLDocumentInstance>();
			pDocument->parseXMLString(sXMLString);
			auto pNameSpace = pDocument->GetDefaultNamespace();

			auto pNode = pDocument->GetRootNode();
			size_t nStart = 0;
			while (nStart <= sPath.length()) {
				auto nSeparator = sPath.find('/', nStart);
				std::string sSegment = (nSeparator == std::string::npos) ? sPath.substr(nStart) : sPath.substr(nStart, nSeparator - nStart);
				pNode = pNode->FindChild(pNameSpace.get(), sSegment, false);
				if (pNode.get() == nullptr)
					return false;
				if (nSeparator == std::string::npos)
					break;
				nStart = nSeparator + 1;
			}

			for (auto pChild : pNode->getChildren()) {
				if ((pChild->GetNameSpace().get() != pNameSpace.get()) || (pChild->GetName() != "Point"))
					continue;
				if (points.size() >= AMC_SCALARFUNCTION_MAXPOINTS)
					return false;

				sScalarFunctionPoint point;
				point.m_dX = AMCCommon::CUtils::stringToDouble(pChild->FindAttribute(pNameSpace.get(), "x", true)->getValue());
				point.m_dY = AMCCommon::CUtils::stringToDouble(pChild->FindAttribute(pNameSpace.get(), "y", true)->getValue());
				points.push_back(point);
			}

			CScalarFunction::validateBasicRules(points);
			return true;
		}
		catch (std::exception&) {
			return false;
		}
	}

}

void CAPIHandler_Configurations::handleScalarFunctionHistoryRequest(CJSONWriter& writer, const std::string& sSchema, const std::string& sPath)
{
	PParameterGroup pGroup;
	std::string sParameterName;
	if (!m_pSystemState->getStateMachineData()->findConfigurationMappedParameter(sSchema, sPath, pGroup, sParameterName))
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, "no parameter is mapped to " + sSchema + "/" + sPath);
	if (pGroup->getScalarFunctionDefinitionByName(sParameterName).get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_PARAMETERISNOTASCALARFUNCTION, "the parameter mapped to " + sSchema + "/" + sPath + " is not a scalar function");

	writer.addString("schema", sSchema);
	writer.addString("path", sPath);

	CJSONWriterArray versionArray(writer);

	auto pDataModel = m_pSystemState->getDataModelInstance();
	auto pConfigurationType = pDataModel->FindConfigurationTypeBySchema(sSchema);
	if (pConfigurationType.get() != nullptr) {
		auto pActiveVersion = pConfigurationType->GetActiveConfigurationVersion();
		std::string sActiveUUID = (pActiveVersion.get() != nullptr) ? pActiveVersion->GetVersionUUID() : "";

		auto pVersionIterator = pConfigurationType->ListAllConfigurationVersions();
		while (pVersionIterator->MoveNext()) {
			auto pVersion = pVersionIterator->GetCurrent();

			std::vector<sScalarFunctionPoint> points;
			if (!readScalarFunctionAtPath(pVersion->GetConfigurationXMLString(), sPath, points))
				continue;

			std::string sVersionName = pVersion->GetName();
			if (sVersionName.empty())
				sVersionName = "Version " + std::to_string(pVersion->GetNumericVersion());

			CJSONWriterObject versionObject(writer);
			versionObject.addString("uuid", pVersion->GetVersionUUID());
			versionObject.addInteger("version", pVersion->GetNumericVersion());
			versionObject.addString("name", sVersionName);
			versionObject.addString("timestamp", pVersion->GetTimestamp());
			versionObject.addBool("active", pVersion->GetVersionUUID() == sActiveUUID);
			versionObject.addRawJSON("points", CScalarFunction::pointsToJSON(points));
			versionArray.addObject(versionObject);
		}
	}

	writer.addArray("versions", versionArray);
}

void CAPIHandler_Configurations::handleAssetDownloadRequest(CJSONWriter& writer, const std::string& sSchema, const std::string& sAssetUUID, PAPIAuth pAuth)
{
	if (!pAuth->userIsAuthorized())
		throw ELibMCInterfaceException(LIBMC_ERROR_SESSIONNOTAUTHORIZED);

	auto pDataModel = m_pSystemState->getDataModelInstance();
	auto pConfigurationType = pDataModel->FindConfigurationTypeBySchema(sSchema);
	if (pConfigurationType.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, "machine configuration type is not registered: " + sSchema);

	auto pAsset = pConfigurationType->FindAssetByUUID(sAssetUUID);
	if (pAsset.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, sAssetUUID);

	std::string sFileName = pAsset->GetFileName();
	if (!AMCCommon::CUtils::stringIsValidFileName(sFileName))
		sFileName = "asset.bin";

	std::string sTicketUUID = pAuth->createStreamDownloadTicket(pAsset->GetStreamUUID(), sFileName);
	auto pStorage = pDataModel->CreateStorage();
	pStorage->CreateDownloadTicket(sTicketUUID, pAsset->GetStreamUUID(), sFileName, pAuth->getSessionUUID(), pAuth->getUserUUID(), m_pSystemState->globalChrono()->getUTCTimeStampInMicrosecondsSince1970());

	writer.addString("downloadticket", sTicketUUID);
	writer.addString("filename", sFileName);
}

PAPIResponse CAPIHandler_Configurations::handleRequest(const std::string& sURI, const eAPIRequestType requestType, CAPIFormFields& pFormFields, const uint8_t* pBodyData, const size_t nBodyDataSize, PAPIAuth pAuth)
{
	if (pAuth.get() == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	if (requestType == eAPIRequestType::rtGet) {
		std::string sSubPath = AMCCommon::CUtils::toLowerString(sURI);
		auto nBaseStart = sSubPath.find(getBaseURI());
		if (nBaseStart == std::string::npos)
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
		sSubPath = sSubPath.substr(nBaseStart + getBaseURI().length());
		auto nQueryStart = sSubPath.find('?');
		if (nQueryStart != std::string::npos)
			sSubPath = sSubPath.substr(0, nQueryStart);
		if ((sSubPath.length() > 0) && (sSubPath.back() == '/'))
			sSubPath.pop_back();

		// Accept optional schema query parameter
		std::string sSchema = pFormFields.getRequestParameter("schema", false);

		CJSONWriter writer;
		writeJSONHeader(writer, AMC_API_PROTOCOL_STATUS);

		if (sSubPath.empty()) {
			handleListConfigurationsRequest(writer, sSchema);
		}
		else if (sSubPath == "/assets") {
			std::string sPath = pFormFields.getRequestParameter("path", true);
			handleListAssetsRequest(writer, sSchema, sPath);
		}
		else if (sSubPath == "/scalarfunction") {
			std::string sPath = pFormFields.getRequestParameter("path", true);
			handleScalarFunctionHistoryRequest(writer, sSchema, sPath);
		}
		else if (sSubPath == "/assetdownload") {
			std::string sAssetUUID = pFormFields.getRequestParameter("asset", true);
			if (!AMCCommon::CUtils::stringIsUUIDString(sAssetUUID))
				throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
			handleAssetDownloadRequest(writer, sSchema, AMCCommon::CUtils::normalizeUUIDString(sAssetUUID), pAuth);
		}
		else
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		return std::make_shared<CAPIStringResponse>(AMC_API_HTTP_SUCCESS, AMC_API_CONTENTTYPE, writer.saveToString());
	}

	throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
}
