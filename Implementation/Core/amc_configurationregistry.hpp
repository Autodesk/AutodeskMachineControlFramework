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

#ifndef __AMC_CONFIGURATIONREGISTRY
#define __AMC_CONFIGURATIONREGISTRY

#include <memory>
#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <cstdint>

namespace AMC {

	enum class eConfigurationMigrationStepType : uint32_t {
		Move = 1,
		LinearConversion = 2
	};

	// Applied when a version of a schema older than m_nTargetSchemaVersion is elevated to m_nTargetSchemaVersion or newer.
	struct sConfigurationMigrationStep {
		uint32_t m_nTargetSchemaVersion = 0;
		eConfigurationMigrationStepType m_Type = eConfigurationMigrationStepType::Move;
		std::string m_sPath;
		std::string m_sTargetPath;
		double m_dFactor = 1.0;
		double m_dOffset = 0.0;
	};

	struct sLibrarySlot {
		std::string m_sName;
		std::string m_sStateMachine;
		bool m_bRequired = false;
		std::string m_sDefaultResource;
	};

	struct sLoadedLibraryEntry {
		std::string m_sEntryUUID;
		std::string m_sEntryName;
		std::string m_sVersionUUID;
		std::string m_sVersionName;
		uint32_t m_nVersionNumber = 0;
		uint32_t m_nSchemaVersion = 0;
		bool m_bMigratedInMemory = false;
		std::string m_sSettingsXML;
		std::string m_sSequencesXML;
	};

	class CConfigurationRegistry;
	typedef std::shared_ptr<CConfigurationRegistry> PConfigurationRegistry;

	// Process-wide state of machine configuration types and library kinds that is shared by all state machines
	// and the user interface: the schema version this software writes, registered migration steps, library slots,
	// machine capabilities and the loaded library entries.
	class CConfigurationRegistry {
	private:

		std::mutex m_Mutex;

		std::map<std::string, uint32_t> m_RuntimeSchemaVersions;
		std::map<std::string, std::vector<sConfigurationMigrationStep>> m_MigrationSteps;
		std::map<std::string, std::vector<sLibrarySlot>> m_LibrarySlots;
		std::map<std::string, std::string> m_Capabilities;
		std::map<std::string, sLoadedLibraryEntry> m_LoadedEntries;
		std::map<std::string, std::string> m_LibraryDefaultSettings;

	public:

		CConfigurationRegistry();
		virtual ~CConfigurationRegistry();

		// Library kinds share the registry with machine configuration types under a prefixed key.
		static std::string getLibraryKey(const std::string& sSchemaType);
		static bool isLibraryKey(const std::string& sKey, std::string& sSchemaType);

		void setRuntimeSchemaVersion(const std::string& sSchemaType, uint32_t nSchemaVersion);
		// Returns 0 if the schema has not been registered in this process.
		uint32_t getRuntimeSchemaVersion(const std::string& sSchemaType);

		void addMigrationStep(const std::string& sSchemaType, const sConfigurationMigrationStep& step);
		// Steps with FromSchemaVersion < TargetSchemaVersion <= ToSchemaVersion, in registration order per target version.
		std::vector<sConfigurationMigrationStep> getMigrationSteps(const std::string& sSchemaType, uint32_t nFromSchemaVersion, uint32_t nToSchemaVersion);

		void registerLibrarySlot(const std::string& sSchemaType, const sLibrarySlot& slot);
		std::vector<sLibrarySlot> getLibrarySlots(const std::string& sSchemaType);

		// Settings document of the runtime schema version that new entries start from.
		void setLibraryDefaultSettings(const std::string& sSchemaType, const std::string& sSettingsXML);
		bool getLibraryDefaultSettings(const std::string& sSchemaType, std::string& sSettingsXML);

		void setCapability(const std::string& sKey, const std::string& sValue);
		bool getCapability(const std::string& sKey, std::string& sValue);
		std::map<std::string, std::string> getCapabilities();

		void setLoadedEntry(const std::string& sSchemaType, const sLoadedLibraryEntry& entry);
		bool getLoadedEntry(const std::string& sSchemaType, sLoadedLibraryEntry& entry);
		void clearLoadedEntry(const std::string& sSchemaType);
		std::map<std::string, sLoadedLibraryEntry> getLoadedEntries();

	};

}

#endif //__AMC_CONFIGURATIONREGISTRY
