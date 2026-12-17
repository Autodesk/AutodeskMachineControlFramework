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

#include "amc_api_handler_library.hpp"
#include "amc_logger.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_configurationregistry.hpp"
#include "libmc_interfaceexception.hpp"
#include "libmc_exceptiontypes.hpp"
#include "common_utils.hpp"

#include <vector>

using namespace AMC;

CAPIHandler_Library::CAPIHandler_Library(PSystemState pSystemState)
	: CAPIHandler(pSystemState->getClientHash()), m_pSystemState(pSystemState)
{
	if (pSystemState.get() == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
}

CAPIHandler_Library::~CAPIHandler_Library()
{
}

std::string CAPIHandler_Library::getBaseURI()
{
	return "api/library";
}

LibMCData::PLibraryKind CAPIHandler_Library::findKind(const std::string& sSchemaType)
{
	auto pKind = m_pSystemState->getDataModelInstance()->FindLibraryKindBySchema(sSchemaType);
	if (pKind.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAM, "library kind not found: " + sSchemaType);
	return pKind;
}

LibMCData::PLibraryEntry CAPIHandler_Library::findEntry(LibMCData::PLibraryKind pKind, const std::string& sEntryUUID)
{
	if (!AMCCommon::CUtils::stringIsUUIDString(sEntryUUID))
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto pEntry = pKind->FindEntry(AMCCommon::CUtils::normalizeUUIDString(sEntryUUID));
	if (pEntry.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAM, "library entry not found: " + sEntryUUID);
	return pEntry;
}

std::string CAPIHandler_Library::resolveUserName(LibMCData::PLoginHandler pLoginHandler, const std::string& sUserUUID, std::map<std::string, std::string>& userNameCache)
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
		sUserName = sUserUUID;
	}
	userNameCache.insert(std::make_pair(sUserUUID, sUserName));
	return sUserName;
}

void CAPIHandler_Library::handleListKindsRequest(CJSONWriter& writer)
{
	auto pRegistry = m_pSystemState->getStateMachineData()->getConfigurationRegistry();

	CJSONWriterArray kindArray(writer);
	auto pIterator = m_pSystemState->getDataModelInstance()->ListLibraryKinds();
	while (pIterator->MoveNext()) {
		auto pKind = pIterator->GetCurrent();
		std::string sKey = CConfigurationRegistry::getLibraryKey(pKind->GetSchemaType());

		CJSONWriterObject kindObject(writer);
		kindObject.addString("uuid", pKind->GetUUID());
		kindObject.addString("schematype", pKind->GetSchemaType());
		kindObject.addString("name", pKind->GetName());
		kindObject.addInteger("runtimeschemaversion", pRegistry->getRuntimeSchemaVersion(sKey));
		kindObject.addString("selectedentryuuid", pKind->GetSelectedEntryUUID());

		sLoadedLibraryEntry loadedEntry;
		if (pRegistry->getLoadedEntry(sKey, loadedEntry)) {
			CJSONWriterObject loadedObject(writer);
			loadedObject.addString("entryuuid", loadedEntry.m_sEntryUUID);
			loadedObject.addString("entryname", loadedEntry.m_sEntryName);
			loadedObject.addString("versionuuid", loadedEntry.m_sVersionUUID);
			loadedObject.addString("versionname", loadedEntry.m_sVersionName);
			loadedObject.addInteger("versionnumber", loadedEntry.m_nVersionNumber);
			loadedObject.addInteger("schemaversion", loadedEntry.m_nSchemaVersion);
			loadedObject.addBool("migratedinmemory", loadedEntry.m_bMigratedInMemory);
			kindObject.addObject("loaded", loadedObject);
		}
		else {
			kindObject.addNull("loaded");
		}

		CJSONWriterArray slotArray(writer);
		for (auto& slot : pRegistry->getLibrarySlots(sKey)) {
			CJSONWriterObject slotObject(writer);
			slotObject.addString("name", slot.m_sName);
			slotObject.addString("statemachine", slot.m_sStateMachine);
			slotObject.addBool("required", slot.m_bRequired);
			slotArray.addObject(slotObject);
		}
		kindObject.addArray("slots", slotArray);

		kindArray.addObject(kindObject);
	}
	writer.addArray("kinds", kindArray);

	CJSONWriterObject capabilityObject(writer);
	for (auto& capability : pRegistry->getCapabilities())
		capabilityObject.addString(capability.first, capability.second);
	writer.addObject("capabilities", capabilityObject);
}

void CAPIHandler_Library::handleListEntriesRequest(CJSONWriter& writer, const std::string& sSchemaType, bool bIncludeArchived)
{
	auto pKind = findKind(sSchemaType);
	uint32_t nRuntimeSchemaVersion = m_pSystemState->getStateMachineData()->getConfigurationRegistry()->getRuntimeSchemaVersion(CConfigurationRegistry::getLibraryKey(sSchemaType));

	writer.addString("schematype", pKind->GetSchemaType());
	writer.addInteger("runtimeschemaversion", nRuntimeSchemaVersion);
	writer.addString("selectedentryuuid", pKind->GetSelectedEntryUUID());

	CJSONWriterArray groupArray(writer);
	auto pGroupIterator = pKind->ListGroups();
	while (pGroupIterator->MoveNext()) {
		auto pGroup = pGroupIterator->GetCurrent();
		CJSONWriterObject groupObject(writer);
		groupObject.addString("uuid", pGroup->GetUUID());
		groupObject.addString("name", pGroup->GetName());
		groupObject.addInteger("sortorder", pGroup->GetSortOrder());
		groupArray.addObject(groupObject);
	}
	writer.addArray("groups", groupArray);

	CJSONWriterArray entryArray(writer);
	auto pEntryIterator = pKind->ListEntries();
	while (pEntryIterator->MoveNext()) {
		auto pEntry = pEntryIterator->GetCurrent();
		if (pEntry->IsArchived() && !bIncludeArchived)
			continue;

		CJSONWriterObject entryObject(writer);
		entryObject.addString("uuid", pEntry->GetUUID());
		entryObject.addString("name", pEntry->GetName());
		entryObject.addString("description", pEntry->GetDescription());
		entryObject.addString("groupuuid", pEntry->GetGroupUUID());
		entryObject.addBool("archived", pEntry->IsArchived());
		entryObject.addString("timestamp", pEntry->GetTimestamp());
		if (nRuntimeSchemaVersion != 0) {
			entryObject.addString("headuuid", pEntry->GetBranchHeadUUID(nRuntimeSchemaVersion));
			entryObject.addString("releaseduuid", pEntry->GetReleasedVersionUUID(nRuntimeSchemaVersion));
		}
		entryArray.addObject(entryObject);
	}
	writer.addArray("entries", entryArray);
}

void CAPIHandler_Library::handleListVersionsRequest(CJSONWriter& writer, const std::string& sSchemaType, const std::string& sEntryUUID)
{
	auto pKind = findKind(sSchemaType);
	auto pEntry = findEntry(pKind, sEntryUUID);

	writer.addString("entryuuid", pEntry->GetUUID());
	writer.addString("name", pEntry->GetName());
	writer.addInteger("runtimeschemaversion", m_pSystemState->getStateMachineData()->getConfigurationRegistry()->getRuntimeSchemaVersion(CConfigurationRegistry::getLibraryKey(sSchemaType)));

	std::vector<LibMCData_uint32> schemaVersions;
	pEntry->ListBranchSchemaVersions(schemaVersions);
	CJSONWriterArray branchArray(writer);
	for (auto nSchemaVersion : schemaVersions) {
		CJSONWriterObject branchObject(writer);
		branchObject.addInteger("schemaversion", nSchemaVersion);
		branchObject.addString("headuuid", pEntry->GetBranchHeadUUID(nSchemaVersion));
		branchObject.addString("releaseduuid", pEntry->GetReleasedVersionUUID(nSchemaVersion));
		branchArray.addObject(branchObject);
	}
	writer.addArray("branches", branchArray);

	auto pLoginHandler = m_pSystemState->getDataModelInstance()->CreateLoginHandler();
	std::map<std::string, std::string> userNameCache;

	CJSONWriterArray versionArray(writer);
	auto pVersionIterator = pEntry->ListVersions();
	while (pVersionIterator->MoveNext()) {
		auto pVersion = pVersionIterator->GetCurrent();
		CJSONWriterObject versionObject(writer);
		versionObject.addString("uuid", pVersion->GetUUID());
		versionObject.addInteger("versionnumber", pVersion->GetVersionNumber());
		versionObject.addInteger("schemaversion", pVersion->GetSchemaVersion());
		versionObject.addString("parentuuid", pVersion->GetParentUUID());
		versionObject.addString("restoredfromuuid", pVersion->GetRestoredFromUUID());
		versionObject.addString("elevatedfromuuid", pVersion->GetElevatedFromUUID());
		versionObject.addString("name", pVersion->GetName());
		versionObject.addBool("released", pVersion->IsReleased());
		versionObject.addString("sha256", pVersion->GetSHA256());
		versionObject.addString("username", resolveUserName(pLoginHandler, pVersion->GetUserUUID(), userNameCache));
		versionObject.addString("timestamp", pVersion->GetTimestamp());
		versionArray.addObject(versionObject);
	}
	writer.addArray("versions", versionArray);
}

void CAPIHandler_Library::handleVersionContentRequest(CJSONWriter& writer, const std::string& sSchemaType, const std::string& sEntryUUID, const std::string& sVersionUUID)
{
	auto pKind = findKind(sSchemaType);
	auto pEntry = findEntry(pKind, sEntryUUID);
	if (!AMCCommon::CUtils::stringIsUUIDString(sVersionUUID))
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto pVersion = pEntry->FindVersion(AMCCommon::CUtils::normalizeUUIDString(sVersionUUID));
	if (pVersion.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAM, "library entry version not found: " + sVersionUUID);

	writer.addString("uuid", pVersion->GetUUID());
	writer.addInteger("versionnumber", pVersion->GetVersionNumber());
	writer.addInteger("schemaversion", pVersion->GetSchemaVersion());
	writer.addString("settings", pVersion->GetSettingsXML());
	writer.addString("sequences", pVersion->GetSequencesXML());
}

PAPIResponse CAPIHandler_Library::handleRequest(const std::string& sURI, const eAPIRequestType requestType, CAPIFormFields& pFormFields, const uint8_t* pBodyData, const size_t nBodyDataSize, PAPIAuth pAuth)
{
	if (pAuth.get() == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
	if (requestType != eAPIRequestType::rtGet)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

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

	CJSONWriter writer;
	writeJSONHeader(writer, AMC_API_PROTOCOL_STATUS);

	if (sSubPath.empty()) {
		handleListKindsRequest(writer);
	}
	else if (sSubPath == "/entries") {
		std::string sKind = pFormFields.getRequestParameter("kind", true);
		bool bIncludeArchived = (pFormFields.getRequestParameter("archived", false) == "1");
		handleListEntriesRequest(writer, sKind, bIncludeArchived);
	}
	else if (sSubPath == "/versions") {
		handleListVersionsRequest(writer, pFormFields.getRequestParameter("kind", true), pFormFields.getRequestParameter("entry", true));
	}
	else if (sSubPath == "/version") {
		handleVersionContentRequest(writer, pFormFields.getRequestParameter("kind", true), pFormFields.getRequestParameter("entry", true), pFormFields.getRequestParameter("version", true));
	}
	else
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	return std::make_shared<CAPIStringResponse>(AMC_API_HTTP_SUCCESS, AMC_API_CONTENTTYPE, writer.saveToString());
}
