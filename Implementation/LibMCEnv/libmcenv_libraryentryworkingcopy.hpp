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


#ifndef __LIBMCENV_LIBRARYENTRYWORKINGCOPY
#define __LIBMCENV_LIBRARYENTRYWORKINGCOPY

#include "libmcenv_interfaces.hpp"

#include "libmcenv_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

#include "libmcenv_librarycommon.hpp"
#include "libmcenv_machineconfiguration.hpp"

#include <map>
#include <memory>

namespace LibMCEnv {
namespace Impl {

class CLibraryEntryWorkingCopy : public virtual ILibraryEntryWorkingCopy, public virtual CBase {
private:

	sLibraryEnvironment m_Environment;
	LibMCData::PLibraryKind m_pKind;
	LibMCData::PLibraryEntry m_pEntry;
	LibMCData::PLibraryEntryVersion m_pBaseVersion;

	// Declared parameters, without the Custom and Requirements sections.
	std::shared_ptr<CMachineConfiguration> m_pParameters;
	std::map<std::string, std::string> m_CustomParameters;
	std::map<std::string, std::string> m_Requirements;
	std::map<std::string, std::string> m_Sequences;

	std::string m_sCommittedSettingsXML;
	std::string m_sCommittedSequencesXML;

	void loadFromVersion(LibMCData::PLibraryEntryVersion pVersion);

	void checkParameterExists(const std::string& sPath);

	std::string getItemByIndex(const std::map<std::string, std::string>& items, LibMCEnv_uint32 nIndex);

public:

	CLibraryEntryWorkingCopy(const sLibraryEnvironment& environment, LibMCData::PLibraryKind pKind, LibMCData::PLibraryEntry pEntry, LibMCData::PLibraryEntryVersion pBaseVersion);

	// Values in the string form of state machine parameters, keyed by settings path.
	void setParameterValues(const std::map<std::string, std::string>& values);

	virtual ~CLibraryEntryWorkingCopy();

	std::string GetEntryUUID() override;

	std::string GetBaseVersionUUID() override;

	LibMCEnv_uint32 GetSchemaVersion() override;

	bool HasParameter(const std::string& sPath) override;

	std::string GetStringParameter(const std::string& sPath) override;

	LibMCEnv_double GetDoubleParameter(const std::string& sPath) override;

	LibMCEnv_int64 GetIntegerParameter(const std::string& sPath) override;

	bool GetBoolParameter(const std::string& sPath) override;

	void SetStringParameter(const std::string& sPath, const std::string& sValue) override;

	void SetDoubleParameter(const std::string& sPath, const LibMCEnv_double dValue) override;

	void SetIntegerParameter(const std::string& sPath, const LibMCEnv_int64 nValue) override;

	void SetBoolParameter(const std::string& sPath, const bool bValue) override;

	LibMCEnv_uint32 GetCustomParameterCount() override;

	std::string GetCustomParameterName(const LibMCEnv_uint32 nIndex) override;

	bool HasCustomParameter(const std::string& sName) override;

	std::string GetCustomParameter(const std::string& sName) override;

	void SetCustomParameter(const std::string& sName, const std::string& sValue) override;

	void RemoveCustomParameter(const std::string& sName) override;

	LibMCEnv_uint32 GetRequirementCount() override;

	std::string GetRequirementKey(const LibMCEnv_uint32 nIndex) override;

	std::string GetRequirement(const std::string& sKey) override;

	void SetRequirement(const std::string& sKey, const std::string& sValue) override;

	void RemoveRequirement(const std::string& sKey) override;

	bool HasSlotSequence(const std::string& sSlotName) override;

	std::string GetSlotSequenceXML(const std::string& sSlotName) override;

	void SetSlotSequenceXML(const std::string& sSlotName, const std::string& sSequenceXML) override;

	std::string GetSettingsXML() override;

	std::string GetSequencesXML() override;

	bool HasChanges() override;

	ILibraryEntryVersion* Commit(const std::string& sUserUUID, const std::string& sName, const bool bRelease) override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_LIBRARYENTRYWORKINGCOPY
