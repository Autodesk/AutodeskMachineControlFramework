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


#ifndef __LIBMCENV_LIBRARYCOMMON
#define __LIBMCENV_LIBRARYCOMMON

#include "libmcdata_dynamic.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_resourcepackage.hpp"
#include "amc_operationsequencehandler.hpp"
#include "amc_configurationregistry.hpp"

#include <map>
#include <memory>
#include <string>

namespace LibMCEnv {
namespace Impl {

	// Everything the library classes need from their environment.
	struct sLibraryEnvironment {
		LibMCData::PDataModel m_pDataModel;
		AMC::PStateMachineData m_pStateMachineData;
		AMC::PResourcePackage m_pResourcePackage;
		// May be null if the environment has no operation sequences.
		AMC::POperationSequenceHandler m_pOperationSequenceHandler;
	};

	// Content of a library entry: the settings document and the slot sequences.
	struct sLibraryContent {
		std::string m_sSettingsXML;
		std::string m_sSequencesXML;
	};

	// Result of opening an entry on the branch of the runtime schema version.
	struct sResolvedLibraryVersion {
		// The stored version that holds the content. Null if the content only exists in memory.
		LibMCData::PLibraryEntryVersion m_pVersion;
		// The version the in-memory content was elevated or derived from.
		LibMCData::PLibraryEntryVersion m_pSourceVersion;
		sLibraryContent m_Content;
		bool m_bCreatedVersion = false;
	};

	class CLibraryCommon {
	public:

		static std::string registryKey(const std::string& sSchemaType);

		static uint32_t getRuntimeSchemaVersion(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind);

		// Throws CONFIGURATIONSCHEMANOTREGISTERED if EnsureXSDVersion has not been called in this process.
		static uint32_t requireRuntimeSchemaVersion(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind);

		static LibMCData::PLibraryXSD requireRuntimeXSD(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind);

		// Adds the Custom and Requirements sections if missing.
		static std::string normalizeSettings(const std::string& sSettingsXML);

		static std::string getDefaultSettings(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind);

		// One sequence per slot that has a default resource.
		static std::string getDefaultSequences(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind);

		static std::map<std::string, std::string> readItems(const std::string& sSettingsXML, const std::string& sSectionName, const std::string& sKeyAttribute);

		// Returns the settings document without the Custom and Requirements sections.
		static std::string stripItemSections(const std::string& sSettingsXML);

		static std::string writeSettings(const std::string& sParametersXML, const std::map<std::string, std::string>& customParameters, const std::map<std::string, std::string>& requirements);

		static std::map<std::string, std::string> readSequences(const std::string& sSequencesXML);

		static std::string writeSequences(const std::map<std::string, std::string>& sequences);

		static void checkCustomParameterName(const std::string& sName);

		static void checkRequirementKey(const std::string& sKey);

		static void checkItemValue(const std::string& sValue);

		static std::string checkVersionName(const std::string& sName);

		static AMC::sLibrarySlot findSlot(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, const std::string& sSlotName);

		// Parses and validates a sequence against the operation types of the slot's state machine.
		static AMC::POperationSequence parseSlotSequence(const sLibraryEnvironment& environment, const AMC::sLibrarySlot& slot, const std::string& sSequenceXML);

		// Carries the content of a version of another schema over into sBaseSettingsXML. Newer schemas must be readable.
		static sLibraryContent transferContent(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntryVersion pSource, const std::string& sChangeBaseUUID, LibMCData::PLibraryEntry pEntry, const sLibraryContent& baseContent, uint32_t nRuntimeSchemaVersion, uint32_t* pChangedCount);

		// Opens the runtime branch of an entry. If bPersist is false, nothing is written and elevated content stays in memory.
		// If bReleasedOnly is true, only released versions are considered.
		static sResolvedLibraryVersion resolveRuntimeVersion(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry, bool bPersist, bool bReleasedOnly, const std::string& sUserUUID);

		// Like resolveRuntimeVersion, for one specific version. Never persists.
		static sResolvedLibraryVersion resolveSpecificVersion(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry, const std::string& sVersionUUID);

		// Checks the requirements, applies the parameters, pins the slot sequences and sets the custom parameters.
		static void loadIntoMachine(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry, const sResolvedLibraryVersion& resolved);

		static void unloadFromMachine(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind);

		static std::string exportPackage(LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry, LibMCData::PLibraryEntryVersion pVersion);

		static std::string createSnapshot(const sLibraryEnvironment& environment);

	};

} // namespace Impl
} // namespace LibMCEnv

#endif // __LIBMCENV_LIBRARYCOMMON
