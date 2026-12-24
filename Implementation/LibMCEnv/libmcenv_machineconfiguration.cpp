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


Abstract: This is a stub class definition of CMachineConfiguration

*/

#include "libmcenv_machineconfiguration.hpp"
#include "libmcenv_interfaceexception.hpp"

// Include custom headers here.
#include "libmcenv_xmldocument.hpp"
#include "libmcenv_xmldocumentnode.hpp"
#include "libmcenv_machineconfigurationversion.hpp"
#include "libmcenv_machineconfigurationasset.hpp"
#include "libmcenv_machineconfigurationleaf.hpp"
#include "libmcenv_scalarfunction.hpp"
#include "libmcenv_enumeration.hpp"
#include "libmcenv_uuidlist.hpp"
#include "amc_parametergroup.hpp"
#include "common_utils.hpp"

#include <memory>

using namespace LibMCEnv::Impl;

// Configuration leaf values are stored in the "value" attribute by convention.
#define MACHINECONFIGURATION_VALUEATTRIBUTE "value"

/*************************************************************************************************************************
 Class definition of CMachineConfiguration 
**************************************************************************************************************************/

CMachineConfiguration::CMachineConfiguration(LibMCData::PMachineConfigurationType pDataType, LibMCData::PMachineConfigurationVersion pBaseVersion, LibMCData::PDataModel pDataModel, AMC::PStateMachineData pStateMachineData)
    : m_pDataType(pDataType), m_pBaseVersion(pBaseVersion), m_bDirty(false), m_pDataModel(pDataModel), m_pStateMachineData(pStateMachineData)
{
    if (pBaseVersion.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

    if (pDataType.get() != nullptr)
        m_sSchemaType = pDataType->GetSchemaType();

    m_pXMLDocument = std::make_shared<AMC::CXMLDocumentInstance>();
    m_pXMLDocument->parseXMLString(pBaseVersion->GetConfigurationXMLString());

    auto pDefaultNamespace = m_pXMLDocument->GetDefaultNamespace();
    if (pDefaultNamespace.get() != nullptr)
        m_sDefaultNamespace = pDefaultNamespace->getNameSpaceName();
}

CMachineConfiguration::CMachineConfiguration(const std::string& sSchemaType, const std::string& sXMLString, AMC::PStateMachineData pStateMachineData, LibMCData::PMachineConfigurationType pDataType)
    : m_pDataType(pDataType), m_sSchemaType(sSchemaType), m_bDirty(false), m_pStateMachineData(pStateMachineData)
{
    m_pXMLDocument = std::make_shared<AMC::CXMLDocumentInstance>();
    m_pXMLDocument->parseXMLString(sXMLString);

    auto pDefaultNamespace = m_pXMLDocument->GetDefaultNamespace();
    if (pDefaultNamespace.get() != nullptr)
        m_sDefaultNamespace = pDefaultNamespace->getNameSpaceName();
}

CMachineConfiguration::~CMachineConfiguration()
{
}

std::string CMachineConfiguration::getXMLString()
{
    return m_pXMLDocument->SaveToString(true);
}

AMC::PXMLDocumentNodeInstance CMachineConfiguration::resolvePathNode(const std::string& sPath, bool bCreate)
{
    if (sPath.empty())
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "empty configuration parameter path");

    auto pNameSpace = m_pXMLDocument->GetDefaultNamespace();
    auto pNode = m_pXMLDocument->GetRootNode();

    size_t nStart = 0;
    while (nStart <= sPath.length()) {
        size_t nPos = sPath.find('/', nStart);
        std::string sSegment = (nPos == std::string::npos) ? sPath.substr(nStart) : sPath.substr(nStart, nPos - nStart);

        if (!sSegment.empty()) {
            auto pChild = pNode->FindChild(pNameSpace.get(), sSegment, false);
            if (pChild.get() == nullptr) {
                if (!bCreate)
                    return nullptr;
                pChild = pNode->AddChild(pNameSpace, sSegment);
            }
            pNode = pChild;
        }

        if (nPos == std::string::npos)
            break;
        nStart = nPos + 1;
    }

    return pNode;
}

std::string CMachineConfiguration::GetVersionUUID()
{
    if (m_pBaseVersion.get() == nullptr)
        return "";
    return m_pBaseVersion->GetVersionUUID();
}

LibMCEnv_uint32 CMachineConfiguration::GetNumericVersion()
{
    if (m_pBaseVersion.get() == nullptr)
        return 0;
    return m_pBaseVersion->GetNumericVersion();
}

std::string CMachineConfiguration::GetXSDUUID()
{
    if (m_pBaseVersion.get() == nullptr)
        return "";
    return m_pBaseVersion->GetXSDUUID();
}

LibMCEnv::Impl::IXMLDocument * CMachineConfiguration::GetXMLDocument()
{
    return new CXMLDocument(m_pXMLDocument);
}

bool CMachineConfiguration::HasParameter(const std::string & sPath)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        return false;

    return pLeaf->HasAttribute(m_pXMLDocument->GetDefaultNamespace().get(), MACHINECONFIGURATION_VALUEATTRIBUTE);
}

std::string CMachineConfiguration::GetStringParameter(const std::string & sPath)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "configuration parameter not found: " + sPath);

    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    return leaf.GetAttributeValue(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE);
}

LibMCEnv_int64 CMachineConfiguration::GetIntegerParameter(const std::string & sPath, const LibMCEnv_int64 nMinValue, const LibMCEnv_int64 nMaxValue)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "configuration parameter not found: " + sPath);

    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    return leaf.GetAttributeIntegerValue(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, nMinValue, nMaxValue);
}

LibMCEnv_double CMachineConfiguration::GetDoubleParameter(const std::string & sPath, const LibMCEnv_double dMinValue, const LibMCEnv_double dMaxValue)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "configuration parameter not found: " + sPath);

    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    return leaf.GetAttributeDoubleValue(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, dMinValue, dMaxValue);
}

bool CMachineConfiguration::GetBoolParameter(const std::string & sPath)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "configuration parameter not found: " + sPath);

    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    return leaf.GetAttributeBoolValue(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE);
}

std::string CMachineConfiguration::GetStringParameterDef(const std::string & sPath, const std::string & sDefaultValue)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        return sDefaultValue;

    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    return leaf.GetAttributeValueDef(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, sDefaultValue);
}

LibMCEnv_int64 CMachineConfiguration::GetIntegerParameterDef(const std::string & sPath, const LibMCEnv_int64 nMinValue, const LibMCEnv_int64 nMaxValue, const LibMCEnv_int64 nDefaultValue)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        return nDefaultValue;

    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    return leaf.GetAttributeIntegerValueDef(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, nMinValue, nMaxValue, nDefaultValue);
}

LibMCEnv_double CMachineConfiguration::GetDoubleParameterDef(const std::string & sPath, const LibMCEnv_double dMinValue, const LibMCEnv_double dMaxValue, const LibMCEnv_double dDefaultValue)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        return dDefaultValue;

    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    return leaf.GetAttributeDoubleValueDef(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, dMinValue, dMaxValue, dDefaultValue);
}

bool CMachineConfiguration::GetBoolParameterDef(const std::string & sPath, const bool bDefaultValue)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        return bDefaultValue;

    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    return leaf.GetAttributeBoolValueDef(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, bDefaultValue);
}

void CMachineConfiguration::SetStringParameter(const std::string & sPath, const std::string & sValue)
{
    AMC::PEnumDefinition pEnumDefinition;
    AMC::PUUIDListDefinition pUUIDListDefinition;
    findMappedListDefinitions(sPath, pEnumDefinition, pUUIDListDefinition);
    if (pEnumDefinition.get() != nullptr) {
        CEnumeration::translateEnumErrors([&]() {
            pEnumDefinition->checkSelectableValue(sValue);
        });
    }

    auto pLeaf = resolvePathNode(sPath, true);
    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    if (leaf.HasAttribute(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE))
        leaf.SetAttributeValue(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, sValue);
    else
        leaf.AddAttribute(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, sValue);
    m_bDirty = true;
}

void CMachineConfiguration::SetIntegerParameter(const std::string & sPath, const LibMCEnv_int64 nValue)
{
    auto pLeaf = resolvePathNode(sPath, true);
    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    if (leaf.HasAttribute(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE))
        leaf.SetAttributeIntegerValue(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, nValue);
    else
        leaf.AddIntegerAttribute(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, nValue);
    m_bDirty = true;
}

void CMachineConfiguration::SetDoubleParameter(const std::string & sPath, const LibMCEnv_double dValue)
{
    auto pLeaf = resolvePathNode(sPath, true);
    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    if (leaf.HasAttribute(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE))
        leaf.SetAttributeDoubleValue(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, dValue);
    else
        leaf.AddDoubleAttribute(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, dValue);
    m_bDirty = true;
}

void CMachineConfiguration::SetBoolParameter(const std::string & sPath, const bool bValue)
{
    auto pLeaf = resolvePathNode(sPath, true);
    CXMLDocumentNode leaf(m_pXMLDocument, pLeaf);
    if (leaf.HasAttribute(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE))
        leaf.SetAttributeValue(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, bValue ? "true" : "false");
    else
        leaf.AddBoolAttribute(m_sDefaultNamespace, MACHINECONFIGURATION_VALUEATTRIBUTE, bValue);
    m_bDirty = true;
}

void CMachineConfiguration::findMappedDefinitions(const std::string& sPath, AMC::PScalarFunctionDefinition& pScalarFunctionDefinition, AMC::PAssetDefinition& pAssetDefinition)
{
    pScalarFunctionDefinition = nullptr;
    pAssetDefinition = nullptr;

    if ((m_pStateMachineData.get() == nullptr) || m_sSchemaType.empty())
        return;

    AMC::PParameterGroup pGroup;
    std::string sParameterName;
    if (m_pStateMachineData->findConfigurationMappedParameter(m_sSchemaType, sPath, pGroup, sParameterName)) {
        pScalarFunctionDefinition = pGroup->getScalarFunctionDefinitionByName(sParameterName);
        pAssetDefinition = pGroup->getAssetDefinitionByName(sParameterName);
    }
}

void CMachineConfiguration::findMappedListDefinitions(const std::string& sPath, AMC::PEnumDefinition& pEnumDefinition, AMC::PUUIDListDefinition& pUUIDListDefinition)
{
    pEnumDefinition = nullptr;
    pUUIDListDefinition = nullptr;

    if ((m_pStateMachineData.get() == nullptr) || m_sSchemaType.empty())
        return;

    AMC::PParameterGroup pGroup;
    std::string sParameterName;
    if (m_pStateMachineData->findConfigurationMappedParameter(m_sSchemaType, sPath, pGroup, sParameterName)) {
        pEnumDefinition = pGroup->getEnumDefinitionByName(sParameterName);
        pUUIDListDefinition = pGroup->getUUIDListDefinitionByName(sParameterName);
    }
}

AMC::PUUIDList CMachineConfiguration::readUUIDList(const std::string& sPath, AMC::PUUIDListDefinition pUUIDListDefinition)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "configuration UUID list not found: " + sPath);

    auto items = CMachineConfigurationLeaf::readUUIDListItems(m_pXMLDocument.get(), pLeaf.get(), sPath);

    AMC::PUUIDList pUUIDList;
    CUUIDList::translateUUIDListErrors([&]() {
        pUUIDList = std::make_shared<AMC::CUUIDList>(items, pUUIDListDefinition.get());
    });
    return pUUIDList;
}

bool CMachineConfiguration::HasUUIDList(const std::string & sPath)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        return false;

    return CMachineConfigurationLeaf::isUUIDListLeaf(m_pXMLDocument.get(), pLeaf.get());
}

IUUIDList * CMachineConfiguration::GetUUIDList(const std::string & sPath)
{
    AMC::PEnumDefinition pEnumDefinition;
    AMC::PUUIDListDefinition pUUIDListDefinition;
    findMappedListDefinitions(sPath, pEnumDefinition, pUUIDListDefinition);

    return new CUUIDList(readUUIDList(sPath, pUUIDListDefinition));
}

void CMachineConfiguration::SetUUIDList(const std::string & sPath, IUUIDList* pUUIDListInstance)
{
    auto pUUIDListObject = dynamic_cast<CUUIDList*>(pUUIDListInstance);
    if (pUUIDListObject == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

    AMC::PEnumDefinition pEnumDefinition;
    AMC::PUUIDListDefinition pUUIDListDefinition;
    findMappedListDefinitions(sPath, pEnumDefinition, pUUIDListDefinition);

    auto pUUIDList = pUUIDListObject->makeUUIDList(pUUIDListDefinition.get());

    auto pLeaf = resolvePathNode(sPath, true);
    CMachineConfigurationLeaf::writeUUIDList(m_pXMLDocument.get(), pLeaf.get(), pUUIDList->getItems());
    m_bDirty = true;
}

bool CMachineConfiguration::hasLeafNode(const std::string& sPath)
{
    return resolvePathNode(sPath, false).get() != nullptr;
}

AMC::PScalarFunction CMachineConfiguration::readScalarFunction(const std::string& sPath, AMC::PScalarFunctionDefinition pScalarFunctionDefinition)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "configuration scalar function not found: " + sPath);

    auto points = CMachineConfigurationLeaf::readScalarFunctionPoints(m_pXMLDocument.get(), pLeaf.get(), sPath);

    AMC::PScalarFunction pScalarFunction;
    CScalarFunction::translateScalarFunctionErrors([&]() {
        pScalarFunction = std::make_shared<AMC::CScalarFunction>(points, pScalarFunctionDefinition);
    });
    return pScalarFunction;
}

std::string CMachineConfiguration::readAssetUUID(const std::string& sPath, AMC::PAssetDefinition pAssetDefinition)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "configuration asset not found: " + sPath);

    if (!CMachineConfigurationLeaf::hasAssetReference(m_pXMLDocument.get(), pLeaf.get()))
        return AMCCommon::CUtils::createEmptyUUID();

    std::string sAssetUUID = CMachineConfigurationLeaf::readAssetUUID(m_pXMLDocument.get(), pLeaf.get());
    std::string sSHA256 = CMachineConfigurationLeaf::readAssetSHA256(m_pXMLDocument.get(), pLeaf.get());

    if (m_pDataType.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "asset references require a machine configuration type");

    auto pAsset = m_pDataType->FindAssetByUUID(sAssetUUID);
    if (pAsset.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, sPath + ": " + sAssetUUID);

    if (sSHA256.empty() || (AMCCommon::CUtils::normalizeSHA256String(sSHA256) != AMCCommon::CUtils::normalizeSHA256String(pAsset->GetSHA256())))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETMISMATCH, sPath + ": sha256 does not match asset " + sAssetUUID);

    if ((pAssetDefinition.get() != nullptr) && (pAsset->GetAssetClass() != pAssetDefinition->getAssetClass()))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETMISMATCH, sPath + ": asset class " + pAsset->GetAssetClass() + " does not match declared class " + pAssetDefinition->getAssetClass());

    return pAsset->GetUUID();
}

bool CMachineConfiguration::HasScalarFunction(const std::string & sPath)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        return false;

    return CMachineConfigurationLeaf::hasScalarFunctionPoints(m_pXMLDocument.get(), pLeaf.get());
}

IScalarFunction * CMachineConfiguration::GetScalarFunction(const std::string & sPath)
{
    AMC::PScalarFunctionDefinition pScalarFunctionDefinition;
    AMC::PAssetDefinition pAssetDefinition;
    findMappedDefinitions(sPath, pScalarFunctionDefinition, pAssetDefinition);

    return new CScalarFunction(readScalarFunction(sPath, pScalarFunctionDefinition));
}

void CMachineConfiguration::SetScalarFunction(const std::string & sPath, IScalarFunction* pScalarFunctionInstance)
{
    auto pScalarFunctionObject = dynamic_cast<CScalarFunction*>(pScalarFunctionInstance);
    if (pScalarFunctionObject == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

    AMC::PScalarFunctionDefinition pScalarFunctionDefinition;
    AMC::PAssetDefinition pAssetDefinition;
    findMappedDefinitions(sPath, pScalarFunctionDefinition, pAssetDefinition);

    auto& points = pScalarFunctionObject->getScalarFunctionInstance()->getPoints();
    if (pScalarFunctionDefinition.get() != nullptr) {
        CScalarFunction::translateScalarFunctionErrors([&]() {
            pScalarFunctionDefinition->validatePoints(points);
        });
    }

    std::string sXUnit = (pScalarFunctionDefinition.get() != nullptr) ? pScalarFunctionDefinition->getXUnit() : "";
    std::string sYUnit = (pScalarFunctionDefinition.get() != nullptr) ? pScalarFunctionDefinition->getYUnit() : "";

    auto pLeaf = resolvePathNode(sPath, true);
    CMachineConfigurationLeaf::writeScalarFunction(m_pXMLDocument.get(), pLeaf.get(), points, sXUnit, sYUnit);
    m_bDirty = true;
}

bool CMachineConfiguration::HasAsset(const std::string & sPath)
{
    auto pLeaf = resolvePathNode(sPath, false);
    if (pLeaf.get() == nullptr)
        return false;

    return CMachineConfigurationLeaf::hasAssetReference(m_pXMLDocument.get(), pLeaf.get());
}

IMachineConfigurationAsset * CMachineConfiguration::GetAsset(const std::string & sPath)
{
    AMC::PScalarFunctionDefinition pScalarFunctionDefinition;
    AMC::PAssetDefinition pAssetDefinition;
    findMappedDefinitions(sPath, pScalarFunctionDefinition, pAssetDefinition);

    std::string sAssetUUID = readAssetUUID(sPath, pAssetDefinition);
    if (!AMCCommon::CUtils::stringIsNonEmptyUUIDString(sAssetUUID))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTSET, sPath);

    return new CMachineConfigurationAsset(m_pDataType->FindAssetByUUID(sAssetUUID), m_pDataModel);
}

void CMachineConfiguration::SetAsset(const std::string & sPath, const std::string & sAssetUUID)
{
    if (m_pDataType.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "asset references require a machine configuration type");

    auto pAsset = m_pDataType->FindAssetByUUID(AMCCommon::CUtils::normalizeUUIDString(sAssetUUID));
    if (pAsset.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, sAssetUUID);

    AMC::PScalarFunctionDefinition pScalarFunctionDefinition;
    AMC::PAssetDefinition pAssetDefinition;
    findMappedDefinitions(sPath, pScalarFunctionDefinition, pAssetDefinition);

    if ((pAssetDefinition.get() != nullptr) && (pAsset->GetAssetClass() != pAssetDefinition->getAssetClass()))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETMISMATCH, sPath + ": asset class " + pAsset->GetAssetClass() + " does not match declared class " + pAssetDefinition->getAssetClass());

    auto pLeaf = resolvePathNode(sPath, true);
    CMachineConfigurationLeaf::writeAssetReference(m_pXMLDocument.get(), pLeaf.get(), pAsset);
    m_bDirty = true;
}

bool CMachineConfiguration::HasChanges()
{
    return m_bDirty;
}

IMachineConfigurationVersion* CMachineConfiguration::commitInternal(const std::string& sUserUUID, const std::string& sName, bool bActivate)
{
    if (m_pBaseVersion.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "this configuration document can not be committed");

    std::string sCheckedName = CMachineConfigurationVersion::checkVersionName(sName);

    auto assetLeaves = CMachineConfigurationLeaf::collectAssetLeaves(m_pXMLDocument.get());
    CMachineConfigurationLeaf::validateAssetLeaves(m_pDataType, assetLeaves);

    std::string sXMLString = m_pXMLDocument->SaveToString(false);

    uint32_t nRuntimeSchemaVersion = 0;
    if ((m_pStateMachineData.get() != nullptr) && !m_sSchemaType.empty())
        nRuntimeSchemaVersion = m_pStateMachineData->getConfigurationRegistry()->getRuntimeSchemaVersion(m_sSchemaType);
    uint32_t nBaseSchemaVersion = m_pBaseVersion->GetSchemaVersion();
    bool bRuntimeSchema = (nRuntimeSchemaVersion != 0) && (nBaseSchemaVersion == nRuntimeSchemaVersion) && (m_pDataType.get() != nullptr);

    if (bActivate && (nRuntimeSchemaVersion != 0) && !bRuntimeSchema)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONFIGURATIONSCHEMAMISMATCH, "version " + m_pBaseVersion->GetVersionUUID() + " has schema version " + std::to_string(nBaseSchemaVersion) + ", this software writes " + std::to_string(nRuntimeSchemaVersion));

    if (bActivate && bRuntimeSchema) {
        // The working copy must be based on the current version: the newest edit, or a default version if nothing was edited yet.
        std::string sBaseUUID = AMCCommon::CUtils::normalizeUUIDString(m_pBaseVersion->GetVersionUUID());
        std::string sCurrentUUID = m_pDataType->GetLatestEditedVersionUUID(nRuntimeSchemaVersion);
        bool bConflict;
        if (sCurrentUUID.empty()) {
            std::string sBaseParentUUID = m_pBaseVersion->GetParentUUID();
            bConflict = !(sBaseParentUUID.empty() || (sBaseParentUUID == AMCCommon::CUtils::createEmptyUUID()));
        }
        else {
            bConflict = (AMCCommon::CUtils::normalizeUUIDString(sCurrentUUID) != sBaseUUID);
        }

        if (bConflict)
            throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONFIGURATIONVERSIONCONFLICT, m_sSchemaType + ": current version is " + sCurrentUUID + ", working copy is based on " + sBaseUUID);
    }

    auto pNewDataVersion = m_pBaseVersion->CreateChildVersion(m_pBaseVersion->GetXSDUUID(), sXMLString, sUserUUID, sCheckedName, "");
    if (pNewDataVersion.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "could not create new configuration version");

    CMachineConfigurationLeaf::recordAssetReferences(pNewDataVersion, assetLeaves);

    if (bActivate && (m_pDataType.get() != nullptr))
        m_pDataType->SetActiveConfigurationVersion(pNewDataVersion->GetVersionUUID());

    // Rebase the working copy on the newly committed version so subsequent commits chain correctly.
    m_pBaseVersion = pNewDataVersion;
    m_bDirty = false;

    return new CMachineConfigurationVersion(pNewDataVersion);
}

IMachineConfigurationVersion * CMachineConfiguration::Commit(const std::string & sUserUUID, const std::string & sName)
{
    return commitInternal(sUserUUID, sName, false);
}

IMachineConfigurationVersion * CMachineConfiguration::CommitAndActivate(const std::string & sUserUUID, const std::string & sName)
{
    return commitInternal(sUserUUID, sName, true);
}
