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


Abstract: This is the class declaration of CMachineConfiguration

*/


#ifndef __LIBMCENV_MACHINECONFIGURATION
#define __LIBMCENV_MACHINECONFIGURATION

#include "libmcenv_interfaces.hpp"

// Parent classes
#include "libmcenv_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.
#include "libmcdata_dynamic.hpp"
#include "amc_xmldocument.hpp"
#include "amc_scalarfunction.hpp"
#include "amc_assetdefinition.hpp"
#include "amc_statemachinedata.hpp"

namespace LibMCEnv {
namespace Impl {


/*************************************************************************************************************************
 Class declaration of CMachineConfiguration 
**************************************************************************************************************************/

class CMachineConfiguration : public virtual IMachineConfiguration, public virtual CBase {
private:

	// Owning configuration type, used to activate newly committed versions. May be null.
	LibMCData::PMachineConfigurationType m_pDataType;

	// The configuration version this working copy is based on. Rebased after each commit.
	// Null for documents that are not stored as configuration versions (e.g. library settings).
	LibMCData::PMachineConfigurationVersion m_pBaseVersion;

	// Schema type that parameters are mapped to with configschema.
	std::string m_sSchemaType;

	// In-memory, mutable copy of the configuration XML.
	AMC::PXMLDocumentInstance m_pXMLDocument;

	// Cached default namespace of the document.
	std::string m_sDefaultNamespace;

	bool m_bDirty;

	// Used to read asset content. May be null.
	LibMCData::PDataModel m_pDataModel;

	// Used to find the scalar function/asset declaration a path is mapped to. May be null.
	AMC::PStateMachineData m_pStateMachineData;

	// Resolves a slash-separated path to a leaf node. Returns null if a segment is missing and bCreate is false.
	AMC::PXMLDocumentNodeInstance resolvePathNode(const std::string& sPath, bool bCreate);

	void findMappedDefinitions(const std::string& sPath, AMC::PScalarFunctionDefinition& pScalarFunctionDefinition, AMC::PAssetDefinition& pAssetDefinition);
	void findMappedListDefinitions(const std::string& sPath, AMC::PEnumDefinition& pEnumDefinition, AMC::PUUIDListDefinition& pUUIDListDefinition);

	IMachineConfigurationVersion* commitInternal(const std::string& sUserUUID, const std::string& sName, bool bActivate);

public:

	CMachineConfiguration(LibMCData::PMachineConfigurationType pDataType, LibMCData::PMachineConfigurationVersion pBaseVersion, LibMCData::PDataModel pDataModel = nullptr, AMC::PStateMachineData pStateMachineData = nullptr);

	// Read access to a document that is not a configuration version. Committing is not possible.
	// Asset references can only be read if pDataType is given.
	CMachineConfiguration(const std::string& sSchemaType, const std::string& sXMLString, AMC::PStateMachineData pStateMachineData, LibMCData::PMachineConfigurationType pDataType = nullptr);

	std::string getXMLString();

	// Returns true if the leaf node exists, regardless of its kind.
	bool hasLeafNode(const std::string& sPath);

	// Reads and validates a scalar function leaf. A null declaration only checks the basic rules.
	AMC::PScalarFunction readScalarFunction(const std::string& sPath, AMC::PScalarFunctionDefinition pScalarFunctionDefinition);

	// Returns the nil UUID if no asset is assigned. Otherwise checks that the asset exists, matches the
	// recorded checksum and, if a declaration is given, has the declared asset class.
	std::string readAssetUUID(const std::string& sPath, AMC::PAssetDefinition pAssetDefinition);

	// Reads and validates a UUID list leaf. A null declaration only checks the basic rules.
	AMC::PUUIDList readUUIDList(const std::string& sPath, AMC::PUUIDListDefinition pUUIDListDefinition);

	virtual ~CMachineConfiguration();

	std::string GetVersionUUID() override;

	LibMCEnv_uint32 GetNumericVersion() override;

	std::string GetXSDUUID() override;

	IXMLDocument * GetXMLDocument() override;

	bool HasParameter(const std::string & sPath) override;

	std::string GetStringParameter(const std::string & sPath) override;

	LibMCEnv_int64 GetIntegerParameter(const std::string & sPath, const LibMCEnv_int64 nMinValue, const LibMCEnv_int64 nMaxValue) override;

	LibMCEnv_double GetDoubleParameter(const std::string & sPath, const LibMCEnv_double dMinValue, const LibMCEnv_double dMaxValue) override;

	bool GetBoolParameter(const std::string & sPath) override;

	std::string GetStringParameterDef(const std::string & sPath, const std::string & sDefaultValue) override;

	LibMCEnv_int64 GetIntegerParameterDef(const std::string & sPath, const LibMCEnv_int64 nMinValue, const LibMCEnv_int64 nMaxValue, const LibMCEnv_int64 nDefaultValue) override;

	LibMCEnv_double GetDoubleParameterDef(const std::string & sPath, const LibMCEnv_double dMinValue, const LibMCEnv_double dMaxValue, const LibMCEnv_double dDefaultValue) override;

	bool GetBoolParameterDef(const std::string & sPath, const bool bDefaultValue) override;

	void SetStringParameter(const std::string & sPath, const std::string & sValue) override;

	void SetIntegerParameter(const std::string & sPath, const LibMCEnv_int64 nValue) override;

	void SetDoubleParameter(const std::string & sPath, const LibMCEnv_double dValue) override;

	void SetBoolParameter(const std::string & sPath, const bool bValue) override;

	bool HasScalarFunction(const std::string & sPath) override;

	IScalarFunction * GetScalarFunction(const std::string & sPath) override;

	void SetScalarFunction(const std::string & sPath, IScalarFunction* pScalarFunctionInstance) override;

	bool HasAsset(const std::string & sPath) override;

	IMachineConfigurationAsset * GetAsset(const std::string & sPath) override;

	void SetAsset(const std::string & sPath, const std::string & sAssetUUID) override;

	bool HasUUIDList(const std::string & sPath) override;

	IUUIDList * GetUUIDList(const std::string & sPath) override;

	void SetUUIDList(const std::string & sPath, IUUIDList* pUUIDListInstance) override;

	bool HasChanges() override;

	IMachineConfigurationVersion * Commit(const std::string & sUserUUID, const std::string & sName) override;

	IMachineConfigurationVersion * CommitAndActivate(const std::string & sUserUUID, const std::string & sName) override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_MACHINECONFIGURATION
