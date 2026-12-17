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

#include "libmcenv_librarycommon.hpp"
#include "libmcenv_interfaceexception.hpp"
#include "libmcenv_machineconfigurationtype.hpp"

#include "amc_configurationlineage.hpp"
#include "amc_operationsequence.hpp"
#include "amc_operationtypes.hpp"
#include "amc_xmldocument.hpp"
#include "amc_xmldocumentnode.hpp"
#include "amc_xmldocumentattribute.hpp"
#include "amc_jsonwriter.hpp"
#include "common_utils.hpp"
#include "common_chrono.hpp"

#include <set>
#include <vector>

#define LIBRARY_SECTION_CUSTOM "Custom"
#define LIBRARY_SECTION_REQUIREMENTS "Requirements"
#define LIBRARY_ITEM "Item"
#define LIBRARY_ATTRIBUTE_NAME "name"
#define LIBRARY_ATTRIBUTE_KEY "key"
#define LIBRARY_ATTRIBUTE_VALUE "value"
#define LIBRARY_SEQUENCES_NAMESPACE "http://schemas.autodesk.com/amc/librarysequences/2026"
#define LIBRARY_PACKAGE_NAMESPACE "http://schemas.autodesk.com/amc/libraryentry/2026"
#define LIBRARY_MAXITEMVALUELENGTH 4096
#define LIBRARY_MAXITEMNAMELENGTH 128
#define LIBRARY_MAXVERSIONNAMELENGTH 256

using namespace LibMCEnv::Impl;

namespace {

	std::string readAttribute(AMC::CXMLDocumentNodeInstance* pNode, AMC::CXMLDocumentNameSpace* pNameSpace, const std::string& sName)
	{
		auto pAttribute = pNode->FindAttribute(pNameSpace, sName, false);
		if (pAttribute.get() == nullptr)
			return "";
		return pAttribute->getValue();
	}

	AMC::PXMLDocumentInstance parseDocument(const std::string& sXMLString, const std::string& sDescription)
	{
		auto pDocument = std::make_shared<AMC::CXMLDocumentInstance>();
		try {
			pDocument->parseXMLString(sXMLString);
		}
		catch (std::exception& e) {
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, "invalid " + sDescription + ": " + e.what());
		}
		return pDocument;
	}

	uint32_t getMinReaderVersion(LibMCData::PLibraryKind pKind, uint32_t nSchemaVersion)
	{
		auto pXSD = pKind->FindXSDBySchemaVersion(nSchemaVersion);
		if (pXSD.get() == nullptr)
			return nSchemaVersion;
		return pXSD->GetMinReaderVersion();
	}

}

std::string CLibraryCommon::registryKey(const std::string& sSchemaType)
{
	return AMC::CConfigurationRegistry::getLibraryKey(sSchemaType);
}

uint32_t CLibraryCommon::getRuntimeSchemaVersion(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind)
{
	if (environment.m_pStateMachineData.get() == nullptr)
		return 0;
	return environment.m_pStateMachineData->getConfigurationRegistry()->getRuntimeSchemaVersion(registryKey(pKind->GetSchemaType()));
}

uint32_t CLibraryCommon::requireRuntimeSchemaVersion(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind)
{
	uint32_t nRuntimeSchemaVersion = getRuntimeSchemaVersion(environment, pKind);
	if (nRuntimeSchemaVersion == 0)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREGISTERED, "this software has not registered a schema version for library kind " + pKind->GetSchemaType());
	return nRuntimeSchemaVersion;
}

LibMCData::PLibraryXSD CLibraryCommon::requireRuntimeXSD(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind)
{
	uint32_t nRuntimeSchemaVersion = requireRuntimeSchemaVersion(environment, pKind);
	auto pXSD = pKind->FindXSDBySchemaVersion(nRuntimeSchemaVersion);
	if (pXSD.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREGISTERED, pKind->GetSchemaType() + " v" + std::to_string(nRuntimeSchemaVersion));
	return pXSD;
}

std::string CLibraryCommon::normalizeSettings(const std::string& sSettingsXML)
{
	auto pDocument = parseDocument(sSettingsXML, "library settings");
	auto pNameSpace = pDocument->GetDefaultNamespace();
	auto pRoot = pDocument->GetRootNode();

	for (auto sSection : { LIBRARY_SECTION_CUSTOM, LIBRARY_SECTION_REQUIREMENTS }) {
		uint64_t nCount = pRoot->CountChildrenByName(pNameSpace.get(), sSection);
		if (nCount > 1)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, std::string("library settings contain more than one section ") + sSection);
		if (nCount == 0)
			pRoot->AddChild(pNameSpace, sSection);
	}

	return pDocument->SaveToString(true);
}

std::string CLibraryCommon::getDefaultSettings(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind)
{
	requireRuntimeSchemaVersion(environment, pKind);

	std::string sSettingsXML;
	if (!environment.m_pStateMachineData->getConfigurationRegistry()->getLibraryDefaultSettings(registryKey(pKind->GetSchemaType()), sSettingsXML))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREGISTERED, "no default settings for library kind " + pKind->GetSchemaType());

	return sSettingsXML;
}

std::string CLibraryCommon::getDefaultSequences(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind)
{
	std::map<std::string, std::string> sequences;
	if (environment.m_pStateMachineData.get() != nullptr) {
		for (auto& slot : environment.m_pStateMachineData->getConfigurationRegistry()->getLibrarySlots(registryKey(pKind->GetSchemaType()))) {
			if (slot.m_sDefaultResource.empty())
				continue;
			if (environment.m_pResourcePackage.get() == nullptr)
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "default slot sequences require a resource package");
			sequences.insert(std::make_pair(slot.m_sName, environment.m_pResourcePackage->readEntryUTF8String(slot.m_sDefaultResource)));
		}
	}

	return writeSequences(sequences);
}

std::map<std::string, std::string> CLibraryCommon::readItems(const std::string& sSettingsXML, const std::string& sSectionName, const std::string& sKeyAttribute)
{
	std::map<std::string, std::string> items;

	auto pDocument = parseDocument(sSettingsXML, "library settings");
	auto pNameSpace = pDocument->GetDefaultNamespace();
	auto pSection = pDocument->GetRootNode()->FindChild(pNameSpace.get(), sSectionName, false);
	if (pSection.get() == nullptr)
		return items;

	for (auto pChild : pSection->getChildren()) {
		if (pChild->GetName() != LIBRARY_ITEM)
			continue;
		std::string sKey = readAttribute(pChild.get(), pNameSpace.get(), sKeyAttribute);
		if (sKey.empty())
			continue;
		items[sKey] = readAttribute(pChild.get(), pNameSpace.get(), LIBRARY_ATTRIBUTE_VALUE);
	}

	return items;
}

std::string CLibraryCommon::stripItemSections(const std::string& sSettingsXML)
{
	auto pDocument = parseDocument(sSettingsXML, "library settings");
	auto pNameSpace = pDocument->GetDefaultNamespace();
	auto pRoot = pDocument->GetRootNode();
	pRoot->RemoveChildrenWithName(pNameSpace.get(), LIBRARY_SECTION_CUSTOM);
	pRoot->RemoveChildrenWithName(pNameSpace.get(), LIBRARY_SECTION_REQUIREMENTS);
	return pDocument->SaveToString(true);
}

std::string CLibraryCommon::writeSettings(const std::string& sParametersXML, const std::map<std::string, std::string>& customParameters, const std::map<std::string, std::string>& requirements)
{
	auto pDocument = parseDocument(sParametersXML, "library settings");
	auto pNameSpace = pDocument->GetDefaultNamespace();
	auto pRoot = pDocument->GetRootNode();
	pRoot->RemoveChildrenWithName(pNameSpace.get(), LIBRARY_SECTION_CUSTOM);
	pRoot->RemoveChildrenWithName(pNameSpace.get(), LIBRARY_SECTION_REQUIREMENTS);

	auto pCustom = pRoot->AddChild(pNameSpace, LIBRARY_SECTION_CUSTOM);
	for (auto& customParameter : customParameters) {
		auto pItem = pCustom->AddChild(pNameSpace, LIBRARY_ITEM);
		pItem->AddAttribute(pNameSpace, LIBRARY_ATTRIBUTE_NAME, customParameter.first);
		pItem->AddAttribute(pNameSpace, LIBRARY_ATTRIBUTE_VALUE, customParameter.second);
	}

	auto pRequirements = pRoot->AddChild(pNameSpace, LIBRARY_SECTION_REQUIREMENTS);
	for (auto& requirement : requirements) {
		auto pItem = pRequirements->AddChild(pNameSpace, LIBRARY_ITEM);
		pItem->AddAttribute(pNameSpace, LIBRARY_ATTRIBUTE_KEY, requirement.first);
		pItem->AddAttribute(pNameSpace, LIBRARY_ATTRIBUTE_VALUE, requirement.second);
	}

	return pDocument->SaveToString(true);
}

std::map<std::string, std::string> CLibraryCommon::readSequences(const std::string& sSequencesXML)
{
	std::map<std::string, std::string> sequences;
	if (sSequencesXML.empty())
		return sequences;

	auto pDocument = parseDocument(sSequencesXML, "library sequences");
	auto pNameSpace = pDocument->GetDefaultNamespace();
	for (auto pChild : pDocument->GetRootNode()->getChildren()) {
		if (pChild->GetName() != "Sequence")
			continue;
		std::string sSlot = readAttribute(pChild.get(), pNameSpace.get(), "slot");
		if (!AMC::COperationParameterContainer::isValidIdentifier(sSlot))
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, "invalid slot name in library sequences: " + sSlot);
		sequences[sSlot] = pChild->GetTextContent();
	}

	return sequences;
}

std::string CLibraryCommon::writeSequences(const std::map<std::string, std::string>& sequences)
{
	auto pDocument = std::make_shared<AMC::CXMLDocumentInstance>();
	pDocument->createEmptyDocument("Sequences", LIBRARY_SEQUENCES_NAMESPACE);
	auto pNameSpace = pDocument->GetDefaultNamespace();
	auto pRoot = pDocument->GetRootNode();

	for (auto& sequence : sequences) {
		auto pSequence = pRoot->AddChild(pNameSpace, "Sequence");
		pSequence->AddAttribute(pNameSpace, "slot", sequence.first);
		pSequence->SetTextContent(sequence.second);
	}

	return pDocument->SaveToString(true);
}

void CLibraryCommon::checkCustomParameterName(const std::string& sName)
{
	if ((sName.length() > LIBRARY_MAXITEMNAMELENGTH) || !AMC::COperationParameterContainer::isValidIdentifier(sName))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPARAMETERNAME, sName);
}

void CLibraryCommon::checkRequirementKey(const std::string& sKey)
{
	if (sKey.empty() || (sKey.length() > LIBRARY_MAXITEMNAMELENGTH))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPARAMETERNAME, sKey);

	for (char cChar : sKey) {
		bool bValid = ((cChar >= 'a') && (cChar <= 'z')) || ((cChar >= 'A') && (cChar <= 'Z')) || ((cChar >= '0') && (cChar <= '9')) || (cChar == '_') || (cChar == '.') || (cChar == '-');
		if (!bValid)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPARAMETERNAME, sKey);
	}
}

void CLibraryCommon::checkItemValue(const std::string& sValue)
{
	if (sValue.length() > LIBRARY_MAXITEMVALUELENGTH)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "library parameter value is too long");
}

std::string CLibraryCommon::checkVersionName(const std::string& sName)
{
	std::string sTrimmedName = AMCCommon::CUtils::trimString(sName);
	if (sTrimmedName.empty())
		sTrimmedName = "Changed at " + AMCCommon::CChrono().getUTCTimeInISO8601();
	if (sTrimmedName.length() > LIBRARY_MAXVERSIONNAMELENGTH)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDCONFIGURATIONVERSIONNAME, "library version name is too long: " + sTrimmedName);
	return sTrimmedName;
}

AMC::sLibrarySlot CLibraryCommon::findSlot(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, const std::string& sSlotName)
{
	if (environment.m_pStateMachineData.get() != nullptr) {
		for (auto& slot : environment.m_pStateMachineData->getConfigurationRegistry()->getLibrarySlots(registryKey(pKind->GetSchemaType()))) {
			if (slot.m_sName == sSlotName)
				return slot;
		}
	}

	throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYSLOTNOTFOUND, pKind->GetSchemaType() + "/" + sSlotName);
}

AMC::POperationSequence CLibraryCommon::parseSlotSequence(const sLibraryEnvironment& environment, const AMC::sLibrarySlot& slot, const std::string& sSequenceXML)
{
	AMC::POperationSequence pSequence;
	try {
		pSequence = AMC::COperationSequence::parseFromXMLString(sSequenceXML, AMC::eOperationSequenceOrigin::Document);
	}
	catch (std::exception& e) {
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, "invalid sequence for slot " + slot.m_sName + ": " + e.what());
	}
	pSequence->setName(slot.m_sName);

	if (environment.m_pOperationSequenceHandler.get() != nullptr) {
		auto pRegistry = environment.m_pOperationSequenceHandler->findRegistry(slot.m_sStateMachine, false);
		if (pRegistry.get() != nullptr) {
			auto pResult = pRegistry->validateSequence(pSequence);
			if (!pResult->isValid())
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, "sequence for slot " + slot.m_sName + " is invalid: " + pResult->getSummary(false));
		}
	}

	return pSequence;
}

sLibraryContent CLibraryCommon::transferContent(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntryVersion pSource, const std::string& sChangeBaseUUID, LibMCData::PLibraryEntry pEntry, const sLibraryContent& baseContent, uint32_t nRuntimeSchemaVersion, uint32_t* pChangedCount)
{
	uint32_t nSourceSchemaVersion = pSource->GetSchemaVersion();
	if (nSourceSchemaVersion > nRuntimeSchemaVersion) {
		uint32_t nMinReaderVersion = getMinReaderVersion(pKind, nSourceSchemaVersion);
		if (nMinReaderVersion > nRuntimeSchemaVersion)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREADABLE, pKind->GetSchemaType() + " v" + std::to_string(nSourceSchemaVersion) + " requires at least schema v" + std::to_string(nMinReaderVersion));
	}

	std::vector<AMC::sConfigurationMigrationStep> steps;
	if ((nSourceSchemaVersion < nRuntimeSchemaVersion) && (environment.m_pStateMachineData.get() != nullptr))
		steps = environment.m_pStateMachineData->getConfigurationRegistry()->getMigrationSteps(registryKey(pKind->GetSchemaType()), nSourceSchemaVersion, nRuntimeSchemaVersion);

	LibMCData::PLibraryEntryVersion pChangeBase;
	if (!sChangeBaseUUID.empty()) {
		pChangeBase = pEntry->FindVersion(sChangeBaseUUID);
		if (pChangeBase.get() == nullptr)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYVERSIONNOTFOUND, sChangeBaseUUID);
	}

	sLibraryContent result;
	std::vector<std::string> transferredPaths;
	result.m_sSettingsXML = AMC::CConfigurationLineage::transferLeaves(pSource->GetSettingsXML(), (pChangeBase.get() != nullptr) ? pChangeBase->GetSettingsXML() : "", baseContent.m_sSettingsXML, steps, transferredPaths);

	auto sourceSequences = readSequences(pSource->GetSequencesXML());
	auto targetSequences = readSequences(baseContent.m_sSequencesXML);
	std::map<std::string, std::string> changeBaseSequences;
	if (pChangeBase.get() != nullptr)
		changeBaseSequences = readSequences(pChangeBase->GetSequencesXML());

	uint32_t nChangedSequences = 0;
	for (auto& sourceSequence : sourceSequences) {
		if (pChangeBase.get() != nullptr) {
			auto iBase = changeBaseSequences.find(sourceSequence.first);
			if ((iBase != changeBaseSequences.end()) && (iBase->second == sourceSequence.second))
				continue;
		}

		auto iTarget = targetSequences.find(sourceSequence.first);
		if ((iTarget == targetSequences.end()) || (iTarget->second != sourceSequence.second)) {
			targetSequences[sourceSequence.first] = sourceSequence.second;
			nChangedSequences++;
		}
	}
	result.m_sSequencesXML = writeSequences(targetSequences);

	if (pChangedCount != nullptr)
		*pChangedCount = (uint32_t)transferredPaths.size() + nChangedSequences;

	return result;
}

sResolvedLibraryVersion CLibraryCommon::resolveRuntimeVersion(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry, bool bPersist, bool bReleasedOnly, const std::string& sUserUUID)
{
	uint32_t nRuntimeSchemaVersion = requireRuntimeSchemaVersion(environment, pKind);

	std::map<std::string, LibMCData::PLibraryEntryVersion> versionsByUUID;
	std::map<uint32_t, uint32_t> minReaderVersions;
	std::vector<AMC::sLineageVersion> lineageVersions;
	{
		auto pIterator = pEntry->ListVersions();
		while (pIterator->MoveNext()) {
			auto pVersion = pIterator->GetCurrent();
			if (bReleasedOnly && !pVersion->IsReleased())
				continue;

			uint32_t nSchemaVersion = pVersion->GetSchemaVersion();
			auto iMinReader = minReaderVersions.find(nSchemaVersion);
			if (iMinReader == minReaderVersions.end())
				iMinReader = minReaderVersions.insert(std::make_pair(nSchemaVersion, getMinReaderVersion(pKind, nSchemaVersion))).first;

			AMC::sLineageVersion lineageVersion;
			lineageVersion.m_sUUID = pVersion->GetUUID();
			lineageVersion.m_sParentUUID = pVersion->GetParentUUID();
			lineageVersion.m_sElevatedFromUUID = pVersion->GetElevatedFromUUID();
			lineageVersion.m_nSchemaVersion = nSchemaVersion;
			lineageVersion.m_nMinReaderVersion = iMinReader->second;
			lineageVersion.m_nVersionNumber = pVersion->GetVersionNumber();
			lineageVersions.push_back(lineageVersion);

			versionsByUUID.insert(std::make_pair(lineageVersion.m_sUUID, pVersion));
		}
	}

	auto findVersion = [&versionsByUUID](const std::string& sUUID) -> LibMCData::PLibraryEntryVersion {
		auto iIter = versionsByUUID.find(sUUID);
		if (iIter == versionsByUUID.end())
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYVERSIONNOTFOUND, sUUID);
		return iIter->second;
	};

	std::string sHeadUUID = bReleasedOnly ? pEntry->GetReleasedVersionUUID(nRuntimeSchemaVersion) : pEntry->GetBranchHeadUUID(nRuntimeSchemaVersion);
	auto plan = AMC::CConfigurationLineage::planBranchOpening(nRuntimeSchemaVersion, sHeadUUID, lineageVersions);

	// Released versions are only ever created by an explicit release, so released-only resolution never writes.
	bool bWrite = bPersist && !bReleasedOnly;
	auto pRuntimeXSD = requireRuntimeXSD(environment, pKind);

	sResolvedLibraryVersion resolved;

	auto storeContent = [&](const std::string& sParentUUID, const std::string& sElevatedFromUUID, const std::string& sName) {
		if (!bWrite)
			return;
		resolved.m_pVersion = pEntry->CreateVersion(pRuntimeXSD->GetUUID(), sParentUUID, "", sElevatedFromUUID, sName, resolved.m_Content.m_sSettingsXML, resolved.m_Content.m_sSequencesXML, sUserUUID, false, true);
		resolved.m_pSourceVersion = nullptr;
		resolved.m_bCreatedVersion = true;
	};

	switch (plan.m_Action) {
	case AMC::eLineageAction::UseHead:
	case AMC::eLineageAction::AdoptAsHead: {
		std::string sVersionUUID = (plan.m_Action == AMC::eLineageAction::UseHead) ? sHeadUUID : plan.m_sSourceUUID;
		resolved.m_pVersion = findVersion(sVersionUUID);
		resolved.m_Content.m_sSettingsXML = resolved.m_pVersion->GetSettingsXML();
		resolved.m_Content.m_sSequencesXML = resolved.m_pVersion->GetSequencesXML();
		if (bWrite && (plan.m_Action == AMC::eLineageAction::AdoptAsHead))
			pEntry->SetBranchHead(nRuntimeSchemaVersion, sVersionUUID);
		return resolved;
	}

	case AMC::eLineageAction::UseDefaults:
		if (bReleasedOnly)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYNORELEASEDVERSION, pEntry->GetName());
		resolved.m_Content.m_sSettingsXML = getDefaultSettings(environment, pKind);
		resolved.m_Content.m_sSequencesXML = getDefaultSequences(environment, pKind);
		storeContent("", "", "Created from defaults");
		return resolved;

	case AMC::eLineageAction::ElevateIntoDefaults:
	case AMC::eLineageAction::DeriveIntoDefaults: {
		auto pSource = findVersion(plan.m_sSourceUUID);
		sLibraryContent defaults;
		defaults.m_sSettingsXML = getDefaultSettings(environment, pKind);
		defaults.m_sSequencesXML = getDefaultSequences(environment, pKind);

		resolved.m_Content = transferContent(environment, pKind, pSource, "", pEntry, defaults, nRuntimeSchemaVersion, nullptr);
		resolved.m_pSourceVersion = pSource;

		bool bElevate = (plan.m_Action == AMC::eLineageAction::ElevateIntoDefaults);
		storeContent("", pSource->GetUUID(), (bElevate ? "Elevated version " : "Derived from version ") + std::to_string(pSource->GetVersionNumber()) + " of schema v" + std::to_string(pSource->GetSchemaVersion()));
		return resolved;
	}

	case AMC::eLineageAction::ElevateIntoHead: {
		auto pHead = findVersion(sHeadUUID);
		auto pSource = findVersion(plan.m_sSourceUUID);

		sLibraryContent headContent;
		headContent.m_sSettingsXML = pHead->GetSettingsXML();
		headContent.m_sSequencesXML = pHead->GetSequencesXML();

		uint32_t nChangedCount = 0;
		auto transferred = transferContent(environment, pKind, pSource, plan.m_sChangeBaseUUID, pEntry, headContent, nRuntimeSchemaVersion, &nChangedCount);
		if (nChangedCount == 0) {
			resolved.m_pVersion = pHead;
			resolved.m_Content = headContent;
			return resolved;
		}

		resolved.m_Content = transferred;
		resolved.m_pSourceVersion = pSource;
		storeContent(pHead->GetUUID(), pSource->GetUUID(), "Elevated version " + std::to_string(pSource->GetVersionNumber()) + " of schema v" + std::to_string(pSource->GetSchemaVersion()) + " (" + std::to_string(nChangedCount) + " changed)");
		return resolved;
	}

	default:
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "invalid library lineage plan");
	}
}

sResolvedLibraryVersion CLibraryCommon::resolveSpecificVersion(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry, const std::string& sVersionUUID)
{
	uint32_t nRuntimeSchemaVersion = requireRuntimeSchemaVersion(environment, pKind);

	auto pVersion = pEntry->FindVersion(sVersionUUID);
	if (pVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYVERSIONNOTFOUND, sVersionUUID);

	sResolvedLibraryVersion resolved;
	if (pVersion->GetSchemaVersion() == nRuntimeSchemaVersion) {
		resolved.m_pVersion = pVersion;
		resolved.m_Content.m_sSettingsXML = pVersion->GetSettingsXML();
		resolved.m_Content.m_sSequencesXML = pVersion->GetSequencesXML();
		return resolved;
	}

	sLibraryContent defaults;
	defaults.m_sSettingsXML = getDefaultSettings(environment, pKind);
	defaults.m_sSequencesXML = getDefaultSequences(environment, pKind);
	resolved.m_Content = transferContent(environment, pKind, pVersion, "", pEntry, defaults, nRuntimeSchemaVersion, nullptr);
	resolved.m_pSourceVersion = pVersion;
	return resolved;
}

void CLibraryCommon::loadIntoMachine(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry, const sResolvedLibraryVersion& resolved)
{
	if (environment.m_pStateMachineData.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "library entries can not be loaded in this environment");
	if (pEntry->IsArchived())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYARCHIVED, pEntry->GetName());

	std::string sSchemaType = pKind->GetSchemaType();
	std::string sKey = registryKey(sSchemaType);
	auto pConfigurationRegistry = environment.m_pStateMachineData->getConfigurationRegistry();
	const auto& settingsXML = resolved.m_Content.m_sSettingsXML;

	for (auto& requirement : readItems(settingsXML, LIBRARY_SECTION_REQUIREMENTS, LIBRARY_ATTRIBUTE_KEY)) {
		std::string sCapability;
		if (!pConfigurationRegistry->getCapability(requirement.first, sCapability))
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYREQUIREMENTNOTMET, pEntry->GetName() + " requires " + requirement.first + " = " + requirement.second + ", the machine does not declare " + requirement.first);
		if (sCapability != requirement.second)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYREQUIREMENTNOTMET, pEntry->GetName() + " requires " + requirement.first + " = " + requirement.second + ", the machine has " + sCapability);
	}

	auto pVersion = (resolved.m_pVersion.get() != nullptr) ? resolved.m_pVersion : resolved.m_pSourceVersion;
	if (pVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYVERSIONNOTFOUND, pEntry->GetName());

	// Parse and validate everything before the first change to the machine.
	auto slots = pConfigurationRegistry->getLibrarySlots(sKey);
	auto sequences = readSequences(resolved.m_Content.m_sSequencesXML);
	std::string sTimestamp = AMCCommon::CChrono().getUTCTimeInISO8601();
	std::vector<std::pair<AMC::sLibrarySlot, AMC::POperationSequence>> slotSequences;
	for (auto& slot : slots) {
		std::string sSequenceXML;
		auto iSequence = sequences.find(slot.m_sName);
		if (iSequence != sequences.end())
			sSequenceXML = iSequence->second;
		else if (!slot.m_sDefaultResource.empty() && (environment.m_pResourcePackage.get() != nullptr))
			sSequenceXML = environment.m_pResourcePackage->readEntryUTF8String(slot.m_sDefaultResource);

		if (sSequenceXML.empty()) {
			if (slot.m_bRequired)
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYSLOTNOTFOUND, pEntry->GetName() + " has no sequence for required slot " + slot.m_sName);
			slotSequences.push_back(std::make_pair(slot, nullptr));
			continue;
		}

		auto pSequence = parseSlotSequence(environment, slot, sSequenceXML);
		slotSequences.push_back(std::make_pair(slot, pSequence->createPublishedCopy(pVersion->GetVersionNumber(), pVersion->GetUUID(), AMC::eOperationSequenceOrigin::Document, sTimestamp, pVersion->GetUserUUID())));
	}

	auto customValues = readItems(settingsXML, LIBRARY_SECTION_CUSTOM, LIBRARY_ATTRIBUTE_NAME);
	for (auto& customValue : customValues)
		checkCustomParameterName(customValue.first);

	CMachineConfigurationType::applyDocumentToParameters(environment.m_pStateMachineData, sSchemaType, settingsXML, "library entry " + pEntry->GetName() + " version " + std::to_string(pVersion->GetVersionNumber()));

	std::set<std::string> stateMachines;
	for (auto& slotSequence : slotSequences) {
		stateMachines.insert(slotSequence.first.m_sStateMachine);
		if (environment.m_pOperationSequenceHandler.get() == nullptr)
			continue;
		auto pRegistry = environment.m_pOperationSequenceHandler->findRegistry(slotSequence.first.m_sStateMachine, true);
		if (slotSequence.second.get() != nullptr)
			pRegistry->pinSequence(slotSequence.first.m_sName, slotSequence.second);
		else
			pRegistry->unpinSequence(slotSequence.first.m_sName);
	}

	if (environment.m_pOperationSequenceHandler.get() != nullptr) {
		for (auto& sStateMachine : stateMachines)
			environment.m_pOperationSequenceHandler->findRegistry(sStateMachine, true)->setCustomValues(customValues);
	}

	AMC::sLoadedLibraryEntry loadedEntry;
	loadedEntry.m_sEntryUUID = pEntry->GetUUID();
	loadedEntry.m_sEntryName = pEntry->GetName();
	loadedEntry.m_sVersionUUID = pVersion->GetUUID();
	loadedEntry.m_sVersionName = pVersion->GetName();
	loadedEntry.m_nVersionNumber = pVersion->GetVersionNumber();
	loadedEntry.m_nSchemaVersion = pVersion->GetSchemaVersion();
	loadedEntry.m_bMigratedInMemory = (resolved.m_pVersion.get() == nullptr);
	loadedEntry.m_sSettingsXML = settingsXML;
	loadedEntry.m_sSequencesXML = resolved.m_Content.m_sSequencesXML;
	pConfigurationRegistry->setLoadedEntry(sKey, loadedEntry);
}

void CLibraryCommon::unloadFromMachine(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind)
{
	if (environment.m_pStateMachineData.get() == nullptr)
		return;

	std::string sKey = registryKey(pKind->GetSchemaType());
	auto pConfigurationRegistry = environment.m_pStateMachineData->getConfigurationRegistry();

	if (environment.m_pOperationSequenceHandler.get() != nullptr) {
		std::set<std::string> stateMachines;
		for (auto& slot : pConfigurationRegistry->getLibrarySlots(sKey)) {
			stateMachines.insert(slot.m_sStateMachine);
			auto pRegistry = environment.m_pOperationSequenceHandler->findRegistry(slot.m_sStateMachine, false);
			if (pRegistry.get() != nullptr)
				pRegistry->unpinSequence(slot.m_sName);
		}

		for (auto& sStateMachine : stateMachines) {
			auto pRegistry = environment.m_pOperationSequenceHandler->findRegistry(sStateMachine, false);
			if (pRegistry.get() != nullptr)
				pRegistry->setCustomValues({});
		}
	}

	pConfigurationRegistry->clearLoadedEntry(sKey);
}

std::string CLibraryCommon::exportPackage(LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry, LibMCData::PLibraryEntryVersion pVersion)
{
	auto pDocument = std::make_shared<AMC::CXMLDocumentInstance>();
	pDocument->createEmptyDocument("libraryentry", LIBRARY_PACKAGE_NAMESPACE);
	auto pNameSpace = pDocument->GetDefaultNamespace();
	auto pRoot = pDocument->GetRootNode();

	pRoot->AddAttribute(pNameSpace, "schematype", pKind->GetSchemaType());
	pRoot->AddAttribute(pNameSpace, "entryuuid", pEntry->GetUUID());
	pRoot->AddAttribute(pNameSpace, "name", pEntry->GetName());
	pRoot->AddAttribute(pNameSpace, "description", pEntry->GetDescription());
	pRoot->AddAttribute(pNameSpace, "schemaversion", std::to_string(pVersion->GetSchemaVersion()));
	pRoot->AddAttribute(pNameSpace, "versionuuid", pVersion->GetUUID());
	pRoot->AddAttribute(pNameSpace, "versionnumber", std::to_string(pVersion->GetVersionNumber()));
	pRoot->AddAttribute(pNameSpace, "versionname", pVersion->GetName());
	pRoot->AddAttribute(pNameSpace, "timestamp", pVersion->GetTimestamp());

	pRoot->AddChild(pNameSpace, "settings")->SetTextContent(pVersion->GetSettingsXML());
	pRoot->AddChild(pNameSpace, "sequences")->SetTextContent(pVersion->GetSequencesXML());

	return pDocument->SaveToString(true);
}

std::string CLibraryCommon::createSnapshot(const sLibraryEnvironment& environment)
{
	if ((environment.m_pDataModel.get() == nullptr) || (environment.m_pStateMachineData.get() == nullptr))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "configuration snapshots are not available in this environment");

	auto pConfigurationRegistry = environment.m_pStateMachineData->getConfigurationRegistry();

	AMC::CJSONWriter writer;
	writer.addString("timestamp", AMCCommon::CChrono().getUTCTimeInISO8601());

	AMC::CJSONWriterArray configurations(writer);
	auto pTypeIterator = environment.m_pDataModel->ListRegisteredConfigurationTypes();
	while (pTypeIterator->MoveNext()) {
		auto pType = pTypeIterator->GetCurrent();
		std::string sSchemaType = pType->GetSchemaType();

		uint32_t nRuntimeSchemaVersion = pConfigurationRegistry->getRuntimeSchemaVersion(sSchemaType);
		LibMCData::PMachineConfigurationVersion pVersion;
		if (nRuntimeSchemaVersion != 0) {
			std::string sHeadUUID = pType->GetBranchHeadUUID(nRuntimeSchemaVersion);
			if (!sHeadUUID.empty())
				pVersion = pType->FindConfigurationVersionByUUID(sHeadUUID);
		}
		else {
			pVersion = pType->GetActiveConfigurationVersion();
		}

		AMC::CJSONWriterObject configuration(writer);
		configuration.addString("schematype", sSchemaType);
		configuration.addString("name", pType->GetName());
		if (pVersion.get() != nullptr) {
			configuration.addString("versionuuid", pVersion->GetVersionUUID());
			configuration.addInteger("versionnumber", pVersion->GetNumericVersion());
			configuration.addInteger("schemaversion", pVersion->GetSchemaVersion());
		}
		else {
			configuration.addNull("versionuuid");
		}
		configurations.addObject(configuration);
	}
	writer.addArray("configurations", configurations);

	AMC::CJSONWriterArray library(writer);
	for (auto& loadedEntry : pConfigurationRegistry->getLoadedEntries()) {
		std::string sSchemaType;
		if (!AMC::CConfigurationRegistry::isLibraryKey(loadedEntry.first, sSchemaType))
			continue;

		AMC::CJSONWriterObject entry(writer);
		entry.addString("schematype", sSchemaType);
		entry.addString("entryuuid", loadedEntry.second.m_sEntryUUID);
		entry.addString("entryname", loadedEntry.second.m_sEntryName);
		entry.addString("versionuuid", loadedEntry.second.m_sVersionUUID);
		entry.addString("versionname", loadedEntry.second.m_sVersionName);
		entry.addInteger("versionnumber", loadedEntry.second.m_nVersionNumber);
		entry.addInteger("schemaversion", loadedEntry.second.m_nSchemaVersion);
		entry.addBool("migratedinmemory", loadedEntry.second.m_bMigratedInMemory);
		library.addObject(entry);
	}
	writer.addArray("library", library);

	AMC::CJSONWriterObject capabilities(writer);
	for (auto& capability : pConfigurationRegistry->getCapabilities())
		capabilities.addString(capability.first, capability.second);
	writer.addObject("capabilities", capabilities);

	return writer.saveToString();
}
