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

*/


#define __AMCIMPL_UI_MODULE
#define __AMCIMPL_API_CONSTANTS

#include "amc_ui_module_contentitem_library.hpp"
#include "amc_ui_module_contentitem_operationsequenceeditor.hpp"
#include "amc_ui_module.hpp"
#include "amc_ui_interfaces.hpp"
#include "amc_ui_frontendstate.hpp"
#include "amc_api_jsonrequest.hpp"
#include "amc_api_auth.hpp"
#include "amc_api_constants.hpp"
#include "amc_accesscontrol.hpp"
#include "amc_userinformation.hpp"
#include "amc_resourcepackage.hpp"
#include "amc_parameterhandler.hpp"
#include "amc_parametergroup.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_configurationregistry.hpp"

#include "libmc_exceptiontypes.hpp"
#include "libmcdata_dynamic.hpp"
#include "common_utils.hpp"

#include "libmcenv_librarykind.hpp"
#include "libmcenv_libraryentry.hpp"
#include "libmcenv_libraryentryversion.hpp"
#include "libmcenv_libraryentryworkingcopy.hpp"
#include "libmcenv_machineconfigurationtype.hpp"
#include "libmcenv_interfaceexception.hpp"

#include "RapidJSON/document.h"

#include <memory>
#include <set>

#define AMC_UI_LIBRARY_SELECTEDENTRY "selectedentry"
#define AMC_UI_LIBRARY_SELECTEDVERSION "selectedversion"
#define AMC_UI_LIBRARY_HEADIDINTERVAL_MS 1000
#define AMC_UI_LIBRARY_MAXMAPITEMS 4096
#define AMC_UI_LIBRARY_MAXPACKAGESIZE (16 * 1024 * 1024)
#define AMC_UI_LIBRARY_MAXSORTORDER 1000000

using namespace AMC;

namespace {

	void fnv1aMix(uint64_t& nHash, const std::string& sValue)
	{
		for (unsigned char nChar : sValue) {
			nHash ^= (uint64_t)nChar;
			nHash *= 1099511628211ULL;
		}
		nHash ^= 0xff;
		nHash *= 1099511628211ULL;
	}

	std::string parameterTypeToString(eParameterDataType dataType)
	{
		switch (dataType) {
		case eParameterDataType::String: return "string";
		case eParameterDataType::UUID: return "uuid";
		case eParameterDataType::Integer: return "integer";
		case eParameterDataType::Double: return "double";
		case eParameterDataType::Bool: return "bool";
		case eParameterDataType::ScalarFunction: return "scalarfunction";
		case eParameterDataType::Asset: return "asset";
		case eParameterDataType::Enum: return "enum";
		case eParameterDataType::UUIDList: return "uuidlist";
		default: return "unknown";
		}
	}

	std::string getOptionalString(const CAPIJSONRequest& requestData, const std::string& sKey)
	{
		if (!requestData.hasValue(sKey))
			return "";
		return requestData.getRawString(sKey, LIBMC_ERROR_INVALIDLIBRARYREQUEST);
	}

	std::string getOptionalUUID(const CAPIJSONRequest& requestData, const std::string& sKey)
	{
		std::string sValue = getOptionalString(requestData, sKey);
		if (sValue.empty())
			return "";
		if (!AMCCommon::CUtils::stringIsUUIDString(sValue))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, sKey + " is not a UUID");
		return AMCCommon::CUtils::normalizeUUIDString(sValue);
	}

	std::string getRequiredUUID(const CAPIJSONRequest& requestData, const std::string& sKey)
	{
		std::string sValue = getOptionalUUID(requestData, sKey);
		if (sValue.empty())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, "missing " + sKey);
		return sValue;
	}

	bool getOptionalFlag(const CAPIJSONRequest& requestData, const std::string& sKey)
	{
		return (getOptionalString(requestData, sKey) == "1");
	}

	std::string getEntryUUIDOrEmpty(const std::string& sUUID)
	{
		if (sUUID.empty() || (sUUID == AMCCommon::CUtils::createEmptyUUID()))
			return "";
		return sUUID;
	}

	// Parses a JSON object of string values. Missing keys give an empty map.
	std::map<std::string, std::string> getStringMap(const CAPIJSONRequest& requestData, const std::string& sKey)
	{
		std::map<std::string, std::string> values;
		if (!requestData.hasValue(sKey))
			return values;

		rapidjson::Document document;
		document.Parse(requestData.getJSONObjectString(sKey, LIBMC_ERROR_INVALIDLIBRARYREQUEST).c_str());
		if (document.HasParseError() || !document.IsObject())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, sKey + " must be an object");
		if (document.MemberCount() > AMC_UI_LIBRARY_MAXMAPITEMS)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, sKey + " has too many items");

		for (auto iIter = document.MemberBegin(); iIter != document.MemberEnd(); iIter++) {
			if (!iIter->value.IsString())
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, sKey + "." + iIter->name.GetString() + " must be a string");
			values[iIter->name.GetString()] = iIter->value.GetString();
		}
		return values;
	}

	template<class T> std::unique_ptr<T> takeOwnership(LibMCEnv::Impl::IBase* pInstance)
	{
		if (pInstance == nullptr)
			return nullptr;
		auto pResult = dynamic_cast<T*>(pInstance);
		if (pResult == nullptr) {
			delete pInstance;
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDCAST);
		}
		return std::unique_ptr<T>(pResult);
	}

	void writeSlotSequenceToJSON(CJSONWriter& writer, CJSONWriterObject& slotObject, POperationSequenceRegistry pRegistry, const std::string& sSlotName, const std::string& sSequenceXML, const std::map<std::string, std::string>& customValues)
	{
		POperationSequence pSequence;
		if ((pRegistry.get() != nullptr) && !sSequenceXML.empty()) {
			try {
				pSequence = pRegistry->parseSequence(sSequenceXML, eOperationSequenceOrigin::Editor);
				pSequence->setName(sSlotName);
			}
			catch (std::exception& e) {
				slotObject.addString("sequenceerror", e.what());
			}
		}

		slotObject.addBool("hassequence", !sSequenceXML.empty());

		if (pSequence.get() != nullptr) {
			CJSONWriterObject sequenceObject(writer);
			CUIModule_ContentOperationSequenceEditor::writeSequenceToJSON(writer, sequenceObject, pSequence.get());
			slotObject.addObject("sequence", sequenceObject);

			CJSONWriterObject validationObject(writer);
			CUIModule_ContentOperationSequenceEditor::writeValidationResultToJSON(writer, validationObject, pRegistry->validateSequence(pSequence, &customValues).get());
			slotObject.addObject("validation", validationObject);
		}

		std::string sBindingGroup = (pSequence.get() != nullptr) ? pSequence->getBindingGroup() : "";
		CUIModule_ContentOperationSequenceEditor::writeBindingReferencesToJSON(writer, slotObject, "references", pRegistry, sBindingGroup);
	}

}

PUIModule_ContentLibrary CUIModule_ContentLibrary::makeFromXML(const pugi::xml_node& xmlNode, const std::string& sItemName, const std::string& sModulePath, PUIModuleEnvironment pUIModuleEnvironment)
{
	LibMCAssertNotNull(pUIModuleEnvironment);

	std::string sKind = xmlNode.attribute("kind").as_string();
	if (sKind.empty())
		throw ELibMCCustomException(LIBMC_ERROR_MISSINGLIBRARYKIND, sItemName);

	std::string sSelectEvent = xmlNode.attribute("selectevent").as_string();
	if (!sSelectEvent.empty() && !AMCCommon::CUtils::stringIsValidAlphanumericNameString(sSelectEvent))
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDEVENTNAME, sSelectEvent);

	auto pItem = std::make_shared<CUIModule_ContentLibrary>(sItemName, sModulePath, sKind, pUIModuleEnvironment);
	pItem->setPermissions(xmlNode.attribute("editpermission").as_string(), xmlNode.attribute("selectpermission").as_string());
	pItem->setSelectEvent(sSelectEvent);
	return pItem;
}

CUIModule_ContentLibrary::CUIModule_ContentLibrary(const std::string& sItemName, const std::string& sModulePath, const std::string& sKind, PUIModuleEnvironment pUIModuleEnvironment)
	: CUIModule_ContentItem(AMCCommon::CUtils::createUUID(), sItemName, sModulePath),
	m_sKind(sKind),
	m_nLastHeadID(-1)
{
	LibMCAssertNotNull(pUIModuleEnvironment);

	m_pDataModel = pUIModuleEnvironment->dataModel();
	m_pStateMachineData = pUIModuleEnvironment->stateMachineData();
	m_pResourcePackage = pUIModuleEnvironment->resourcePackage();
	m_pOperationSequenceHandler = pUIModuleEnvironment->operationSequenceHandler();
	m_pAccessControl = pUIModuleEnvironment->accessControl();

	LibMCAssertNotNull(m_pDataModel.get());
	LibMCAssertNotNull(m_pStateMachineData.get());
	LibMCAssertNotNull(m_pAccessControl.get());
}

CUIModule_ContentLibrary::~CUIModule_ContentLibrary()
{
}

void CUIModule_ContentLibrary::setPermissions(const std::string& sEditPermission, const std::string& sSelectPermission)
{
	m_sEditPermission = sEditPermission;
	m_sSelectPermission = sSelectPermission;
}

void CUIModule_ContentLibrary::setSelectEvent(const std::string& sSelectEvent)
{
	m_sSelectEvent = sSelectEvent;
}

LibMCEnv::Impl::sLibraryEnvironment CUIModule_ContentLibrary::getEnvironment()
{
	LibMCEnv::Impl::sLibraryEnvironment environment;
	environment.m_pDataModel = m_pDataModel;
	environment.m_pStateMachineData = m_pStateMachineData;
	environment.m_pResourcePackage = m_pResourcePackage;
	environment.m_pOperationSequenceHandler = m_pOperationSequenceHandler;
	return environment;
}

LibMCData::PLibraryKind CUIModule_ContentLibrary::findKind()
{
	auto pKind = m_pDataModel->FindLibraryKindBySchema(m_sKind);
	if (pKind.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_LIBRARYKINDNOTREGISTERED, m_sKind);
	return pKind;
}

bool CUIModule_ContentLibrary::userHasPermission(PAPIAuth pAuth, const std::string& sPermission)
{
	if (pAuth.get() == nullptr)
		return false;

	auto pUserInformation = pAuth->getUserInformation();
	if (pUserInformation.get() == nullptr)
		return false;

	if (sPermission.empty())
		return true;

	return m_pAccessControl->checkPermissionInRole(pUserInformation->getRoleIdentifier(), sPermission);
}

void CUIModule_ContentLibrary::checkPermission(PAPIAuth pAuth, const std::string& sPermission, uint32_t nErrorCode)
{
	if (!userHasPermission(pAuth, sPermission))
		throw ELibMCCustomException(nErrorCode, m_sKind);
}

std::string CUIModule_ContentLibrary::getUserUUID(PAPIAuth pAuth)
{
	auto pUserInformation = pAuth->getUserInformation();
	if (pUserInformation.get() == nullptr)
		return AMCCommon::CUtils::createEmptyUUID();
	return pUserInformation->getUUID();
}

int64_t CUIModule_ContentLibrary::calculateHeadID()
{
	std::lock_guard<std::mutex> lockGuard(m_HeadIDMutex);

	auto now = std::chrono::steady_clock::now();
	if ((m_nLastHeadID >= 0) && (std::chrono::duration_cast<std::chrono::milliseconds>(now - m_LastHeadIDTime).count() < AMC_UI_LIBRARY_HEADIDINTERVAL_MS))
		return m_nLastHeadID;

	uint64_t nHash = 1469598103934665603ULL;
	fnv1aMix(nHash, m_sKind);

	auto pKind = m_pDataModel->FindLibraryKindBySchema(m_sKind);
	if (pKind.get() != nullptr) {
		std::string sKey = CConfigurationRegistry::getLibraryKey(m_sKind);
		auto pRegistry = m_pStateMachineData->getConfigurationRegistry();
		uint32_t nRuntimeSchemaVersion = pRegistry->getRuntimeSchemaVersion(sKey);

		fnv1aMix(nHash, std::to_string(nRuntimeSchemaVersion));
		fnv1aMix(nHash, pKind->GetSelectedEntryUUID());

		sLoadedLibraryEntry loadedEntry;
		if (pRegistry->getLoadedEntry(sKey, loadedEntry)) {
			fnv1aMix(nHash, loadedEntry.m_sEntryUUID);
			fnv1aMix(nHash, loadedEntry.m_sVersionUUID);
		}

		auto pGroupIterator = pKind->ListGroups();
		while (pGroupIterator->MoveNext()) {
			auto pGroup = pGroupIterator->GetCurrent();
			fnv1aMix(nHash, pGroup->GetUUID());
			fnv1aMix(nHash, pGroup->GetName());
			fnv1aMix(nHash, std::to_string(pGroup->GetSortOrder()));
		}

		auto pEntryIterator = pKind->ListEntries();
		while (pEntryIterator->MoveNext()) {
			auto pEntry = pEntryIterator->GetCurrent();
			fnv1aMix(nHash, pEntry->GetUUID());
			fnv1aMix(nHash, pEntry->GetName());
			fnv1aMix(nHash, pEntry->GetDescription());
			fnv1aMix(nHash, pEntry->GetGroupUUID());
			fnv1aMix(nHash, pEntry->IsArchived() ? "1" : "0");
			if (nRuntimeSchemaVersion != 0)
				fnv1aMix(nHash, pEntry->GetCurrentVersionUUID(nRuntimeSchemaVersion));
		}
	}

	m_nLastHeadID = (int64_t)(nHash & 0x7fffffffULL);
	m_LastHeadIDTime = now;
	return m_nLastHeadID;
}

void CUIModule_ContentLibrary::populateClientVariables(CParameterHandler* pClientVariableHandler)
{
	LibMCAssertNotNull(pClientVariableHandler);
	auto pGroup = pClientVariableHandler->addGroup(getItemPath(), "library UI element");
	pGroup->addNewStringParameter(AMC_UI_LIBRARY_SELECTEDENTRY, "UUID of the entry selected last", "");
	pGroup->addNewStringParameter(AMC_UI_LIBRARY_SELECTEDVERSION, "UUID of the version selected last, empty for the current version of the entry", "");
}

std::string CUIModule_ContentLibrary::findElementPathByUUID(const std::string& sUUID)
{
	if (sUUID == m_sUUID)
		return getItemPath();
	return "";
}

std::string CUIModule_ContentLibrary::getItemType()
{
	return "library";
}

void CUIModule_ContentLibrary::registerFrontendAttributes()
{
	CUIExpression kindExpression;
	kindExpression.setFixedValue(m_sKind);
	registerItemStringAttribute("kind", kindExpression);

	registerItemProviderAttribute("libraryheadid", eUIFrontendDefinitionAttributeType::atInteger, eUIFrontendDefinitionAttributeScope::asGlobal,
		[this](CJSONWriter& writer, CJSONWriterObject& object, const std::string& sName, CStateMachineData* pStateMachineData, CUIFrontendState* pFrontendState) {
			object.addInteger(sName, calculateHeadID());
		});

	auto registerPermissionAttribute = [this](const std::string& sName, const std::string& sPermission) {
		registerItemProviderAttribute(sName, eUIFrontendDefinitionAttributeType::atBoolean, eUIFrontendDefinitionAttributeScope::asSession,
			[sPermission](CJSONWriter& writer, CJSONWriterObject& object, const std::string& sAttributeName, CStateMachineData* pStateMachineData, CUIFrontendState* pFrontendState) {
				bool bPermitted = true;
				if (!sPermission.empty())
					bPermitted = (pFrontendState != nullptr) && pFrontendState->evaluateSessionReferenceAsBool("$user.permission." + sPermission);
				object.addBool(sAttributeName, bPermitted);
			});
	};

	registerPermissionAttribute("canedit", m_sEditPermission);
	registerPermissionAttribute("canselect", m_sSelectPermission);
}

void CUIModule_ContentLibrary::handleLoadEntryRequest(const CAPIJSONRequest& requestData, CJSONWriter& response)
{
	auto environment = getEnvironment();
	auto pKind = findKind();
	auto pEntry = pKind->FindEntry(getRequiredUUID(requestData, "entryuuid"));
	if (pEntry.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, "library entry not found");

	uint32_t nRuntimeSchemaVersion = LibMCEnv::Impl::CLibraryCommon::requireRuntimeSchemaVersion(environment, pKind);
	std::string sCurrentUUID = pEntry->GetCurrentVersionUUID(nRuntimeSchemaVersion);
	std::string sVersionUUID = getOptionalUUID(requestData, "versionuuid");

	LibMCEnv::Impl::sResolvedLibraryVersion resolved;
	if (sVersionUUID.empty())
		resolved = LibMCEnv::Impl::CLibraryCommon::resolveRuntimeVersion(environment, pKind, pEntry, false, "");
	else
		resolved = LibMCEnv::Impl::CLibraryCommon::resolveSpecificVersion(environment, pKind, pEntry, sVersionUUID);

	CJSONWriterObject entryObject(response);
	entryObject.addString("uuid", pEntry->GetUUID());
	entryObject.addString("name", pEntry->GetName());
	entryObject.addString("description", pEntry->GetDescription());
	entryObject.addString("groupuuid", getEntryUUIDOrEmpty(pEntry->GetGroupUUID()));
	entryObject.addBool("archived", pEntry->IsArchived());
	response.addObject("entry", entryObject);

	// Without a stored version, the content was migrated in memory and is stored when it is saved.
	bool bIsCurrent;
	if (resolved.m_pVersion.get() != nullptr)
		bIsCurrent = (resolved.m_pVersion->GetUUID() == sCurrentUUID);
	else if (resolved.m_pSourceVersion.get() != nullptr)
		bIsCurrent = (resolved.m_pSourceVersion->GetUUID() == sCurrentUUID);
	else
		bIsCurrent = sVersionUUID.empty();

	CJSONWriterObject versionObject(response);
	versionObject.addInteger("runtimeschemaversion", nRuntimeSchemaVersion);
	versionObject.addBool("iscurrent", bIsCurrent);
	if (resolved.m_pVersion.get() != nullptr) {
		versionObject.addString("uuid", resolved.m_pVersion->GetUUID());
		versionObject.addString("name", resolved.m_pVersion->GetName());
		versionObject.addInteger("versionnumber", resolved.m_pVersion->GetVersionNumber());
		versionObject.addInteger("schemaversion", resolved.m_pVersion->GetSchemaVersion());
		versionObject.addBool("migrated", false);
	}
	else {
		versionObject.addString("uuid", "");
		versionObject.addInteger("schemaversion", nRuntimeSchemaVersion);
		versionObject.addBool("migrated", resolved.m_pSourceVersion.get() != nullptr);
		if (resolved.m_pSourceVersion.get() != nullptr) {
			versionObject.addString("sourceuuid", resolved.m_pSourceVersion->GetUUID());
			versionObject.addString("name", resolved.m_pSourceVersion->GetName());
			versionObject.addInteger("versionnumber", resolved.m_pSourceVersion->GetVersionNumber());
			versionObject.addInteger("sourceschemaversion", resolved.m_pSourceVersion->GetSchemaVersion());
		}
	}
	response.addObject("version", versionObject);

	const std::string& sSettingsXML = resolved.m_Content.m_sSettingsXML;

	CJSONWriterArray parameterArray(response);
	for (auto& parameter : LibMCEnv::Impl::CMachineConfigurationType::describeDocumentParameters(m_pStateMachineData, m_sKind, LibMCEnv::Impl::CLibraryCommon::stripItemSections(sSettingsXML))) {
		CJSONWriterObject parameterObject(response);
		parameterObject.addString("path", parameter.m_sPath);
		parameterObject.addString("statemachine", parameter.m_sStateMachine);
		parameterObject.addString("group", parameter.m_sGroup);
		parameterObject.addString("parameter", parameter.m_sParameter);
		parameterObject.addString("description", parameter.m_sDescription);
		parameterObject.addString("type", parameterTypeToString(parameter.m_DataType));
		parameterObject.addString("value", parameter.m_sValue);
		parameterObject.addString("default", parameter.m_sDefaultValue);
		parameterObject.addBool("present", parameter.m_bPresent);

		if (parameter.m_pEnumDefinition.get() != nullptr) {
			CJSONWriterArray optionArray(response);
			for (size_t nIndex = 0; nIndex < parameter.m_pEnumDefinition->getOptionCount(); nIndex++) {
				auto& option = parameter.m_pEnumDefinition->getOption(nIndex);
				CJSONWriterObject optionObject(response);
				optionObject.addString("value", option.m_sValue);
				optionObject.addString("caption", option.m_sCaption);
				optionObject.addString("status", CEnumDefinition::statusToString(option.m_Status));
				optionArray.addObject(optionObject);
			}
			parameterObject.addArray("options", optionArray);
		}

		parameterArray.addObject(parameterObject);
	}
	response.addArray("parameters", parameterArray);

	auto customValues = LibMCEnv::Impl::CLibraryCommon::readItems(sSettingsXML, "Custom", "name");
	CJSONWriterArray customArray(response);
	for (auto& item : customValues) {
		CJSONWriterObject itemObject(response);
		itemObject.addString("name", item.first);
		itemObject.addString("value", item.second);
		customArray.addObject(itemObject);
	}
	response.addArray("custom", customArray);

	auto sequences = LibMCEnv::Impl::CLibraryCommon::readSequences(resolved.m_Content.m_sSequencesXML);
	auto pConfigurationRegistry = m_pStateMachineData->getConfigurationRegistry();

	std::set<std::string> stateMachines;
	CJSONWriterArray slotArray(response);
	for (auto& slot : pConfigurationRegistry->getLibrarySlots(CConfigurationRegistry::getLibraryKey(m_sKind))) {
		CJSONWriterObject slotObject(response);
		slotObject.addString("name", slot.m_sName);
		slotObject.addString("statemachine", slot.m_sStateMachine);
		slotObject.addBool("required", slot.m_bRequired);
		slotObject.addBool("hasdefault", !slot.m_sDefaultResource.empty());

		POperationSequenceRegistry pRegistry;
		if (m_pOperationSequenceHandler.get() != nullptr)
			pRegistry = m_pOperationSequenceHandler->findRegistry(slot.m_sStateMachine, false);

		auto iSequence = sequences.find(slot.m_sName);
		writeSlotSequenceToJSON(response, slotObject, pRegistry, slot.m_sName, (iSequence != sequences.end()) ? iSequence->second : "", customValues);

		stateMachines.insert(slot.m_sStateMachine);
		slotArray.addObject(slotObject);
	}
	response.addArray("slots", slotArray);

	CJSONWriterObject catalogObject(response);
	for (auto& sStateMachine : stateMachines) {
		POperationSequenceRegistry pRegistry;
		if (m_pOperationSequenceHandler.get() != nullptr)
			pRegistry = m_pOperationSequenceHandler->findRegistry(sStateMachine, false);
		CUIModule_ContentOperationSequenceEditor::writeCatalogToJSON(response, catalogObject, sStateMachine, pRegistry, m_pResourcePackage);
	}
	response.addObject("catalogs", catalogObject);
}

void CUIModule_ContentLibrary::handleCommitRequest(PAPIAuth pAuth, const CAPIJSONRequest& requestData, CJSONWriter& response, CUIModule_UIEventHandler* pEventHandler)
{
	checkPermission(pAuth, m_sEditPermission, LIBMC_ERROR_LIBRARYEDITNOTPERMITTED);

	auto environment = getEnvironment();
	auto pKind = findKind();
	std::string sUserUUID = getUserUUID(pAuth);

	LibMCEnv::Impl::CLibraryKind kind(environment, pKind);
	auto pEntry = takeOwnership<LibMCEnv::Impl::CLibraryEntry>(kind.FindEntry(getRequiredUUID(requestData, "entryuuid")));
	if (pEntry.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, "library entry not found");

	// The client sends the version it edited, or the version it migrated in memory. Opening the working copy stores that migration.
	std::string sBaseVersionUUID = getOptionalUUID(requestData, "baseversionuuid");
	std::string sCurrentUUID = pEntry->GetCurrentVersionUUID();
	if (!sBaseVersionUUID.empty() && (sBaseVersionUUID != sCurrentUUID)) {
		response.addString("status", "conflict");
		response.addString("currentuuid", sCurrentUUID);
		return;
	}

	auto pWorkingCopy = takeOwnership<LibMCEnv::Impl::CLibraryEntryWorkingCopy>(pEntry->CreateWorkingCopy());

	auto parameterValues = getStringMap(requestData, "parameters");
	if (!parameterValues.empty())
		pWorkingCopy->setParameterValues(parameterValues);

	if (requestData.hasValue("custom")) {
		auto customParameters = getStringMap(requestData, "custom");
		while (pWorkingCopy->GetCustomParameterCount() > 0)
			pWorkingCopy->RemoveCustomParameter(pWorkingCopy->GetCustomParameterName(0));
		for (auto& item : customParameters)
			pWorkingCopy->SetCustomParameter(item.first, item.second);
	}

	if (requestData.hasValue("sequences")) {
		rapidjson::Document document;
		document.Parse(requestData.getJSONObjectString("sequences", LIBMC_ERROR_INVALIDLIBRARYREQUEST).c_str());
		if (document.HasParseError() || !document.IsObject())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, "sequences must be an object");

		for (auto iIter = document.MemberBegin(); iIter != document.MemberEnd(); iIter++) {
			std::string sSlotName = iIter->name.GetString();
			auto pSequence = CUIModule_ContentOperationSequenceEditor::parseSequenceFromJSON(iIter->value);
			pSequence->setName(sSlotName);
			pWorkingCopy->SetSlotSequenceXML(sSlotName, pSequence->serializeToXMLString());
		}
	}

	if (!pWorkingCopy->HasChanges()) {
		response.addString("status", "nochanges");
		response.addString("versionuuid", pWorkingCopy->GetBaseVersionUUID());
		return;
	}

	std::unique_ptr<LibMCEnv::Impl::CLibraryEntryVersion> pVersion;
	try {
		pVersion = takeOwnership<LibMCEnv::Impl::CLibraryEntryVersion>(pWorkingCopy->Commit(sUserUUID, getOptionalString(requestData, "name")));
	}
	catch (ELibMCEnvInterfaceException& E) {
		if (E.getErrorCode() != LIBMCENV_ERROR_CONFIGURATIONVERSIONCONFLICT)
			throw;
		response.addString("status", "conflict");
		response.addString("currentuuid", pEntry->GetCurrentVersionUUID());
		return;
	}

	response.addString("status", "committed");
	response.addString("versionuuid", pVersion->GetUUID());
	response.addInteger("versionnumber", pVersion->GetVersionNumber());

	// An entry that is in use on the machine is reloaded through the select event, so the machine never runs an outdated version.
	bool bReloaded = false;
	sLoadedLibraryEntry loadedEntry;
	bool bInUse = m_pStateMachineData->getConfigurationRegistry()->getLoadedEntry(CConfigurationRegistry::getLibraryKey(m_sKind), loadedEntry) && (loadedEntry.m_sEntryUUID == pEntry->GetUUID());
	if (bInUse && !m_sSelectEvent.empty() && (pEventHandler != nullptr) && userHasPermission(pAuth, m_sSelectPermission)) {
		CJSONWriter parameterWriter;
		parameterWriter.addString(AMC_UI_LIBRARY_SELECTEDENTRY, pEntry->GetUUID());
		parameterWriter.addString(AMC_UI_LIBRARY_SELECTEDVERSION, "");
		parameterWriter.addString("kind", m_sKind);
		auto eventResponse = pEventHandler->handleEvent(m_sSelectEvent, m_sUUID, "", parameterWriter.saveToString(), pAuth);
		bReloaded = (eventResponse.getErrorCode() == 0);
		if (!bReloaded)
			response.addString("reloaderror", eventResponse.getErrorMessage());
	}
	response.addBoolean("reloaded", bReloaded);
}

void CUIModule_ContentLibrary::handleSelectRequest(PAPIAuth pAuth, const CAPIJSONRequest& requestData, CJSONWriter& response, CUIModule_UIEventHandler* pEventHandler)
{
	checkPermission(pAuth, m_sSelectPermission, LIBMC_ERROR_LIBRARYSELECTNOTPERMITTED);

	// The machine always uses the current version of the selected entry.
	std::string sEntryUUID = getRequiredUUID(requestData, "entryuuid");
	std::string sVersionUUID;

	LibMCEnv::Impl::CLibraryKind kind(getEnvironment(), findKind());
	kind.SelectEntry(sEntryUUID);

	auto pClientVariableHandler = pAuth->getLegacyParameterHandler(true);
	if (pClientVariableHandler != nullptr) {
		auto pGroup = pClientVariableHandler->findGroup(getItemPath(), false);
		if (pGroup.get() != nullptr) {
			pGroup->setParameterValueByName(AMC_UI_LIBRARY_SELECTEDENTRY, sEntryUUID);
			pGroup->setParameterValueByName(AMC_UI_LIBRARY_SELECTEDVERSION, sVersionUUID);
		}
	}

	response.addString("status", "selected");

	if (!m_sSelectEvent.empty() && (pEventHandler != nullptr)) {
		CJSONWriter parameterWriter;
		parameterWriter.addString(AMC_UI_LIBRARY_SELECTEDENTRY, sEntryUUID);
		parameterWriter.addString(AMC_UI_LIBRARY_SELECTEDVERSION, sVersionUUID);
		parameterWriter.addString("kind", m_sKind);
		auto eventResponse = pEventHandler->handleEvent(m_sSelectEvent, m_sUUID, "", parameterWriter.saveToString(), pAuth);

		// The selection is kept even if the plugin can not load the entry right now.
		bool bLoaded = (eventResponse.getErrorCode() == 0);
		response.addBoolean("loaded", bLoaded);
		if (!bLoaded)
			response.addString("loaderror", eventResponse.getErrorMessage());
	}
}

void CUIModule_ContentLibrary::handleCustomRequest(PAPIAuth pAuth, const std::string& requestType, const CAPIJSONRequest& requestData, CJSONWriter& response, CUIModule_UIEventHandler* pEventHandler)
{
	if (pAuth.get() == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	if (requestType == "loadentry") {
		handleLoadEntryRequest(requestData, response);
		return;
	}

	if (requestType == "commit") {
		handleCommitRequest(pAuth, requestData, response, pEventHandler);
		return;
	}

	if (requestType == "selectentry") {
		handleSelectRequest(pAuth, requestData, response, pEventHandler);
		return;
	}

	if (requestType == "defaultsequence") {
		auto environment = getEnvironment();
		auto pKind = findKind();
		std::string sSlotName = requestData.getRawString("slot", LIBMC_ERROR_INVALIDLIBRARYREQUEST);
		auto slot = LibMCEnv::Impl::CLibraryCommon::findSlot(environment, pKind, sSlotName);

		auto defaultSequences = LibMCEnv::Impl::CLibraryCommon::readSequences(LibMCEnv::Impl::CLibraryCommon::getDefaultSequences(environment, pKind));
		auto iSequence = defaultSequences.find(slot.m_sName);

		POperationSequenceRegistry pRegistry;
		if (m_pOperationSequenceHandler.get() != nullptr)
			pRegistry = m_pOperationSequenceHandler->findRegistry(slot.m_sStateMachine, false);

		CJSONWriterObject slotObject(response);
		writeSlotSequenceToJSON(response, slotObject, pRegistry, slot.m_sName, (iSequence != defaultSequences.end()) ? iSequence->second : "", getStringMap(requestData, "custom"));
		response.addObject("slot", slotObject);
		return;
	}

	if (requestType == "validatesequence") {
		auto environment = getEnvironment();
		auto slot = LibMCEnv::Impl::CLibraryCommon::findSlot(environment, findKind(), requestData.getRawString("slot", LIBMC_ERROR_INVALIDLIBRARYREQUEST));
		if (m_pOperationSequenceHandler.get() == nullptr)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, "operation sequences are not available");

		rapidjson::Document document;
		document.Parse(requestData.getJSONObjectString("sequence", LIBMC_ERROR_INVALIDLIBRARYREQUEST).c_str());
		if (document.HasParseError())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, "could not parse sequence");

		auto pSequence = CUIModule_ContentOperationSequenceEditor::parseSequenceFromJSON(document);
		pSequence->setName(slot.m_sName);
		auto pRegistry = m_pOperationSequenceHandler->findRegistry(slot.m_sStateMachine, true);
		auto customValues = getStringMap(requestData, "custom");

		CJSONWriterObject validationObject(response);
		CUIModule_ContentOperationSequenceEditor::writeValidationResultToJSON(response, validationObject, pRegistry->validateSequence(pSequence, &customValues).get());
		response.addObject("validation", validationObject);
		return;
	}

	if (requestType == "exportentry") {
		LibMCEnv::Impl::CLibraryKind kind(getEnvironment(), findKind());
		auto pEntry = takeOwnership<LibMCEnv::Impl::CLibraryEntry>(kind.FindEntry(getRequiredUUID(requestData, "entryuuid")));
		if (pEntry.get() == nullptr)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, "library entry not found");

		response.addString("xml", pEntry->Export(getOptionalUUID(requestData, "versionuuid")));
		return;
	}

	checkPermission(pAuth, m_sEditPermission, LIBMC_ERROR_LIBRARYEDITNOTPERMITTED);

	auto environment = getEnvironment();
	LibMCEnv::Impl::CLibraryKind kind(environment, findKind());
	std::string sUserUUID = getUserUUID(pAuth);

	if (requestType == "createentry") {
		auto pEntry = takeOwnership<LibMCEnv::Impl::CLibraryEntry>(kind.CreateEntry(requestData.getRawString("name", LIBMC_ERROR_INVALIDLIBRARYREQUEST), getOptionalString(requestData, "description"), getOptionalUUID(requestData, "groupuuid"), sUserUUID));
		response.addString("entryuuid", pEntry->GetUUID());
		return;
	}

	if (requestType == "duplicateentry") {
		auto pEntry = takeOwnership<LibMCEnv::Impl::CLibraryEntry>(kind.DuplicateEntry(getRequiredUUID(requestData, "entryuuid"), requestData.getRawString("name", LIBMC_ERROR_INVALIDLIBRARYREQUEST), sUserUUID));
		response.addString("entryuuid", pEntry->GetUUID());
		return;
	}

	if (requestType == "importentry") {
		std::string sPackageXML = requestData.getRawString("xml", LIBMC_ERROR_INVALIDLIBRARYREQUEST);
		if (sPackageXML.length() > AMC_UI_LIBRARY_MAXPACKAGESIZE)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, "library package is too large");

		auto pEntry = takeOwnership<LibMCEnv::Impl::CLibraryEntry>(kind.ImportEntry(sPackageXML, sUserUUID));
		response.addString("entryuuid", pEntry->GetUUID());
		return;
	}

	if (requestType == "creategroup") {
		uint64_t nSortOrder = requestData.hasValue("sortorder") ? requestData.getUint64("sortorder", 0, AMC_UI_LIBRARY_MAXSORTORDER, LIBMC_ERROR_INVALIDLIBRARYREQUEST) : 0;
		response.addString("groupuuid", kind.CreateGroup(requestData.getRawString("name", LIBMC_ERROR_INVALIDLIBRARYREQUEST), (int64_t)nSortOrder));
		return;
	}

	if (requestType == "updategroup") {
		uint64_t nSortOrder = requestData.hasValue("sortorder") ? requestData.getUint64("sortorder", 0, AMC_UI_LIBRARY_MAXSORTORDER, LIBMC_ERROR_INVALIDLIBRARYREQUEST) : 0;
		kind.UpdateGroup(getRequiredUUID(requestData, "groupuuid"), requestData.getRawString("name", LIBMC_ERROR_INVALIDLIBRARYREQUEST), (int64_t)nSortOrder);
		return;
	}

	if (requestType == "deletegroup") {
		kind.DeleteGroup(getRequiredUUID(requestData, "groupuuid"));
		return;
	}

	auto pEntry = takeOwnership<LibMCEnv::Impl::CLibraryEntry>(kind.FindEntry(getRequiredUUID(requestData, "entryuuid")));
	if (pEntry.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDLIBRARYREQUEST, "library entry not found");

	if (requestType == "updateentry") {
		pEntry->Update(requestData.getRawString("name", LIBMC_ERROR_INVALIDLIBRARYREQUEST), getOptionalString(requestData, "description"), getOptionalUUID(requestData, "groupuuid"), getOptionalFlag(requestData, "archived"));
		return;
	}

	if (requestType == "restoreversion") {
		auto pVersion = takeOwnership<LibMCEnv::Impl::CLibraryEntryVersion>(pEntry->RestoreVersion(getRequiredUUID(requestData, "versionuuid"), sUserUUID));
		response.addString("versionuuid", pVersion->GetUUID());
		return;
	}

	throw ELibMCCustomException(LIBMC_ERROR_CUSTOMREQUESTNOTSUPPORTED, requestType);
}
