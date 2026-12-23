/*++

Copyright (C) 2020 Autodesk Inc.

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

#ifndef __LIBMCDATA_DATAMODEL
#define __LIBMCDATA_DATAMODEL

#include "libmcdata_interfaces.hpp"

// Parent classes
#include "libmcdata_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.
#include "amcdata_sqlhandler.hpp"
#include "amcdata_storagestate.hpp"
#include "amcdata_journal.hpp"

namespace LibMCData {
namespace Impl {


/*************************************************************************************************************************
 Class declaration of CDataModel 
**************************************************************************************************************************/

class CDataModel : public virtual IDataModel, public virtual CBase {
private:

protected:

	std::string m_sSessionUUID;

	AMCData::PSQLHandler m_pSQLHandler;
	AMCData::PStorageState m_pStorageState;
	AMCData::PJournal m_pJournal;

	LibMCData::eDataBaseType m_eDataBaseType;

	std::string m_sInstallationUUID;
	std::string m_sInstallationSecret;

	std::string m_sTempBasePath;
	std::string m_sTimeFileName;
	std::string m_sStartTime;

	LibMCData::LogCallback m_pLogCallback;
	LibMCData_pvoid m_pLogUserData;

	// Telemetry recording flag. Defaults to true, so that a caller that never calls
	// SetTelemetryEnabled gets stock behaviour. Latched in InitialiseDatabase.
	bool m_bTelemetryEnabled;

public:

	CDataModel();

	virtual ~CDataModel();

	void InitialiseDatabase(const std::string & sDataDirectory, const LibMCData::eDataBaseType dataBaseType, const std::string & sConnectionString) override;

	void SetTelemetryEnabled(const bool bTelemetryEnabled) override;

	bool GetTelemetryEnabled() override;

	LibMCData_uint32 GetDataModelVersion() override;

	// DEPRECIATED! DO NOT USE. Use GetInstallationInformationObject instead!
	void GetInstallationInformation(std::string& sInstallationUUID, std::string& sInstallationSecret) override;

	IInstallationInformation* GetInstallationInformationObject() override;

	IStorage * CreateStorage() override;

	ILogSession* CreateNewLogSession() override;

	IJournalSession* CreateJournalSession() override;

	IJournalReader* CreateJournalReader(const std::string& sJournalUUID) override;

	IAlertSession* CreateAlertSession() override;

	ITelemetrySession* CreateTelemetrySession() override;

	ITelemetryReader* CreateTelemetryReader(const std::string& sJournalUUID) override;

	IBuildJobHandler* CreateBuildJobHandler() override;

	ILoginHandler* CreateLoginHandler() override;

	IPersistencyHandler* CreatePersistencyHandler() override;

	IUserPreferenceHandler* CreateUserPreferenceHandler() override;

	ISessionMetricsHandler* CreateSessionMetricsHandler() override;

	IOperationSequenceStore* CreateOperationSequenceStore() override;

	void SetBaseTempDirectory(const std::string& sTempDirectory) override;

	// DEPRECIATED! DO NOT USE. Use GetInstallationInformationObject instead!
	std::string GetBaseTempDirectory() override;

	void SetLogCallback(const LibMCData::LogCallback pLogCallback, const LibMCData_pvoid pUserData) override;

	void ClearLogCallback() override;

	bool HasLogCallback() override;
	
	void TriggerLogCallback(const std::string& sLogMessage, const std::string& sSubSystem, const LibMCData::eLogLevel eLogLevel, const std::string& sTimestamp) override;

	IMachineConfigurationTypeIterator* ListRegisteredConfigurationTypes() override;

	IMachineConfigurationType* FindConfigurationTypeBySchema(const std::string& sSchemaType) override;

	IMachineConfigurationType* FindConfigurationTypeByUUID(const std::string& sUUID) override;

	IMachineConfigurationType* CreateConfigurationType(const std::string& sSchemaType, const std::string& sName) override;

	ILibraryKindIterator* ListLibraryKinds() override;

	ILibraryKind* FindLibraryKindBySchema(const std::string& sSchemaType) override;

	ILibraryKind* FindLibraryKindByUUID(const std::string& sUUID) override;

	ILibraryKind* CreateLibraryKind(const std::string& sSchemaType, const std::string& sName) override;


};

} // namespace Impl
} // namespace LibMCData

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCDATA_DATAMODEL
