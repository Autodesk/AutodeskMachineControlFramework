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

#include "libmcenv_libraryentry.hpp"
#include "libmcenv_libraryentryversion.hpp"
#include "libmcenv_libraryentryworkingcopy.hpp"
#include "libmcenv_interfaceexception.hpp"

using namespace LibMCEnv::Impl;

CLibraryEntry::CLibraryEntry(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry)
	: m_Environment(environment), m_pKind(pKind), m_pEntry(pEntry)
{
	if ((pKind.get() == nullptr) || (pEntry.get() == nullptr))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
}

CLibraryEntry::~CLibraryEntry()
{
}

const sLibraryEnvironment& CLibraryEntry::getEnvironment()
{
	return m_Environment;
}

LibMCData::PLibraryKind CLibraryEntry::getDataKind()
{
	return m_pKind;
}

LibMCData::PLibraryEntry CLibraryEntry::getDataEntry()
{
	return m_pEntry;
}

std::string CLibraryEntry::GetUUID()
{
	return m_pEntry->GetUUID();
}

std::string CLibraryEntry::GetName()
{
	return m_pEntry->GetName();
}

std::string CLibraryEntry::GetDescription()
{
	return m_pEntry->GetDescription();
}

std::string CLibraryEntry::GetGroupUUID()
{
	return m_pEntry->GetGroupUUID();
}

bool CLibraryEntry::IsArchived()
{
	return m_pEntry->IsArchived();
}

std::string CLibraryEntry::GetTimestamp()
{
	return m_pEntry->GetTimestamp();
}

void CLibraryEntry::Update(const std::string& sName, const std::string& sDescription, const std::string& sGroupUUID, const bool bArchived)
{
	m_pEntry->Update(sName, sDescription, sGroupUUID, bArchived);
}

ILibraryEntryWorkingCopy* CLibraryEntry::CreateWorkingCopy()
{
	auto resolved = CLibraryCommon::resolveRuntimeVersion(m_Environment, m_pKind, m_pEntry, true, "");
	if (resolved.m_pVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYVERSIONNOTFOUND, m_pEntry->GetName());

	return new CLibraryEntryWorkingCopy(m_Environment, m_pKind, m_pEntry, resolved.m_pVersion);
}

ILibraryEntryVersionIterator* CLibraryEntry::ListVersions()
{
	return new CLibraryEntryVersionIterator(m_pEntry->ListVersions());
}

ILibraryEntryVersion* CLibraryEntry::FindVersion(const std::string& sVersionUUID)
{
	auto pVersion = m_pEntry->FindVersion(sVersionUUID);
	if (pVersion.get() == nullptr)
		return nullptr;

	return new CLibraryEntryVersion(pVersion);
}

std::string CLibraryEntry::GetCurrentVersionUUID()
{
	uint32_t nRuntimeSchemaVersion = CLibraryCommon::requireRuntimeSchemaVersion(m_Environment, m_pKind);
	return m_pEntry->GetCurrentVersionUUID(nRuntimeSchemaVersion);
}

ILibraryEntryVersion* CLibraryEntry::RestoreVersion(const std::string& sVersionUUID, const std::string& sUserUUID)
{
	uint32_t nRuntimeSchemaVersion = CLibraryCommon::requireRuntimeSchemaVersion(m_Environment, m_pKind);

	auto pSource = m_pEntry->FindVersion(sVersionUUID);
	if (pSource.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYVERSIONNOTFOUND, sVersionUUID);

	auto resolved = CLibraryCommon::resolveRuntimeVersion(m_Environment, m_pKind, m_pEntry, true, sUserUUID);
	auto pCurrent = resolved.m_pVersion;
	if (pCurrent.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYVERSIONNOTFOUND, m_pEntry->GetName());

	sLibraryContent content;
	std::string sName = "Restored version " + std::to_string(pSource->GetVersionNumber());
	if (pSource->GetSchemaVersion() == nRuntimeSchemaVersion) {
		content.m_sSettingsXML = pSource->GetSettingsXML();
		content.m_sSequencesXML = pSource->GetSequencesXML();
	}
	else {
		content = CLibraryCommon::transferContent(m_Environment, m_pKind, pSource, "", m_pEntry, resolved.m_Content, nRuntimeSchemaVersion, nullptr);
		sName += " of schema v" + std::to_string(pSource->GetSchemaVersion());
	}

	auto pNewVersion = m_pEntry->CreateVersion(pCurrent->GetXSDUUID(), pCurrent->GetUUID(), pSource->GetUUID(), sName, content.m_sSettingsXML, content.m_sSequencesXML, sUserUUID, nRuntimeSchemaVersion);
	return new CLibraryEntryVersion(pNewVersion);
}

std::string CLibraryEntry::Export(const std::string& sVersionUUID)
{
	LibMCData::PLibraryEntryVersion pVersion;
	if (sVersionUUID.empty()) {
		auto resolved = CLibraryCommon::resolveRuntimeVersion(m_Environment, m_pKind, m_pEntry, false, "");
		pVersion = (resolved.m_pVersion.get() != nullptr) ? resolved.m_pVersion : resolved.m_pSourceVersion;
	}
	else {
		pVersion = m_pEntry->FindVersion(sVersionUUID);
	}

	if (pVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYENTRYVERSIONNOTFOUND, sVersionUUID);

	return CLibraryCommon::exportPackage(m_pKind, m_pEntry, pVersion);
}

CLibraryEntryIterator::CLibraryEntryIterator()
{
}

CLibraryEntryIterator::~CLibraryEntryIterator()
{
}

void CLibraryEntryIterator::addEntry(std::shared_ptr<CLibraryEntry> pEntry)
{
	if (pEntry.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
	m_List.push_back(pEntry);
}

ILibraryEntry* CLibraryEntryIterator::GetCurrent()
{
	if ((m_nCurrentIndex < 0) || (m_nCurrentIndex >= (int32_t)m_List.size()))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDITERATOR);

	auto pEntry = std::dynamic_pointer_cast<CLibraryEntry>(m_List[m_nCurrentIndex]);
	if (pEntry.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDCAST);

	return new CLibraryEntry(pEntry->getEnvironment(), pEntry->getDataKind(), pEntry->getDataEntry());
}

IIterator* CLibraryEntryIterator::Clone()
{
	auto pNewIterator = std::make_unique<CLibraryEntryIterator>();
	for (auto pBase : m_List)
		pNewIterator->m_List.push_back(pBase);
	return pNewIterator.release();
}
