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


Abstract: This is the class declaration of CMachineConfigurationType

*/


#ifndef __LIBMCENV_MACHINECONFIGURATIONTYPE
#define __LIBMCENV_MACHINECONFIGURATIONTYPE

#include "libmcenv_interfaces.hpp"

// Parent classes
#include "libmcenv_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.
#include "libmcdata_dynamic.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_resourcepackage.hpp"
#include "amc_configurationregistry.hpp"
#include "amc_parametertype.hpp"
#include "amc_enumdefinition.hpp"

#include <functional>
#include <map>
#include <vector>

namespace LibMCEnv {
namespace Impl {


/*************************************************************************************************************************
 Class declaration of CMachineConfigurationType 
**************************************************************************************************************************/

class CMachineConfigurationType : public virtual IMachineConfigurationType, public virtual CBase {
private:

	LibMCData::PMachineConfigurationType m_pMachineConfigurationType;
	AMC::PStateMachineData m_pStateMachineData;

	// Needed for asset imports and asset content. May be null.
	LibMCData::PDataModel m_pDataModel;
	AMC::PResourcePackage m_pResourcePackage;

	LibMCData::PMachineConfigurationAsset importAssetFromData(const std::string& sAssetClass, const std::string& sFileName, const std::string& sMimeType, const uint8_t* pData, uint64_t nDataSize, const std::string& sUserUUID, const std::string& sOrigin);
	LibMCData::PMachineConfigurationAsset importAssetFromResourceInternal(const std::string& sAssetClass, const std::string& sResourceName);

	// Imports the defaultresource of every mapped asset parameter. Returns path -> asset UUID (nil UUID without default).
	std::map<std::string, std::string> resolveDefaultAssetValues();

	void recordAssetReferencesOfVersion(LibMCData::PMachineConfigurationVersion pVersion);

	AMC::PConfigurationRegistry getRegistry();

	// 0 if this software has not registered a schema version for the type yet.
	uint32_t getRuntimeSchemaVersionInternal();

	// The head of the runtime branch, or the stored active version if no runtime schema is known.
	LibMCData::PMachineConfigurationVersion getEffectiveActiveVersion();

	// Creates the branch head of the runtime schema if needed and elevates newer versions of older branches into it.
	// postProcess may rewrite a transferred document before it is stored.
	LibMCData::PMachineConfigurationVersion openRuntimeBranch(uint32_t nRuntimeSchemaVersion, std::function<std::string(const std::string&)> postProcess);

	static std::string transferIntoDocument(const std::string& sSourceXML, const std::string& sChangeBaseXML, const std::string& sTargetXML, const std::vector<AMC::sConfigurationMigrationStep>& steps, uint32_t* pTransferredCount);

public:

	struct sDocumentParameter {
		std::string m_sPath;
		std::string m_sStateMachine;
		std::string m_sGroup;
		std::string m_sParameter;
		std::string m_sDescription;
		AMC::eParameterDataType m_DataType;
		std::string m_sDefaultValue;
		// In the string form of state machine parameters. The declared default if the document has no leaf.
		std::string m_sValue;
		bool m_bPresent;
		AMC::PEnumDefinition m_pEnumDefinition;
	};

	// Lists the parameters mapped to sSchemaType, sorted by path.
	static std::vector<sDocumentParameter> describeDocumentParameters(AMC::PStateMachineData pStateMachineData, const std::string& sSchemaType, const std::string& sXMLString);

	// Values are given in the string form of state machine parameters. Asset parameters can not be set.
	static std::string setDocumentParameterValues(AMC::PStateMachineData pStateMachineData, const std::string& sSchemaType, const std::string& sXMLString, const std::map<std::string, std::string>& values);

	// Builds a document from the declared defaults of the parameters mapped to sSchemaType. No mapping is required.
	static std::string buildDocumentFromParameterDefaults(AMC::PStateMachineData pStateMachineData, const std::string& sSchemaType, const std::string& sTypeName, const std::string& sXSDString, uint32_t nSchemaVersion);

	// Writes the values of a document to the parameters mapped to sSchemaType. Missing leaves fall back to the declared default.
	static uint32_t applyDocumentToParameters(AMC::PStateMachineData pStateMachineData, const std::string& sSchemaType, const std::string& sXMLString, const std::string& sSourceDescription);

	CMachineConfigurationType(LibMCData::PMachineConfigurationType pMachineConfigurationType, AMC::PStateMachineData pStateMachineData, LibMCData::PDataModel pDataModel = nullptr, AMC::PResourcePackage pResourcePackage = nullptr);

	virtual ~CMachineConfigurationType();

	std::string GetUUID() override;

	std::string GetName() override;

	std::string GetSchemaType() override;

	std::string GetTimestamp() override;

	IMachineConfigurationXSD* GetLatestXSD() override;
		
	IMachineConfigurationXSDIterator* ListXSDVersions() override;

	LibMCEnv_uint32 GetLatestXSDNumericVersion() override;

	IMachineConfigurationXSD* RegisterNewXSD(const std::string& sXSDString, const LibMCEnv_uint32 nXSDVersion) override;

	IMachineConfigurationXSD* RegisterXSDFromResource(const std::string& sXSDResourceName, const std::string& sDefaultXMLResourceName, const LibMCEnv_uint32 nXSDVersion, const bool bFailIfExisting) override;

	IMachineConfigurationVersion* CreateDefaultConfiguration(const std::string& sXSDUUID, const std::string& sDefaultXML, const std::string& sTimeStampUTC) override;

	IMachineConfigurationXSD* FindXSDByNumericVersion(const LibMCEnv_uint32 nXSDVersion) override;

	IMachineConfigurationXSD* FindXSDByUUID(const std::string& sXSDUUID) override;

	IMachineConfigurationVersionIterator* ListAllConfigurationVersions() override;
		
	IMachineConfigurationVersionIterator* ListConfigurationVersionsForXSD(const std::string& sXSDUUID) override;

	IMachineConfigurationVersion* FindConfigurationVersionByUUID(const std::string& sVersionUUID) override;

	IMachineConfigurationVersion* GetActiveConfigurationVersion() override;
	
	IMachineConfigurationVersion* GetLatestConfigurationVersion() override;
		
	IXMLDocument* GetActiveConfigurationXML() override;

	IXMLDocument* GetLatestConfigurationXML() override;
	
	void SetActiveConfigurationVersion(const std::string& sVersionUUID) override;

	IMachineConfiguration* GetActiveConfiguration() override;

	IMachineConfiguration* EnsureActiveConfiguration() override;

	IMachineConfigurationXSD* EnsureXSDVersion(const std::string& sXSDString, const LibMCEnv_uint32 nXSDVersion, const std::string& sDefaultXML) override;

	IMachineConfigurationXSD* EnsureXSDVersionFromParameterDefaults(const std::string& sXSDString, const LibMCEnv_uint32 nXSDVersion) override;

	LibMCEnv_uint32 SynchronizeParameters() override;

	IMachineConfigurationVersion* ResetToParameterDefaults(const std::string& sUserUUID, const std::string& sName) override;

	std::string GetSynchronizedVersionUUID() override;

	LibMCEnv_uint32 GetRuntimeSchemaVersion() override;

	std::string GetBranchHeadUUID(const LibMCEnv_uint32 nSchemaVersion) override;

	void SetXSDMinReaderVersion(const LibMCEnv_uint32 nXSDVersion, const LibMCEnv_uint32 nMinReaderVersion) override;

	void AddMoveMigrationStep(const LibMCEnv_uint32 nTargetSchemaVersion, const std::string& sFromPath, const std::string& sToPath) override;

	void AddLinearConversionMigrationStep(const LibMCEnv_uint32 nTargetSchemaVersion, const std::string& sPath, const LibMCEnv_double dFactor, const LibMCEnv_double dOffset) override;

	IMachineConfigurationVersion* RestoreVersion(const std::string& sVersionUUID, const std::string& sUserUUID) override;

	IMachineConfigurationAsset* ImportAssetFromBuffer(const std::string& sAssetClass, const std::string& sFileName, const std::string& sMimeType, const LibMCEnv_uint64 nBufferBufferSize, const LibMCEnv_uint8* pBufferBuffer, const std::string& sUserUUID) override;

	IMachineConfigurationAsset* ImportAssetFromStream(const std::string& sAssetClass, const std::string& sStreamUUID, const std::string& sUserUUID) override;

	IMachineConfigurationAsset* ImportAssetFromResource(const std::string& sAssetClass, const std::string& sResourceName) override;

	IMachineConfigurationAsset* FindAssetByUUID(const std::string& sAssetUUID) override;

	IMachineConfigurationAssetIterator* ListAssets(const std::string& sAssetClass) override;

	IMachineConfigurationVersionIterator* ListVersionsReferencingAsset(const std::string& sAssetUUID) override;

	// Used by the upload handler: imports a finished storage stream with an explicit origin.
	LibMCData::PMachineConfigurationAsset importAssetFromStreamInternal(const std::string& sAssetClass, const std::string& sStreamUUID, const std::string& sUserUUID, const std::string& sOrigin);
};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_MACHINECONFIGURATIONTYPE
