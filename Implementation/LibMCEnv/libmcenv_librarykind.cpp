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

#include "libmcenv_librarykind.hpp"
#include "libmcenv_libraryentry.hpp"
#include "libmcenv_librarygroup.hpp"
#include "libmcenv_machineconfigurationtype.hpp"
#include "libmcenv_interfaceexception.hpp"

#include "amc_configurationlineage.hpp"
#include "amc_operationtypes.hpp"
#include "amc_xmldocument.hpp"
#include "amc_xmldocumentnode.hpp"
#include "amc_xmldocumentattribute.hpp"
#include "common_utils.hpp"

#define LIBRARYKIND_PACKAGE_NAMESPACE "http://schemas.autodesk.com/amc/libraryentry/2026"

using namespace LibMCEnv::Impl;

namespace {

	void checkSettingsPath(const std::string& sPath)
	{
		size_t nStart = 0;
		while (nStart <= sPath.length()) {
			auto nSeparator = sPath.find('/', nStart);
			auto sSegment = (nSeparator == std::string::npos) ? sPath.substr(nStart) : sPath.substr(nStart, nSeparator - nStart);
			if (sSegment.empty() || !AMC::CXMLDocumentNodeInstance::checkXMLNodeName(sSegment))
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "invalid library settings path: " + sPath);
			if (nSeparator == std::string::npos)
				break;
			nStart = nSeparator + 1;
		}
	}

	std::string readPackageAttribute(AMC::CXMLDocumentNodeInstance* pNode, AMC::CXMLDocumentNameSpace* pNameSpace, const std::string& sName)
	{
		auto pAttribute = pNode->FindAttribute(pNameSpace, sName, false);
		if (pAttribute.get() == nullptr)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, "library package has no attribute " + sName);
		return pAttribute->getValue();
	}

}

CLibraryKind::CLibraryKind(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind)
	: m_Environment(environment), m_pKind(pKind)
{
	if (pKind.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
}

CLibraryKind::~CLibraryKind()
{
}

const sLibraryEnvironment& CLibraryKind::getEnvironment()
{
	return m_Environment;
}

LibMCData::PLibraryKind CLibraryKind::getDataKind()
{
	return m_pKind;
}

AMC::PConfigurationRegistry CLibraryKind::getRegistry()
{
	if (m_Environment.m_pStateMachineData.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "library registry is not available in this environment");
	return m_Environment.m_pStateMachineData->getConfigurationRegistry();
}

LibMCData::PLibraryEntry CLibraryKind::findEntryInternal(const std::string& sEntryUUID)
{
	if (!AMCCommon::CUtils::stringIsUUIDString(sEntryUUID))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYNOTFOUND, sEntryUUID);

	auto pEntry = m_pKind->FindEntry(sEntryUUID);
	if (pEntry.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYNOTFOUND, sEntryUUID);
	return pEntry;
}

std::vector<AMC::sLibrarySlot> CLibraryKind::getSlots()
{
	return getRegistry()->getLibrarySlots(CLibraryCommon::registryKey(m_pKind->GetSchemaType()));
}

void CLibraryKind::addMigrationStep(const AMC::sConfigurationMigrationStep& step)
{
	getRegistry()->addMigrationStep(CLibraryCommon::registryKey(m_pKind->GetSchemaType()), step);
}

std::string CLibraryKind::GetUUID()
{
	return m_pKind->GetUUID();
}

std::string CLibraryKind::GetSchemaType()
{
	return m_pKind->GetSchemaType();
}

std::string CLibraryKind::GetName()
{
	return m_pKind->GetName();
}

bool CLibraryKind::EnsureXSDVersion(const std::string& sXSDString, const LibMCEnv_uint32 nSchemaVersion, const LibMCEnv_uint32 nMinReaderVersion, const std::string& sDefaultSettingsXML)
{
	if (nSchemaVersion == 0)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "library schema version must be larger than 0");

	std::string sSettingsXML = CLibraryCommon::normalizeSettings(sDefaultSettingsXML);

	bool bRegistered = false;
	if (m_pKind->FindXSDBySchemaVersion(nSchemaVersion).get() == nullptr) {
		m_pKind->RegisterXSD(sXSDString, nSchemaVersion, nMinReaderVersion);
		bRegistered = true;
	}

	std::string sKey = CLibraryCommon::registryKey(m_pKind->GetSchemaType());
	auto pRegistry = getRegistry();
	pRegistry->setLibraryDefaultSettings(sKey, sSettingsXML);
	pRegistry->setRuntimeSchemaVersion(sKey, nSchemaVersion);

	return bRegistered;
}

bool CLibraryKind::EnsureXSDVersionFromParameterDefaults(const std::string& sXSDString, const LibMCEnv_uint32 nSchemaVersion, const LibMCEnv_uint32 nMinReaderVersion)
{
	std::string sDefaultSettingsXML = CMachineConfigurationType::buildDocumentFromParameterDefaults(m_Environment.m_pStateMachineData, m_pKind->GetSchemaType(), m_pKind->GetName(), sXSDString, nSchemaVersion);
	return EnsureXSDVersion(sXSDString, nSchemaVersion, nMinReaderVersion, sDefaultSettingsXML);
}

LibMCEnv_uint32 CLibraryKind::GetRuntimeSchemaVersion()
{
	return CLibraryCommon::getRuntimeSchemaVersion(m_Environment, m_pKind);
}

void CLibraryKind::AddMoveMigrationStep(const LibMCEnv_uint32 nTargetSchemaVersion, const std::string& sFromPath, const std::string& sToPath)
{
	checkSettingsPath(sFromPath);
	checkSettingsPath(sToPath);

	AMC::sConfigurationMigrationStep step;
	step.m_nTargetSchemaVersion = nTargetSchemaVersion;
	step.m_Type = AMC::eConfigurationMigrationStepType::Move;
	step.m_sPath = sFromPath;
	step.m_sTargetPath = sToPath;
	addMigrationStep(step);
}

void CLibraryKind::AddLinearConversionMigrationStep(const LibMCEnv_uint32 nTargetSchemaVersion, const std::string& sPath, const LibMCEnv_double dFactor, const LibMCEnv_double dOffset)
{
	checkSettingsPath(sPath);

	AMC::sConfigurationMigrationStep step;
	step.m_nTargetSchemaVersion = nTargetSchemaVersion;
	step.m_Type = AMC::eConfigurationMigrationStepType::LinearConversion;
	step.m_sPath = sPath;
	step.m_dFactor = dFactor;
	step.m_dOffset = dOffset;
	addMigrationStep(step);
}

void CLibraryKind::RegisterSlot(const std::string& sSlotName, const std::string& sStateMachine, const bool bRequired, const std::string& sDefaultResourceName)
{
	if (!AMC::COperationParameterContainer::isValidIdentifier(sSlotName))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "invalid library slot name: " + sSlotName);
	if (!AMC::COperationParameterContainer::isValidIdentifier(sStateMachine))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "invalid state machine name: " + sStateMachine);

	if (!sDefaultResourceName.empty()) {
		if (m_Environment.m_pResourcePackage.get() == nullptr)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "default slot sequences require a resource package");
		m_Environment.m_pResourcePackage->findEntryByName(sDefaultResourceName, true);
	}

	AMC::sLibrarySlot slot;
	slot.m_sName = sSlotName;
	slot.m_sStateMachine = sStateMachine;
	slot.m_bRequired = bRequired;
	slot.m_sDefaultResource = sDefaultResourceName;
	getRegistry()->registerLibrarySlot(CLibraryCommon::registryKey(m_pKind->GetSchemaType()), slot);
}

LibMCEnv_uint32 CLibraryKind::GetSlotCount()
{
	return (LibMCEnv_uint32)getSlots().size();
}

std::string CLibraryKind::GetSlotName(const LibMCEnv_uint32 nIndex)
{
	auto slots = getSlots();
	if (nIndex >= slots.size())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "index out of range: " + std::to_string(nIndex));
	return slots[nIndex].m_sName;
}

std::string CLibraryKind::GetSlotStateMachine(const std::string& sSlotName)
{
	return CLibraryCommon::findSlot(m_Environment, m_pKind, sSlotName).m_sStateMachine;
}

std::string CLibraryKind::CreateGroup(const std::string& sName, const LibMCEnv_int64 nSortOrder)
{
	return m_pKind->CreateGroup(sName, nSortOrder)->GetUUID();
}

void CLibraryKind::UpdateGroup(const std::string& sGroupUUID, const std::string& sName, const LibMCEnv_int64 nSortOrder)
{
	m_pKind->UpdateGroup(sGroupUUID, sName, nSortOrder);
}

void CLibraryKind::DeleteGroup(const std::string& sGroupUUID)
{
	m_pKind->DeleteGroup(sGroupUUID);
}

ILibraryGroupIterator* CLibraryKind::ListGroups()
{
	return new CLibraryGroupIterator(m_pKind->ListGroups());
}

ILibraryEntry* CLibraryKind::CreateEntry(const std::string& sName, const std::string& sDescription, const std::string& sGroupUUID, const std::string& sUserUUID)
{
	auto pRuntimeXSD = CLibraryCommon::requireRuntimeXSD(m_Environment, m_pKind);
	std::string sSettingsXML = CLibraryCommon::getDefaultSettings(m_Environment, m_pKind);
	std::string sSequencesXML = CLibraryCommon::getDefaultSequences(m_Environment, m_pKind);

	auto pEntry = m_pKind->CreateEntry("", sName, sDescription, sGroupUUID, sUserUUID);
	pEntry->CreateVersion(pRuntimeXSD->GetUUID(), "", "", "", "Created", sSettingsXML, sSequencesXML, sUserUUID, false, true);

	return new CLibraryEntry(m_Environment, m_pKind, pEntry);
}

ILibraryEntry* CLibraryKind::DuplicateEntry(const std::string& sSourceEntryUUID, const std::string& sName, const std::string& sUserUUID)
{
	auto pRuntimeXSD = CLibraryCommon::requireRuntimeXSD(m_Environment, m_pKind);
	auto pSourceEntry = findEntryInternal(sSourceEntryUUID);
	auto resolved = CLibraryCommon::resolveRuntimeVersion(m_Environment, m_pKind, pSourceEntry, false, false, sUserUUID);
	auto pSourceVersion = (resolved.m_pVersion.get() != nullptr) ? resolved.m_pVersion : resolved.m_pSourceVersion;

	std::string sVersionName = "Duplicated from " + pSourceEntry->GetName();
	if (pSourceVersion.get() != nullptr)
		sVersionName += " version " + std::to_string(pSourceVersion->GetVersionNumber());

	auto pEntry = m_pKind->CreateEntry("", sName, pSourceEntry->GetDescription(), pSourceEntry->GetGroupUUID(), sUserUUID);
	pEntry->CreateVersion(pRuntimeXSD->GetUUID(), "", "", "", CLibraryCommon::checkVersionName(sVersionName), resolved.m_Content.m_sSettingsXML, resolved.m_Content.m_sSequencesXML, sUserUUID, false, true);

	return new CLibraryEntry(m_Environment, m_pKind, pEntry);
}

ILibraryEntry* CLibraryKind::FindEntry(const std::string& sEntryUUID)
{
	if (!AMCCommon::CUtils::stringIsUUIDString(sEntryUUID))
		return nullptr;

	auto pEntry = m_pKind->FindEntry(sEntryUUID);
	if (pEntry.get() == nullptr)
		return nullptr;

	return new CLibraryEntry(m_Environment, m_pKind, pEntry);
}

ILibraryEntryIterator* CLibraryKind::ListEntries(const bool bIncludeArchived)
{
	auto pResult = std::make_unique<CLibraryEntryIterator>();

	auto pIterator = m_pKind->ListEntries();
	while (pIterator->MoveNext()) {
		auto pEntry = pIterator->GetCurrent();
		if (bIncludeArchived || !pEntry->IsArchived())
			pResult->addEntry(std::make_shared<CLibraryEntry>(m_Environment, m_pKind, pEntry));
	}

	return pResult.release();
}

ILibraryEntry* CLibraryKind::ImportEntry(const std::string& sPackageXML, const std::string& sUserUUID)
{
	uint32_t nRuntimeSchemaVersion = CLibraryCommon::requireRuntimeSchemaVersion(m_Environment, m_pKind);
	auto pRuntimeXSD = CLibraryCommon::requireRuntimeXSD(m_Environment, m_pKind);

	auto pDocument = std::make_shared<AMC::CXMLDocumentInstance>();
	try {
		pDocument->parseXMLString(sPackageXML);
	}
	catch (std::exception& e) {
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, e.what());
	}

	auto pNameSpace = pDocument->GetDefaultNamespace();
	auto pRoot = pDocument->GetRootNode();
	if ((pNameSpace.get() == nullptr) || (pNameSpace->getNameSpaceName() != LIBRARYKIND_PACKAGE_NAMESPACE) || (pRoot->GetName() != "libraryentry"))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, "not a library entry package");

	std::string sSchemaType = readPackageAttribute(pRoot.get(), pNameSpace.get(), "schematype");
	if (sSchemaType != m_pKind->GetSchemaType())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, "package is of kind " + sSchemaType + ", expected " + m_pKind->GetSchemaType());

	std::string sEntryUUID = readPackageAttribute(pRoot.get(), pNameSpace.get(), "entryuuid");
	if (!AMCCommon::CUtils::stringIsNonEmptyUUIDString(sEntryUUID))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, "invalid entry UUID in package: " + sEntryUUID);
	sEntryUUID = AMCCommon::CUtils::normalizeUUIDString(sEntryUUID);

	std::string sName = readPackageAttribute(pRoot.get(), pNameSpace.get(), "name");
	std::string sDescription = readPackageAttribute(pRoot.get(), pNameSpace.get(), "description");

	uint32_t nPackageSchemaVersion = 0;
	std::string sPackageVersionNumber;
	try {
		nPackageSchemaVersion = (uint32_t)std::stoul(readPackageAttribute(pRoot.get(), pNameSpace.get(), "schemaversion"));
		sPackageVersionNumber = std::to_string(std::stoul(readPackageAttribute(pRoot.get(), pNameSpace.get(), "versionnumber")));
	}
	catch (std::logic_error&) {
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, "invalid version information in package");
	}
	if (nPackageSchemaVersion == 0)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPACKAGE, "invalid schema version in package");

	if (nPackageSchemaVersion > nRuntimeSchemaVersion) {
		auto pPackageXSD = m_pKind->FindXSDBySchemaVersion(nPackageSchemaVersion);
		if ((pPackageXSD.get() == nullptr) || (pPackageXSD->GetMinReaderVersion() > nRuntimeSchemaVersion))
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREADABLE, m_pKind->GetSchemaType() + " v" + std::to_string(nPackageSchemaVersion));
	}

	std::string sPackageSettingsXML = CLibraryCommon::normalizeSettings(pRoot->FindChild(pNameSpace.get(), "settings", true)->GetTextContent());
	auto packageSequences = CLibraryCommon::readSequences(pRoot->FindChild(pNameSpace.get(), "sequences", true)->GetTextContent());
	for (auto& slot : getSlots()) {
		auto iSequence = packageSequences.find(slot.m_sName);
		if (iSequence != packageSequences.end())
			CLibraryCommon::parseSlotSequence(m_Environment, slot, iSequence->second);
	}

	auto pEntry = m_pKind->FindEntry(sEntryUUID);
	sLibraryContent baseContent;
	std::string sParentUUID;
	if (pEntry.get() != nullptr) {
		auto resolved = CLibraryCommon::resolveRuntimeVersion(m_Environment, m_pKind, pEntry, true, false, sUserUUID);
		baseContent = resolved.m_Content;
		if (resolved.m_pVersion.get() != nullptr)
			sParentUUID = resolved.m_pVersion->GetUUID();
	}
	else {
		baseContent.m_sSettingsXML = CLibraryCommon::getDefaultSettings(m_Environment, m_pKind);
		baseContent.m_sSequencesXML = CLibraryCommon::getDefaultSequences(m_Environment, m_pKind);
	}

	std::string sSettingsXML;
	if (nPackageSchemaVersion == nRuntimeSchemaVersion) {
		sSettingsXML = sPackageSettingsXML;
	}
	else {
		std::vector<AMC::sConfigurationMigrationStep> steps;
		if (nPackageSchemaVersion < nRuntimeSchemaVersion)
			steps = getRegistry()->getMigrationSteps(CLibraryCommon::registryKey(m_pKind->GetSchemaType()), nPackageSchemaVersion, nRuntimeSchemaVersion);
		std::vector<std::string> transferredPaths;
		sSettingsXML = AMC::CConfigurationLineage::transferLeaves(sPackageSettingsXML, "", baseContent.m_sSettingsXML, steps, transferredPaths);
	}

	auto sequences = CLibraryCommon::readSequences(baseContent.m_sSequencesXML);
	for (auto& packageSequence : packageSequences)
		sequences[packageSequence.first] = packageSequence.second;

	if (pEntry.get() == nullptr)
		pEntry = m_pKind->CreateEntry(sEntryUUID, sName, sDescription, "", sUserUUID);

	std::string sVersionName = CLibraryCommon::checkVersionName("Imported version " + sPackageVersionNumber + " of schema v" + std::to_string(nPackageSchemaVersion));
	pEntry->CreateVersion(pRuntimeXSD->GetUUID(), sParentUUID, "", "", sVersionName, sSettingsXML, CLibraryCommon::writeSequences(sequences), sUserUUID, false, true);

	return new CLibraryEntry(m_Environment, m_pKind, pEntry);
}

std::string CLibraryKind::GetSelectedEntryUUID()
{
	return m_pKind->GetSelectedEntryUUID();
}

void CLibraryKind::SelectEntry(const std::string& sEntryUUID)
{
	auto pEntry = findEntryInternal(sEntryUUID);
	if (pEntry->IsArchived())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYARCHIVED, pEntry->GetName());

	m_pKind->SetSelectedEntryUUID(pEntry->GetUUID());
}

void CLibraryKind::LoadEntry(const std::string& sEntryUUID, const bool bReleasedOnly)
{
	auto pEntry = findEntryInternal(sEntryUUID);
	auto resolved = CLibraryCommon::resolveRuntimeVersion(m_Environment, m_pKind, pEntry, false, bReleasedOnly, "");
	CLibraryCommon::loadIntoMachine(m_Environment, m_pKind, pEntry, resolved);
}

bool CLibraryKind::LoadSelectedEntry(const bool bReleasedOnly)
{
	std::string sEntryUUID = m_pKind->GetSelectedEntryUUID();
	if (sEntryUUID.empty())
		return false;

	LoadEntry(sEntryUUID, bReleasedOnly);
	return true;
}

void CLibraryKind::LoadEntryVersion(const std::string& sEntryUUID, const std::string& sVersionUUID)
{
	auto pEntry = findEntryInternal(sEntryUUID);
	auto resolved = CLibraryCommon::resolveSpecificVersion(m_Environment, m_pKind, pEntry, sVersionUUID);
	CLibraryCommon::loadIntoMachine(m_Environment, m_pKind, pEntry, resolved);
}

void CLibraryKind::UnloadEntry()
{
	CLibraryCommon::unloadFromMachine(m_Environment, m_pKind);
}

bool CLibraryKind::IsEntryLoaded()
{
	AMC::sLoadedLibraryEntry loadedEntry;
	return getRegistry()->getLoadedEntry(CLibraryCommon::registryKey(m_pKind->GetSchemaType()), loadedEntry);
}

std::string CLibraryKind::GetLoadedEntryUUID()
{
	AMC::sLoadedLibraryEntry loadedEntry;
	if (!getRegistry()->getLoadedEntry(CLibraryCommon::registryKey(m_pKind->GetSchemaType()), loadedEntry))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYNOENTRYLOADED, m_pKind->GetSchemaType());
	return loadedEntry.m_sEntryUUID;
}

std::string CLibraryKind::GetLoadedVersionUUID()
{
	AMC::sLoadedLibraryEntry loadedEntry;
	if (!getRegistry()->getLoadedEntry(CLibraryCommon::registryKey(m_pKind->GetSchemaType()), loadedEntry))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYNOENTRYLOADED, m_pKind->GetSchemaType());
	return loadedEntry.m_sVersionUUID;
}

LibMCEnv_uint32 CLibraryKind::ElevateAllEntries(const std::string& sUserUUID)
{
	CLibraryCommon::requireRuntimeSchemaVersion(m_Environment, m_pKind);

	uint32_t nCreatedCount = 0;
	auto pIterator = m_pKind->ListEntries();
	while (pIterator->MoveNext()) {
		auto pEntry = pIterator->GetCurrent();
		try {
			auto resolved = CLibraryCommon::resolveRuntimeVersion(m_Environment, m_pKind, pEntry, true, false, sUserUUID);
			if (resolved.m_bCreatedVersion)
				nCreatedCount++;
		}
		catch (std::exception& e) {
			m_Environment.m_pStateMachineData->reportWarning(m_pKind->GetSchemaType() + ": could not elevate " + pEntry->GetName() + ": " + e.what());
		}
	}

	return nCreatedCount;
}

CLibraryKindIterator::CLibraryKindIterator(const sLibraryEnvironment& environment, LibMCData::PLibraryKindIterator pIterator)
{
	if (pIterator.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

	while (pIterator->MoveNext())
		m_List.push_back(std::make_shared<CLibraryKind>(environment, pIterator->GetCurrent()));
}

CLibraryKindIterator::~CLibraryKindIterator()
{
}

ILibraryKind* CLibraryKindIterator::GetCurrent()
{
	if ((m_nCurrentIndex < 0) || (m_nCurrentIndex >= (int32_t)m_List.size()))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDITERATOR);

	auto pKind = std::dynamic_pointer_cast<CLibraryKind>(m_List[m_nCurrentIndex]);
	if (pKind.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDCAST);

	return new CLibraryKind(pKind->getEnvironment(), pKind->getDataKind());
}

CLibraryKindIterator::CLibraryKindIterator()
{
}

IIterator* CLibraryKindIterator::Clone()
{
	auto pNewIterator = std::make_unique<CLibraryKindIterator>();
	for (auto pBase : m_List)
		pNewIterator->m_List.push_back(pBase);
	return pNewIterator.release();
}
