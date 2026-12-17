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

#include "libmcenv_libraryentryworkingcopy.hpp"
#include "libmcenv_libraryentryversion.hpp"
#include "libmcenv_machineconfigurationtype.hpp"
#include "libmcenv_interfaceexception.hpp"

#include <limits>

using namespace LibMCEnv::Impl;

CLibraryEntryWorkingCopy::CLibraryEntryWorkingCopy(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry, LibMCData::PLibraryEntryVersion pBaseVersion)
	: m_Environment(environment), m_pKind(pKind), m_pEntry(pEntry)
{
	if ((pKind.get() == nullptr) || (pEntry.get() == nullptr) || (pBaseVersion.get() == nullptr))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

	loadFromVersion(pBaseVersion);
}

CLibraryEntryWorkingCopy::~CLibraryEntryWorkingCopy()
{
}

void CLibraryEntryWorkingCopy::loadFromVersion(LibMCData::PLibraryEntryVersion pVersion)
{
	std::string sSettingsXML = pVersion->GetSettingsXML();

	m_pBaseVersion = pVersion;
	m_pParameters = std::make_shared<CMachineConfiguration>(m_pKind->GetSchemaType(), CLibraryCommon::stripItemSections(sSettingsXML), m_Environment.m_pStateMachineData);
	m_CustomParameters = CLibraryCommon::readItems(sSettingsXML, "Custom", "name");
	m_Requirements = CLibraryCommon::readItems(sSettingsXML, "Requirements", "key");
	m_Sequences = CLibraryCommon::readSequences(pVersion->GetSequencesXML());

	m_sCommittedSettingsXML = GetSettingsXML();
	m_sCommittedSequencesXML = GetSequencesXML();
}

void CLibraryEntryWorkingCopy::setParameterValues(const std::map<std::string, std::string>& values)
{
	std::string sSchemaType = m_pKind->GetSchemaType();
	std::string sParametersXML = CMachineConfigurationType::setDocumentParameterValues(m_Environment.m_pStateMachineData, sSchemaType, m_pParameters->getXMLString(), values);
	m_pParameters = std::make_shared<CMachineConfiguration>(sSchemaType, sParametersXML, m_Environment.m_pStateMachineData);
}

void CLibraryEntryWorkingCopy::checkParameterExists(const std::string& sPath)
{
	if (!m_pParameters->HasParameter(sPath))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, m_pKind->GetSchemaType() + " has no parameter " + sPath);
}

std::string CLibraryEntryWorkingCopy::getItemByIndex(const std::map<std::string, std::string>& items, LibMCEnv_uint32 nIndex)
{
	if (nIndex >= items.size())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "index out of range: " + std::to_string(nIndex));

	auto iIter = items.begin();
	std::advance(iIter, nIndex);
	return iIter->first;
}

std::string CLibraryEntryWorkingCopy::GetEntryUUID()
{
	return m_pEntry->GetUUID();
}

std::string CLibraryEntryWorkingCopy::GetBaseVersionUUID()
{
	return m_pBaseVersion->GetUUID();
}

LibMCEnv_uint32 CLibraryEntryWorkingCopy::GetSchemaVersion()
{
	return m_pBaseVersion->GetSchemaVersion();
}

bool CLibraryEntryWorkingCopy::HasParameter(const std::string& sPath)
{
	return m_pParameters->HasParameter(sPath);
}

std::string CLibraryEntryWorkingCopy::GetStringParameter(const std::string& sPath)
{
	return m_pParameters->GetStringParameter(sPath);
}

LibMCEnv_double CLibraryEntryWorkingCopy::GetDoubleParameter(const std::string& sPath)
{
	return m_pParameters->GetDoubleParameter(sPath, std::numeric_limits<double>::lowest(), (std::numeric_limits<double>::max)());
}

LibMCEnv_int64 CLibraryEntryWorkingCopy::GetIntegerParameter(const std::string& sPath)
{
	return m_pParameters->GetIntegerParameter(sPath, (std::numeric_limits<int64_t>::min)(), (std::numeric_limits<int64_t>::max)());
}

bool CLibraryEntryWorkingCopy::GetBoolParameter(const std::string& sPath)
{
	return m_pParameters->GetBoolParameter(sPath);
}

void CLibraryEntryWorkingCopy::SetStringParameter(const std::string& sPath, const std::string& sValue)
{
	checkParameterExists(sPath);
	m_pParameters->SetStringParameter(sPath, sValue);
}

void CLibraryEntryWorkingCopy::SetDoubleParameter(const std::string& sPath, const LibMCEnv_double dValue)
{
	checkParameterExists(sPath);
	m_pParameters->SetDoubleParameter(sPath, dValue);
}

void CLibraryEntryWorkingCopy::SetIntegerParameter(const std::string& sPath, const LibMCEnv_int64 nValue)
{
	checkParameterExists(sPath);
	m_pParameters->SetIntegerParameter(sPath, nValue);
}

void CLibraryEntryWorkingCopy::SetBoolParameter(const std::string& sPath, const bool bValue)
{
	checkParameterExists(sPath);
	m_pParameters->SetBoolParameter(sPath, bValue);
}

LibMCEnv_uint32 CLibraryEntryWorkingCopy::GetCustomParameterCount()
{
	return (LibMCEnv_uint32)m_CustomParameters.size();
}

std::string CLibraryEntryWorkingCopy::GetCustomParameterName(const LibMCEnv_uint32 nIndex)
{
	return getItemByIndex(m_CustomParameters, nIndex);
}

bool CLibraryEntryWorkingCopy::HasCustomParameter(const std::string& sName)
{
	return (m_CustomParameters.find(sName) != m_CustomParameters.end());
}

std::string CLibraryEntryWorkingCopy::GetCustomParameter(const std::string& sName)
{
	auto iIter = m_CustomParameters.find(sName);
	if (iIter == m_CustomParameters.end())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPARAMETERNAME, "custom parameter not found: " + sName);
	return iIter->second;
}

void CLibraryEntryWorkingCopy::SetCustomParameter(const std::string& sName, const std::string& sValue)
{
	CLibraryCommon::checkCustomParameterName(sName);
	CLibraryCommon::checkItemValue(sValue);
	m_CustomParameters[sName] = sValue;
}

void CLibraryEntryWorkingCopy::RemoveCustomParameter(const std::string& sName)
{
	m_CustomParameters.erase(sName);
}

LibMCEnv_uint32 CLibraryEntryWorkingCopy::GetRequirementCount()
{
	return (LibMCEnv_uint32)m_Requirements.size();
}

std::string CLibraryEntryWorkingCopy::GetRequirementKey(const LibMCEnv_uint32 nIndex)
{
	return getItemByIndex(m_Requirements, nIndex);
}

std::string CLibraryEntryWorkingCopy::GetRequirement(const std::string& sKey)
{
	auto iIter = m_Requirements.find(sKey);
	if (iIter == m_Requirements.end())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDLIBRARYPARAMETERNAME, "requirement not found: " + sKey);
	return iIter->second;
}

void CLibraryEntryWorkingCopy::SetRequirement(const std::string& sKey, const std::string& sValue)
{
	CLibraryCommon::checkRequirementKey(sKey);
	CLibraryCommon::checkItemValue(sValue);
	m_Requirements[sKey] = sValue;
}

void CLibraryEntryWorkingCopy::RemoveRequirement(const std::string& sKey)
{
	m_Requirements.erase(sKey);
}

bool CLibraryEntryWorkingCopy::HasSlotSequence(const std::string& sSlotName)
{
	return (m_Sequences.find(sSlotName) != m_Sequences.end());
}

std::string CLibraryEntryWorkingCopy::GetSlotSequenceXML(const std::string& sSlotName)
{
	auto iIter = m_Sequences.find(sSlotName);
	if (iIter == m_Sequences.end())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_LIBRARYSLOTNOTFOUND, "no sequence for slot " + sSlotName);
	return iIter->second;
}

void CLibraryEntryWorkingCopy::SetSlotSequenceXML(const std::string& sSlotName, const std::string& sSequenceXML)
{
	auto slot = CLibraryCommon::findSlot(m_Environment, m_pKind, sSlotName);
	auto pSequence = CLibraryCommon::parseSlotSequence(m_Environment, slot, sSequenceXML);
	m_Sequences[sSlotName] = pSequence->serializeToXMLString();
}

std::string CLibraryEntryWorkingCopy::GetSettingsXML()
{
	return CLibraryCommon::writeSettings(m_pParameters->getXMLString(), m_CustomParameters, m_Requirements);
}

std::string CLibraryEntryWorkingCopy::GetSequencesXML()
{
	return CLibraryCommon::writeSequences(m_Sequences);
}

bool CLibraryEntryWorkingCopy::HasChanges()
{
	return (GetSettingsXML() != m_sCommittedSettingsXML) || (GetSequencesXML() != m_sCommittedSequencesXML);
}

ILibraryEntryVersion* CLibraryEntryWorkingCopy::Commit(const std::string& sUserUUID, const std::string& sName, const bool bRelease)
{
	std::string sCheckedName = CLibraryCommon::checkVersionName(sName);
	uint32_t nSchemaVersion = m_pBaseVersion->GetSchemaVersion();

	std::string sHeadUUID = m_pEntry->GetBranchHeadUUID(nSchemaVersion);
	if (!sHeadUUID.empty() && (sHeadUUID != m_pBaseVersion->GetUUID()))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONFIGURATIONBRANCHCONFLICT, m_pEntry->GetName() + ": head is " + sHeadUUID + ", working copy is based on " + m_pBaseVersion->GetUUID());

	auto pNewVersion = m_pEntry->CreateVersion(m_pBaseVersion->GetXSDUUID(), m_pBaseVersion->GetUUID(), "", "", sCheckedName, GetSettingsXML(), GetSequencesXML(), sUserUUID, bRelease, true);

	loadFromVersion(pNewVersion);

	return new CLibraryEntryVersion(pNewVersion);
}
