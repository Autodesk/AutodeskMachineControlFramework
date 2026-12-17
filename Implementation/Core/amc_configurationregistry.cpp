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

#include "amc_configurationregistry.hpp"
#include "libmc_exceptiontypes.hpp"

#include <algorithm>

namespace AMC {

	CConfigurationRegistry::CConfigurationRegistry()
	{
	}

	CConfigurationRegistry::~CConfigurationRegistry()
	{
	}

	std::string CConfigurationRegistry::getLibraryKey(const std::string& sSchemaType)
	{
		return "library:" + sSchemaType;
	}

	bool CConfigurationRegistry::isLibraryKey(const std::string& sKey, std::string& sSchemaType)
	{
		std::string sPrefix = getLibraryKey("");
		if (sKey.compare(0, sPrefix.length(), sPrefix) != 0)
			return false;
		sSchemaType = sKey.substr(sPrefix.length());
		return true;
	}

	void CConfigurationRegistry::setRuntimeSchemaVersion(const std::string& sSchemaType, uint32_t nSchemaVersion)
	{
		if (sSchemaType.empty() || (nSchemaVersion == 0))
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		m_RuntimeSchemaVersions[sSchemaType] = nSchemaVersion;
	}

	uint32_t CConfigurationRegistry::getRuntimeSchemaVersion(const std::string& sSchemaType)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto iIter = m_RuntimeSchemaVersions.find(sSchemaType);
		if (iIter == m_RuntimeSchemaVersions.end())
			return 0;
		return iIter->second;
	}

	void CConfigurationRegistry::addMigrationStep(const std::string& sSchemaType, const sConfigurationMigrationStep& step)
	{
		if (sSchemaType.empty() || (step.m_nTargetSchemaVersion < 2) || step.m_sPath.empty())
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
		if ((step.m_Type == eConfigurationMigrationStepType::Move) && step.m_sTargetPath.empty())
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto& steps = m_MigrationSteps[sSchemaType];
		// Registering the same step twice (e.g. from the UI and a state machine) must not apply it twice.
		for (auto& existingStep : steps) {
			if ((existingStep.m_nTargetSchemaVersion == step.m_nTargetSchemaVersion) && (existingStep.m_Type == step.m_Type) &&
				(existingStep.m_sPath == step.m_sPath) && (existingStep.m_sTargetPath == step.m_sTargetPath) &&
				(existingStep.m_dFactor == step.m_dFactor) && (existingStep.m_dOffset == step.m_dOffset))
				return;
		}
		steps.push_back(step);
	}

	std::vector<sConfigurationMigrationStep> CConfigurationRegistry::getMigrationSteps(const std::string& sSchemaType, uint32_t nFromSchemaVersion, uint32_t nToSchemaVersion)
	{
		std::vector<sConfigurationMigrationStep> result;
		{
			std::lock_guard<std::mutex> lockGuard(m_Mutex);
			auto iIter = m_MigrationSteps.find(sSchemaType);
			if (iIter == m_MigrationSteps.end())
				return result;

			for (auto& step : iIter->second) {
				if ((step.m_nTargetSchemaVersion > nFromSchemaVersion) && (step.m_nTargetSchemaVersion <= nToSchemaVersion))
					result.push_back(step);
			}
		}

		std::stable_sort(result.begin(), result.end(), [](const sConfigurationMigrationStep& left, const sConfigurationMigrationStep& right) {
			return left.m_nTargetSchemaVersion < right.m_nTargetSchemaVersion;
		});

		return result;
	}

	void CConfigurationRegistry::registerLibrarySlot(const std::string& sSchemaType, const sLibrarySlot& slot)
	{
		if (sSchemaType.empty() || slot.m_sName.empty() || slot.m_sStateMachine.empty())
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto& slots = m_LibrarySlots[sSchemaType];
		for (auto& existingSlot : slots) {
			if (existingSlot.m_sName == slot.m_sName) {
				existingSlot = slot;
				return;
			}
		}
		slots.push_back(slot);
	}

	std::vector<sLibrarySlot> CConfigurationRegistry::getLibrarySlots(const std::string& sSchemaType)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto iIter = m_LibrarySlots.find(sSchemaType);
		if (iIter == m_LibrarySlots.end())
			return std::vector<sLibrarySlot>();
		return iIter->second;
	}

	void CConfigurationRegistry::setLibraryDefaultSettings(const std::string& sSchemaType, const std::string& sSettingsXML)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		m_LibraryDefaultSettings[sSchemaType] = sSettingsXML;
	}

	bool CConfigurationRegistry::getLibraryDefaultSettings(const std::string& sSchemaType, std::string& sSettingsXML)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto iIter = m_LibraryDefaultSettings.find(sSchemaType);
		if (iIter == m_LibraryDefaultSettings.end())
			return false;
		sSettingsXML = iIter->second;
		return true;
	}

	void CConfigurationRegistry::setCapability(const std::string& sKey, const std::string& sValue)
	{
		if (sKey.empty())
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		m_Capabilities[sKey] = sValue;
	}

	bool CConfigurationRegistry::getCapability(const std::string& sKey, std::string& sValue)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto iIter = m_Capabilities.find(sKey);
		if (iIter == m_Capabilities.end())
			return false;
		sValue = iIter->second;
		return true;
	}

	std::map<std::string, std::string> CConfigurationRegistry::getCapabilities()
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		return m_Capabilities;
	}

	void CConfigurationRegistry::setLoadedEntry(const std::string& sSchemaType, const sLoadedLibraryEntry& entry)
	{
		if (sSchemaType.empty())
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		m_LoadedEntries[sSchemaType] = entry;
	}

	bool CConfigurationRegistry::getLoadedEntry(const std::string& sSchemaType, sLoadedLibraryEntry& entry)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto iIter = m_LoadedEntries.find(sSchemaType);
		if (iIter == m_LoadedEntries.end())
			return false;
		entry = iIter->second;
		return true;
	}

	void CConfigurationRegistry::clearLoadedEntry(const std::string& sSchemaType)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		m_LoadedEntries.erase(sSchemaType);
	}

	std::map<std::string, sLoadedLibraryEntry> CConfigurationRegistry::getLoadedEntries()
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		return m_LoadedEntries;
	}

}
