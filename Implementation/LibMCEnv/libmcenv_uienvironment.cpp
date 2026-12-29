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


Abstract: This is a stub class definition of CUIEnvironment

*/

#include "libmcenv_uienvironment.hpp"
#include "libmcenv_interfaceexception.hpp"
#include "libmcenv_xmldocument.hpp"
#include "libmcenv_discretefielddata2d.hpp"
#include "libmcenv_usermanagementhandler.hpp"
#include "libmcenv_journalhandler_current.hpp"
#include "libmcenv_dataseries.hpp"
#include "libmcenv_datetime.hpp"
#include "libmcenv_scenehandler.hpp"
#include "libmcenv_meshobject.hpp"
#include "libmcenv_modeldatacomponentinstance.hpp"
#include "libmcenv_persistentmeshobject.hpp"
#include "libmcenv_alert.hpp"
#include "libmcenv_alertiterator.hpp"
#include "libmcenv_cryptocontext.hpp"
#include "libmcenv_tempstreamwriter.hpp"
#include "libmcenv_zipstreamwriter.hpp"
#include "libmcenv_imageloader.hpp"
#include "libmcenv_videostream.hpp"
#include "libmcenv_machineconfigurationhandler.hpp"
#include "libmcenv_libraryhandler.hpp"
#include "libmcenv_scalarfunction.hpp"
#include "libmcenv_enumeration.hpp"
#include "libmcenv_uuidlist.hpp"
#include "libmcenv_formula.hpp"
#include "libmcenv_operationsequencehandler.hpp"
#include "libmcenv_operationsequenceerrors.hpp"
#include "amc_operationsequencehandler.hpp"

#include "amc_systemstate.hpp"
#include "amc_streamregistry.hpp"
#include "amc_accesscontrol.hpp"
#include "amc_meshhandler.hpp"
#include "amc_dataserieshandler.hpp"
#include "amc_alerthandler.hpp"
#include "libmcenv_signaltrigger.hpp"
#include "libmcenv_imagedata.hpp"
#include "libmcenv_testenvironment.hpp"
#include "libmcenv_build.hpp"
#include "libmcenv_builditerator.hpp"
#include "libmcenv_buildexecution.hpp"
#include "libmcenv_streamreader.hpp"
#include "libmcenv_datatable.hpp"
#include "libmcenv_jsonobject.hpp"

#include "amc_toolpathhandler.hpp"
#include "amc_logger.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_parameterhandler.hpp"
#include "amc_parametergroup.hpp"
#include "amc_ui_handler.hpp"
#include "amc_ui_frontendstate.hpp"
#include "libmcdata_dynamic.hpp"

// Include custom headers here.
#include "common_utils.hpp"

#include <cmath>
#include <sstream>

#define DOWNLOADFILENAME_MAXLENGTH 256

using namespace LibMCEnv::Impl;

/*************************************************************************************************************************
 Class definition of CUIEnvironment 
**************************************************************************************************************************/

uint32_t colorRGBtoInteger(const LibMCEnv::sColorRGB Color)
{
    int32_t nColorRed = (int32_t)round(Color.m_Red * 255.0);
    if (nColorRed < 0)
        nColorRed = 0;
    if (nColorRed > 255)
        nColorRed = 255;

    int32_t nColorGreen = (int32_t)round(Color.m_Green * 255.0);
    if (nColorGreen < 0)
        nColorGreen = 0;
    if (nColorGreen > 255)
        nColorGreen = 255;

    int32_t nColorBlue = (int32_t)round(Color.m_Blue * 255.0);
    if (nColorBlue < 0)
        nColorBlue = 0;
    if (nColorBlue > 255)
        nColorBlue = 255;

    return (uint32_t)nColorRed + (uint32_t)nColorGreen * 256 + (uint32_t)nColorBlue * 65536;
}


CUIEnvironment::CUIEnvironment(AMC::CUIHandler* pUIHandler, const std::string& sSenderUUID, const std::string& sSenderName, AMC::PAPIAuth pAPIAuth, const std::string& sTestEnvironmentPath)
    : 
      m_pUIHandler (pUIHandler),
      m_sLogSubSystem ("ui"),
      m_sSenderName (sSenderName),
      m_pAPIAuth (pAPIAuth)
{

    if (pAPIAuth.get () == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
    if (pUIHandler == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

    m_pUISystemState = pUIHandler->getUISystemState();
    m_pLogger = m_pUISystemState->getLogger();
    m_pEventFormValues = std::make_shared<AMC::CUIEventFormValues>(m_pUISystemState->getGlobalChronoInstance());

    if (!sSenderUUID.empty()) {
        m_sSenderUUID = (AMCCommon::CUtils::normalizeUUIDString(sSenderUUID));
    }
    else {
        m_sSenderUUID = AMCCommon::CUtils::createEmptyUUID();
    }

    m_ExternalEventParameters = std::make_shared<rapidjson::Document>();
    m_ExternalEventParameters->SetObject();

    m_ExternalEventReturnValues = std::make_shared<rapidjson::Document>();
    m_ExternalEventReturnValues->SetObject();

}

CUIEnvironment::~CUIEnvironment()
{

}

void CUIEnvironment::ActivateModalDialog(const std::string& sDialogName)
{
    m_ClientActions.push_back(std::make_shared<AMC::CUIClientAction_ActivateModalDialog> (sDialogName));
}

void CUIEnvironment::CloseModalDialog()
{
    m_ClientActions.push_back(std::make_shared<AMC::CUIClientAction_CloseModalDialog>());
}

void CUIEnvironment::ActivatePage(const std::string& sPageName)
{
    m_ClientActions.push_back(std::make_shared<AMC::CUIClientAction_ActivatePage>(sPageName));
}

void CUIEnvironment::StartStreamDownload(const std::string& sUUID, const std::string& sFilename)
{
    std::string sNormalizedUUID = AMCCommon::CUtils::normalizeUUIDString(sUUID);
    auto pDataModel = m_pUISystemState->getDataModel ();
    auto pStorage = pDataModel->CreateStorage ();

    if (!pStorage->StreamIsReady(sNormalizedUUID))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_DOWNLOADSTREAMDOESNOTEXIST, "Download stream does not exist: " + sNormalizedUUID);

    if (sFilename.empty ())
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_EMPTYDOWNLOADSTREAMFILENAME);

    if (sFilename.size () > DOWNLOADFILENAME_MAXLENGTH)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDDOWNLOADSTREAMFILENAME);

    if (!AMCCommon::CUtils::stringIsValidFileName(sFilename))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDDOWNLOADSTREAMFILENAME, "invalid download stream filename: " + sFilename);

    if (!m_pAPIAuth->userIsAuthorized ())
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_USERISNOTAUTHORIZED);

    std::string sUserUUID = m_pAPIAuth->getUserUUID();

    auto pGlobalChrono = m_pUISystemState->getGlobalChronoInstance();

    std::string sTicketUUID = m_pAPIAuth->createStreamDownloadTicket (sNormalizedUUID, sFilename);
    try {
        pStorage->CreateDownloadTicket (sTicketUUID, sNormalizedUUID, sFilename, m_pAPIAuth->getSessionUUID (), sUserUUID, pGlobalChrono->getUTCTimeStampInMicrosecondsSince1970 ());
    }
    catch (LibMCData::ELibMCDataException & E) {
        if (E.getErrorCode() == LIBMCDATA_ERROR_INVALIDCLIENTFILENAME)
            throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDDOWNLOADSTREAMFILENAME, E.what());
        throw;
    }

    m_ClientActions.push_back(std::make_shared<AMC::CUIClientAction_StreamDownload>(sTicketUUID, sFilename));
}



std::string CUIEnvironment::RetrieveEventSender()
{
    return m_sSenderName;
}

std::string CUIEnvironment::RetrieveEventSenderPage()
{
    std::vector<std::string> sPathNames;
    AMCCommon::CUtils::splitString(m_sSenderName, ".", sPathNames);

    if (sPathNames.empty())
        return "";

    return sPathNames.at(0);
}


std::string CUIEnvironment::RetrieveEventSenderUUID()
{
    return m_sSenderUUID;
}


bool CUIEnvironment::SenderHasTag(const std::string& sTag)
{
    if (sTag.empty())
        return false;

    // Tags are exposed as the sender element's "tags" UI property (a space-separated
    // list). Reading it fails for elements that do not declare tags (e.g. non-button
    // senders), which simply means "no such tag".
    std::string sTags;
    try {
        sTags = GetUIProperty(m_sSenderName, "tags");
    }
    catch (...) {
        return false;
    }

    std::stringstream tagStream(sTags);
    std::string sCurrentTag;
    while (tagStream >> sCurrentTag) {
        if (sCurrentTag == sTag)
            return true;
    }
    return false;
}


ISignalTrigger * CUIEnvironment::PrepareSignal(const std::string & sMachineInstance, const std::string & sSignalName)
{
    auto pSignalInstance = m_pUISystemState->getSignalHandler()->getInstance(sMachineInstance);

    if (!pSignalInstance->hasSignalDefinition(sSignalName))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNOTFINDSIGNALDEFINITON, "could not find signal definition: " + sMachineInstance + "/" + sSignalName);

    return new CSignalTrigger(m_pUISystemState->getSignalHandler(), sMachineInstance, sSignalName, m_pUISystemState->getGlobalChronoInstance ());
}

std::string CUIEnvironment::GetMachineState(const std::string & sMachineInstance)
{
    return m_pUISystemState->getStateMachineData()->getInstanceStateName (sMachineInstance);
}

void CUIEnvironment::LogMessage(const std::string & sLogString)
{	
    m_pLogger->logMessage(sLogString, m_sLogSubSystem, AMC::eLogLevel::Message);
}

void CUIEnvironment::LogWarning(const std::string & sLogString)
{	
    m_pLogger->logMessage(sLogString, m_sLogSubSystem, AMC::eLogLevel::Warning);
}

void CUIEnvironment::LogInfo(const std::string & sLogString)
{	
    m_pLogger->logMessage(sLogString, m_sLogSubSystem, AMC::eLogLevel::Info);
}



std::string CUIEnvironment::GetMachineParameter(const std::string& sMachineInstance, const std::string& sParameterGroup, const std::string& sParameterName)
{
    auto pParameterHandler = m_pUISystemState->getStateMachineData ()->getParameterHandler(sMachineInstance);
    auto pGroup = pParameterHandler->findGroup(sParameterGroup, true);
    return pGroup->getParameterValueByName(sParameterName);
}

std::string CUIEnvironment::GetMachineParameterAsUUID(const std::string& sMachineInstance, const std::string& sParameterGroup, const std::string& sParameterName)
{
    auto pParameterHandler = m_pUISystemState->getStateMachineData()->getParameterHandler(sMachineInstance);
    auto pGroup = pParameterHandler->findGroup(sParameterGroup, true);
    return pGroup->getParameterValueByName(sParameterName);
}

LibMCEnv_double CUIEnvironment::GetMachineParameterAsDouble(const std::string& sMachineInstance, const std::string& sParameterGroup, const std::string& sParameterName)
{
    auto pParameterHandler = m_pUISystemState->getStateMachineData()->getParameterHandler(sMachineInstance);
    auto pGroup = pParameterHandler->findGroup(sParameterGroup, true);
    return pGroup->getDoubleParameterValueByName(sParameterName);
}

LibMCEnv_int64 CUIEnvironment::GetMachineParameterAsInteger(const std::string& sMachineInstance, const std::string& sParameterGroup, const std::string& sParameterName)
{
    auto pParameterHandler = m_pUISystemState->getStateMachineData()->getParameterHandler(sMachineInstance);
    auto pGroup = pParameterHandler->findGroup(sParameterGroup, true);
    return pGroup->getIntParameterValueByName(sParameterName);
}

bool CUIEnvironment::GetMachineParameterAsBool(const std::string& sMachineInstance, const std::string& sParameterGroup, const std::string& sParameterName)
{
    auto pParameterHandler = m_pUISystemState->getStateMachineData()->getParameterHandler(sMachineInstance);
    auto pGroup = pParameterHandler->findGroup(sParameterGroup, true);
    return pGroup->getBoolParameterValueByName(sParameterName);
}

LibMCEnv_uint32 CUIEnvironment::GetMachineParameterGroupParameterCount(const std::string& sMachineInstance, const std::string& sParameterGroup)
{
    auto pParameterHandler = m_pUISystemState->getStateMachineData()->getParameterHandler(sMachineInstance);
    auto pGroup = pParameterHandler->findGroup(sParameterGroup, true);
    return pGroup->getParameterCount();
}

std::string CUIEnvironment::GetMachineParameterGroupParameterName(const std::string& sMachineInstance, const std::string& sParameterGroup, const LibMCEnv_uint32 nIndex)
{
    auto pParameterHandler = m_pUISystemState->getStateMachineData()->getParameterHandler(sMachineInstance);
    auto pGroup = pParameterHandler->findGroup(sParameterGroup, true);
    if (nIndex >= pGroup->getParameterCount())
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "parameter index out of range: " + sParameterGroup + "/" + std::to_string(nIndex));

    std::string sName, sDescription, sDefaultValue;
    pGroup->getParameterInfo(nIndex, sName, sDescription, sDefaultValue);
    return sName;
}

std::string CUIEnvironment::GetMachineParameterGroupParameterDescription(const std::string& sMachineInstance, const std::string& sParameterGroup, const LibMCEnv_uint32 nIndex)
{
    auto pParameterHandler = m_pUISystemState->getStateMachineData()->getParameterHandler(sMachineInstance);
    auto pGroup = pParameterHandler->findGroup(sParameterGroup, true);
    if (nIndex >= pGroup->getParameterCount())
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "parameter index out of range: " + sParameterGroup + "/" + std::to_string(nIndex));

    std::string sName, sDescription, sDefaultValue;
    pGroup->getParameterInfo(nIndex, sName, sDescription, sDefaultValue);
    return sDescription;
}

// Maps an internal parameter data type to the plugin-facing enum.
static LibMCEnv::eParameterDataType parameterDataTypeToEnum(AMC::eParameterDataType eType)
{
    switch (eType) {
        case AMC::eParameterDataType::String: return LibMCEnv::eParameterDataType::String;
        case AMC::eParameterDataType::UUID: return LibMCEnv::eParameterDataType::UUID;
        case AMC::eParameterDataType::Integer: return LibMCEnv::eParameterDataType::Integer;
        case AMC::eParameterDataType::Double: return LibMCEnv::eParameterDataType::Double;
        case AMC::eParameterDataType::Bool: return LibMCEnv::eParameterDataType::Bool;
        default: return LibMCEnv::eParameterDataType::Unknown;
    }
}

LibMCEnv::eParameterDataType CUIEnvironment::GetMachineParameterGroupParameterType(const std::string& sMachineInstance, const std::string& sParameterGroup, const std::string& sParameterName)
{
    auto pParameterHandler = m_pUISystemState->getStateMachineData()->getParameterHandler(sMachineInstance);
    auto pGroup = pParameterHandler->findGroup(sParameterGroup, true);
    return parameterDataTypeToEnum(pGroup->getParameterDataTypeByName(sParameterName));
}


AMC::PParameterGroup CUIEnvironment::getUIPropertyGroupForRead(const std::string& sElementPath, const std::string& sPropertyName)
{
    auto pClientVariableHandler = m_pAPIAuth->getLegacyParameterHandler(true);
    if (pClientVariableHandler == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    return m_pEventFormValues->groupForRead(pClientVariableHandler, sElementPath, sPropertyName);
}

AMC::PParameterGroup CUIEnvironment::getUIPropertyGroupForWrite(const std::string& sElementPath, const std::string& sPropertyName)
{
    auto pClientVariableHandler = m_pAPIAuth->getLegacyParameterHandler(true);
    if (pClientVariableHandler == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    return m_pEventFormValues->groupForWrite(pClientVariableHandler, sElementPath, sPropertyName);
}

void CUIEnvironment::capturePostedFormValue(const std::string& sElementPath, AMC::PParameterGroup pClientVariableGroup, const std::string& sPostedValue)
{
    m_pEventFormValues->capturePostedValue(sElementPath, pClientVariableGroup, sPostedValue);
}

std::string CUIEnvironment::GetUIProperty(const std::string& sElementPath, const std::string& sPropertyName) 
{   
    auto pGroup = getUIPropertyGroupForRead(sElementPath, sPropertyName);
    return pGroup->getParameterValueByName(sPropertyName);
}

std::string CUIEnvironment::GetUIPropertyAsUUID(const std::string& sElementPath, const std::string& sPropertyName)
{
    auto pGroup = getUIPropertyGroupForRead(sElementPath, sPropertyName);
    return pGroup->getParameterValueByName(sPropertyName);

}

LibMCEnv_double CUIEnvironment::GetUIPropertyAsDouble(const std::string& sElementPath, const std::string& sPropertyName)
{
    auto pGroup = getUIPropertyGroupForRead(sElementPath, sPropertyName);
    return pGroup->getDoubleParameterValueByName(sPropertyName);
}

LibMCEnv_int64 CUIEnvironment::GetUIPropertyAsInteger(const std::string& sElementPath, const std::string& sPropertyName)
{
    auto pGroup = getUIPropertyGroupForRead(sElementPath, sPropertyName);
    return pGroup->getIntParameterValueByName(sPropertyName);
}

bool CUIEnvironment::GetUIPropertyAsBool(const std::string& sElementPath, const std::string& sPropertyName)
{
    auto pGroup = getUIPropertyGroupForRead(sElementPath, sPropertyName);
    return pGroup->getBoolParameterValueByName(sPropertyName);
}

IScalarFunction* CUIEnvironment::GetUIPropertyAsScalarFunction(const std::string& sElementPath, const std::string& sPropertyName)
{
    auto pGroup = getUIPropertyGroupForRead(sElementPath, sPropertyName);
    auto pScalarFunctionDefinition = pGroup->getScalarFunctionDefinitionByName(sPropertyName);
    std::string sScalarFunctionJSON = pGroup->getParameterValueByName(sPropertyName);

    // A <scalarfunction> form field holds its value as text and names the parameter whose declaration applies.
    if ((pScalarFunctionDefinition.get() == nullptr) && pGroup->hasParameter(AMC_SCALARFUNCTION_UIPARAMETERREFERENCE)) {
        std::string sInstanceName, sGroupName, sParameterName;
        AMC::CStateMachineData::extractParameterDetailsFromDotString(pGroup->getParameterValueByName(AMC_SCALARFUNCTION_UIPARAMETERREFERENCE), sInstanceName, sGroupName, sParameterName, false, true);
        auto pBoundGroup = m_pUISystemState->getStateMachineData()->getParameterHandler(sInstanceName)->findGroup(sGroupName, true);
        pScalarFunctionDefinition = pBoundGroup->getScalarFunctionDefinitionByName(sParameterName);
    }

    AMC::PScalarFunction pScalarFunction;
    CScalarFunction::translateScalarFunctionErrors([&]() {
        pScalarFunction = AMC::CScalarFunction::makeFromJSON(sScalarFunctionJSON, pScalarFunctionDefinition);
    });
    return new CScalarFunction(pScalarFunction);
}

IScalarFunction* CUIEnvironment::CreateScalarFunction(const LibMCEnv_uint64 nXValuesBufferSize, const LibMCEnv_double* pXValuesBuffer, const LibMCEnv_uint64 nYValuesBufferSize, const LibMCEnv_double* pYValuesBuffer)
{
    return new CScalarFunction(CScalarFunction::makeFromArrays(nXValuesBufferSize, pXValuesBuffer, nYValuesBufferSize, pYValuesBuffer));
}

AMC::PParameterGroup CUIEnvironment::findBoundParameterGroup(AMC::CParameterGroup* pPropertyGroup, const std::string& sReferenceName, std::string& sParameterName)
{
    std::string sInstanceName, sGroupName;
    AMC::CStateMachineData::extractParameterDetailsFromDotString(pPropertyGroup->getParameterValueByName(sReferenceName), sInstanceName, sGroupName, sParameterName, false, true);
    return m_pUISystemState->getStateMachineData()->getParameterHandler(sInstanceName)->findGroup(sGroupName, true);
}

std::string CUIEnvironment::GetUIPropertyAsEnum(const std::string& sElementPath, const std::string& sPropertyName)
{
    auto pGroup = getUIPropertyGroupForRead(sElementPath, sPropertyName);
    if (!pGroup->hasParameter(AMC_ENUM_UIPARAMETERREFERENCE))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_PARAMETERISNOTANENUM, sElementPath + " is not bound to an enum parameter");

    std::string sValue = pGroup->getParameterValueByName(sPropertyName);

    std::string sParameterName;
    auto pBoundGroup = findBoundParameterGroup(pGroup.get(), AMC_ENUM_UIPARAMETERREFERENCE, sParameterName);
    auto pEnumDefinition = pBoundGroup->getEnumDefinitionByName(sParameterName);
    if (pEnumDefinition.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_PARAMETERISNOTANENUM, sElementPath + " is not bound to an enum parameter");

    CEnumeration::translateEnumErrors([&]() {
        pEnumDefinition->checkSelectableValue(sValue);
    });

    // A deprecated option may be kept, but not newly chosen.
    if ((pEnumDefinition->getOptionStatus(sValue) == AMC::eEnumOptionStatus::Deprecated) && (pBoundGroup->getParameterValueByName(sParameterName) != sValue))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_ENUMOPTIONDEPRECATED, pEnumDefinition->getName() + ": " + sValue + " is deprecated and can no longer be chosen");

    return sValue;
}

IUUIDList* CUIEnvironment::GetUIPropertyAsUUIDList(const std::string& sElementPath, const std::string& sPropertyName)
{
    auto pGroup = getUIPropertyGroupForRead(sElementPath, sPropertyName);
    if (!pGroup->hasParameter(AMC_UUIDLIST_UIPARAMETERREFERENCE))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_PARAMETERISNOTAUUIDLIST, sElementPath + " is not bound to a UUID list parameter");

    std::string sValue = pGroup->getParameterValueByName(sPropertyName);

    std::string sParameterName;
    auto pBoundGroup = findBoundParameterGroup(pGroup.get(), AMC_UUIDLIST_UIPARAMETERREFERENCE, sParameterName);
    auto pDefinition = pBoundGroup->getUUIDListDefinitionByName(sParameterName);

    AMC::PUUIDList pUUIDList;
    CUUIDList::translateUUIDListErrors([&]() {
        pUUIDList = AMC::CUUIDList::makeFromJSON(sValue, pDefinition.get());
    });
    return new CUUIDList(pUUIDList);
}

IUUIDList* CUIEnvironment::CreateUUIDList()
{
    return new CUUIDList();
}

IEnumeration* CUIEnvironment::GetEnumeration(const std::string& sEnumerationName)
{
    AMC::PEnumDefinition pEnumDefinition;
    CEnumeration::translateEnumErrors([&]() {
        pEnumDefinition = m_pUISystemState->getStateMachineData()->findEnumDefinition(sEnumerationName, true);
    });
    return new CEnumeration(pEnumDefinition);
}

void CUIEnvironment::SetUIProperty(const std::string& sElementPath, const std::string& sPropertyName, const std::string& sValue)
{
    auto pGroup = getUIPropertyGroupForWrite(sElementPath, sPropertyName);
    pGroup->setParameterValueByName(sPropertyName, sValue);
}

void CUIEnvironment::SetUIPropertyAsUUID(const std::string& sElementPath, const std::string& sPropertyName, const std::string& sValue)
{
    auto pGroup = getUIPropertyGroupForWrite(sElementPath, sPropertyName);
    if (!sValue.empty())
        pGroup->setParameterValueByName(sPropertyName, AMCCommon::CUtils::normalizeUUIDString (sValue));
    else
        pGroup->setParameterValueByName(sPropertyName, AMCCommon::CUtils::createEmptyUUID());
}

void CUIEnvironment::SetUIPropertyAsDouble(const std::string& sElementPath, const std::string& sPropertyName, const LibMCEnv_double dValue) 
{
    auto pGroup = getUIPropertyGroupForWrite(sElementPath, sPropertyName);
    pGroup->setDoubleParameterValueByName(sPropertyName, dValue);

}

void CUIEnvironment::SetUIPropertyAsInteger(const std::string& sElementPath, const std::string& sPropertyName, const LibMCEnv_int64 nValue) 
{
    auto pGroup = getUIPropertyGroupForWrite(sElementPath, sPropertyName);
    pGroup->setIntParameterValueByName(sPropertyName, nValue);
}

void CUIEnvironment::SetUIPropertyAsBool(const std::string& sElementPath, const std::string& sPropertyName, const bool bValue)
{
    auto pGroup = getUIPropertyGroupForWrite(sElementPath, sPropertyName);
    pGroup->setBoolParameterValueByName(sPropertyName, bValue);
}

std::string CUIEnvironment::GetSessionUUID()
{
    return m_pAPIAuth->getSessionUUID();
}

bool CUIEnvironment::HasSessionVariable(const std::string& sVariableName)
{
    return m_pUIHandler->getFrontendDefinition()->hasSessionVariable(sVariableName);
}

std::string CUIEnvironment::GetSessionVariable(const std::string& sVariableName)
{
    auto pFrontendState = m_pAPIAuth->getFrontendState();
    if (pFrontendState.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    return pFrontendState->getSessionVariable(sVariableName);
}

std::string CUIEnvironment::GetSessionVariableAsUUID(const std::string& sVariableName)
{
    auto pFrontendState = m_pAPIAuth->getFrontendState();
    if (pFrontendState.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    return pFrontendState->getSessionVariableAsUUID(sVariableName);
}

LibMCEnv_double CUIEnvironment::GetSessionVariableAsDouble(const std::string& sVariableName)
{
    auto pFrontendState = m_pAPIAuth->getFrontendState();
    if (pFrontendState.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    return pFrontendState->getSessionVariableAsDouble(sVariableName);
}

LibMCEnv_int64 CUIEnvironment::GetSessionVariableAsInteger(const std::string& sVariableName)
{
    auto pFrontendState = m_pAPIAuth->getFrontendState();
    if (pFrontendState.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    return pFrontendState->getSessionVariableAsInteger(sVariableName);
}

bool CUIEnvironment::GetSessionVariableAsBool(const std::string& sVariableName)
{
    auto pFrontendState = m_pAPIAuth->getFrontendState();
    if (pFrontendState.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    return pFrontendState->getSessionVariableAsBool(sVariableName);
}

void CUIEnvironment::SetSessionVariable(const std::string& sVariableName, const std::string& sValue)
{
    auto pFrontendState = m_pAPIAuth->getFrontendState();
    if (pFrontendState.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    pFrontendState->setSessionVariable(sVariableName, sValue);
}

void CUIEnvironment::SetSessionVariableAsUUID(const std::string& sVariableName, const std::string& sValue)
{
    auto pFrontendState = m_pAPIAuth->getFrontendState();
    if (pFrontendState.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    pFrontendState->setSessionVariableAsUUID(sVariableName, sValue);
}

void CUIEnvironment::SetSessionVariableAsDouble(const std::string& sVariableName, const LibMCEnv_double dValue)
{
    auto pFrontendState = m_pAPIAuth->getFrontendState();
    if (pFrontendState.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    pFrontendState->setSessionVariableAsDouble(sVariableName, dValue);
}

void CUIEnvironment::SetSessionVariableAsInteger(const std::string& sVariableName, const LibMCEnv_int64 nValue)
{
    auto pFrontendState = m_pAPIAuth->getFrontendState();
    if (pFrontendState.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    pFrontendState->setSessionVariableAsInteger(sVariableName, nValue);
}

void CUIEnvironment::SetSessionVariableAsBool(const std::string& sVariableName, const bool bValue)
{
    auto pFrontendState = m_pAPIAuth->getFrontendState();
    if (pFrontendState.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNNOTACCESSCLIENTVARIABLES);

    pFrontendState->setSessionVariableAsBool(sVariableName, bValue);
}



IImageData* CUIEnvironment::CreateEmptyImage(const LibMCEnv_uint32 nPixelSizeX, const LibMCEnv_uint32 nPixelSizeY, const LibMCEnv_double dDPIValueX, const LibMCEnv_double dDPIValueY, const LibMCEnv::eImagePixelFormat ePixelFormat)
{
    return CImageData::createEmpty(nPixelSizeX, nPixelSizeY, dDPIValueX, dDPIValueY, ePixelFormat);
}

IImageLoader* CUIEnvironment::CreateImageLoader()
{

    auto pCoreResourcePackage = m_pUIHandler->getCoreResourcePackage();
    if (pCoreResourcePackage.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

    return new CImageLoader (pCoreResourcePackage);
}

IVideoStream* CUIEnvironment::CreateVideoStream(const LibMCEnv_uint32 nPixelSizeX, const LibMCEnv_uint32 nPixelSizeY, const LibMCEnv_uint32 nDesiredFrameDurationInMicroseconds, const LibMCEnv_uint32 nPauseToleranceInMicroseconds, const LibMCEnv_uint32 nFrameCacheDurationInMicroseconds)
{
    auto pRegistry = m_pUISystemState->getStreamRegistry();
    if (pRegistry.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

    auto pInstance = pRegistry->createVideoStream(nPixelSizeX, nPixelSizeY, nDesiredFrameDurationInMicroseconds, nPauseToleranceInMicroseconds, nFrameCacheDurationInMicroseconds);

    return new CVideoStream(pInstance);
}

IVideoStream* CUIEnvironment::FindVideoStream(const std::string& sStreamUUID)
{
    auto pRegistry = m_pUISystemState->getStreamRegistry();
    if (pRegistry.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

    auto pInstance = pRegistry->findVideoStream(sStreamUUID);
    if (pInstance.get() == nullptr)
        return nullptr;

    return new CVideoStream(pInstance);
}


LibMCEnv_uint64 CUIEnvironment::GetGlobalTimerInMilliseconds()
{
    return GetGlobalTimerInMicroseconds () / 1000ULL;
}

LibMCEnv_uint64 CUIEnvironment::GetGlobalTimerInMicroseconds()
{
    auto pGlobalChrono = m_pUISystemState->getGlobalChronoInstance();
    uint64_t nStartTime = pGlobalChrono->getStartTimeStampInMicrosecondsSince1970();
    uint64_t nCurrentTime = pGlobalChrono->getUTCTimeStampInMicrosecondsSince1970();
    
    if (nCurrentTime < nStartTime)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_GLOBALTIMERNOTCONTINUOUS);

    return nCurrentTime - nStartTime;
}

void CUIEnvironment::LogOut()
{
    m_ClientActions.push_back(std::make_shared<AMC::CUIClientAction_Logout>());
}

void CUIEnvironment::ShowHint(const std::string& sHint, const LibMCEnv_uint32 nTimeoutInMS)
{
    m_ClientActions.push_back(std::make_shared<AMC::CUIClientAction_ShowHint>(sHint, nTimeoutInMS, -1, -1));
}


void CUIEnvironment::ShowHintColored(const std::string& sHint, const LibMCEnv_uint32 nTimeoutInMS, const LibMCEnv::sColorRGB Color, const LibMCEnv::sColorRGB FontColor)
{

    int32_t nColorValue = (int32_t)colorRGBtoInteger (Color);
    int32_t nFontColorValue = (int32_t)colorRGBtoInteger(FontColor);

    m_ClientActions.push_back(std::make_shared<AMC::CUIClientAction_ShowHint>(sHint, nTimeoutInMS, nColorValue, nFontColorValue));
}

void CUIEnvironment::HideHint()
{
    m_ClientActions.push_back(std::make_shared<AMC::CUIClientAction_HideHint>());
}

void CUIEnvironment::ShowNotification(const LibMCEnv::eNotificationSeverity eSeverity, const std::string& sTitle, const std::string& sMessage)
{
    std::string sSeverity;
    switch (eSeverity) {
    case LibMCEnv::eNotificationSeverity::Info:
        sSeverity = "info"; break;
    case LibMCEnv::eNotificationSeverity::Success:
        sSeverity = "success"; break;
    case LibMCEnv::eNotificationSeverity::Warning:
        sSeverity = "warning"; break;
    case LibMCEnv::eNotificationSeverity::Error:
        sSeverity = "error"; break;
    default:
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "invalid notification severity");
    }

    if (sTitle.empty() && sMessage.empty())
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "a notification needs a title or a message");

    m_ClientActions.push_back(std::make_shared<AMC::CUIClientAction_ShowNotification>(sSeverity, sTitle, sMessage));
}

std::string CUIEnvironment::ShowMessageDlg(const std::string& sCaption, const std::string& sTitle, const LibMCEnv::eMessageDialogType eDialogType, const std::string& sYesEvent, const std::string& sNoEvent, const std::string& sCancelEvent)
{
    std::string sDialogType;
    std::string sDialogUUID = AMCCommon::CUtils::createUUID();

    switch (eDialogType) {
    case LibMCEnv::eMessageDialogType::DialogOK:
        sDialogType = "ok"; break;
    case LibMCEnv::eMessageDialogType::DialogOKCancel:
        sDialogType = "okcancel"; break;
    case LibMCEnv::eMessageDialogType::DialogYesNo:
        sDialogType = "yesno"; break;
    case LibMCEnv::eMessageDialogType::DialogYesNoCancel:
        sDialogType = "yesnocancel"; break;        
    }

    if (!sYesEvent.empty())
        m_pUIHandler->ensureUIEventExists(sYesEvent);
    if (!sNoEvent.empty())
        m_pUIHandler->ensureUIEventExists(sNoEvent);
    if (!sCancelEvent.empty())
        m_pUIHandler->ensureUIEventExists(sCancelEvent);

    m_ClientActions.push_back(std::make_shared<AMC::CUIClientAction_ShowMessageDlg> (sDialogUUID, sDialogType, sCaption, sTitle, sYesEvent, sNoEvent, sCancelEvent));

    return sDialogUUID;
}


std::vector<AMC::PUIClientAction>& CUIEnvironment::getClientActions()
{
    return m_ClientActions;
}

void CUIEnvironment::setExternalEventParameters(const std::string& sParametersJSON)
{
    m_ExternalEventParameters = std::make_shared<rapidjson::Document>();
    m_ExternalEventParameters->SetObject();

    if (!sParametersJSON.empty()) {
        m_ExternalEventParameters->Parse(sParametersJSON.c_str());

        if (m_ExternalEventParameters->HasParseError() || !m_ExternalEventParameters->IsObject())
            throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNOTPARSEEVENTPARAMETERJSON);
    }
}

std::string CUIEnvironment::getExternalEventReturnValues() 
{
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    m_ExternalEventReturnValues->Accept(writer);

    return buffer.GetString();
}



ITestEnvironment* CUIEnvironment::GetTestEnvironment()
{
    return new CTestEnvironment(m_pUISystemState->getTestOutputPath ());
}

LibMCEnv::Impl::IXMLDocument* CUIEnvironment::CreateXMLDocument(const std::string& sRootNodeName, const std::string& sDefaultNamespace)
{
    auto pDocument = std::make_shared<AMC::CXMLDocumentInstance> ();

    pDocument->createEmptyDocument(sRootNodeName, sDefaultNamespace);

    return new CXMLDocument(pDocument);
}

LibMCEnv::Impl::IXMLDocument* CUIEnvironment::ParseXMLString(const std::string& sXMLString)
{
    auto pDocument = std::make_shared<AMC::CXMLDocumentInstance>();

    try {
        pDocument->parseXMLString(sXMLString);
    } 
    catch (std::exception& E) {
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNOTPARSEXMLSTRING, "could not parse XML string: " + std::string (E.what()));
    }

    return new CXMLDocument(pDocument);

}

LibMCEnv::Impl::IXMLDocument* CUIEnvironment::ParseXMLData(const LibMCEnv_uint64 nXMLDataBufferSize, const LibMCEnv_uint8* pXMLDataBuffer)
{
    auto pDocument = std::make_shared<AMC::CXMLDocumentInstance>();

    try {
        pDocument->parseXMLData(nXMLDataBufferSize, pXMLDataBuffer);
    }
    catch (std::exception& E) {
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNOTPARSEXMLDATA, "could not parse XML data: " + std::string(E.what()));
    }

    return new CXMLDocument(pDocument);

}


IDataTable* CUIEnvironment::CreateDataTable()
{
    return new CDataTable(m_pUISystemState->getToolpathHandler ());
}


bool CUIEnvironment::HasBuildJob(const std::string& sBuildUUID)
{
    std::string sNormalizedBuildUUID = AMCCommon::CUtils::normalizeUUIDString(sBuildUUID);

    try {
        auto pDataModel = m_pUISystemState->getDataModel();
        auto pBuildJobHandler = pDataModel->CreateBuildJobHandler();
        auto pBuildJob = pBuildJobHandler->RetrieveJob(sNormalizedBuildUUID);

        return (pBuildJob.get () != nullptr);
    }
    catch (std::exception) {
        return false;
    }
}

IBuild* CUIEnvironment::GetBuildJob(const std::string& sBuildUUID)
{
    std::string sNormalizedBuildUUID = AMCCommon::CUtils::normalizeUUIDString(sBuildUUID);

    auto pDataModel = m_pUISystemState->getDataModel();
    auto pBuildJobHandler = pDataModel->CreateBuildJobHandler();
    auto pBuildJob = pBuildJobHandler->RetrieveJob(sNormalizedBuildUUID);
    return new CBuild(pDataModel, pBuildJob->GetUUID (), m_pUISystemState->getToolpathHandler(), m_pUISystemState->getMeshHandler (), m_pUISystemState->getGlobalChronoInstance (), m_pUISystemState->getStateJournal ());
}

bool CUIEnvironment::HasBuildExecution(const std::string& sExecutionUUID)
{
    std::string sNormalizedExecutionUUID = AMCCommon::CUtils::normalizeUUIDString(sExecutionUUID);

    try {
        auto pDataModel = m_pUISystemState->getDataModel();
        auto pBuildJobHandler = pDataModel->CreateBuildJobHandler();
        auto pExecution = pBuildJobHandler->RetrieveJobExecution(sNormalizedExecutionUUID);

        return (pExecution.get () != nullptr);
    }
    catch (std::exception) {
        return false;
    }

}

IBuildExecution* CUIEnvironment::GetBuildExecution(const std::string& sExecutionUUID)
{
    std::string sNormalizedExecutionUUID = AMCCommon::CUtils::normalizeUUIDString(sExecutionUUID);
    auto pDataModel = m_pUISystemState->getDataModel();
    auto pBuildJobHandler = pDataModel->CreateBuildJobHandler();
    auto pBuildExecution = pBuildJobHandler->RetrieveJobExecution(sNormalizedExecutionUUID);
    return new CBuildExecution (pBuildExecution, pDataModel, m_pUISystemState->getToolpathHandler(), m_pUISystemState->getMeshHandler(), m_pUISystemState->getGlobalChronoInstance(), m_pUISystemState->getStateJournal ());

}

IBuildIterator* CUIEnvironment::GetRecentBuildJobs(const LibMCEnv_uint32 nMaxCount)
{
    if (nMaxCount == 0)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "MaxCount must be greater than 0");

    auto pDataModel = m_pUISystemState->getDataModel();
    auto pBuildJobHandler = pDataModel->CreateBuildJobHandler();
    auto pBuildJobIterator = pBuildJobHandler->ListJobsByStatus(LibMCData::eBuildJobStatus::Validated);

    std::unique_ptr<CBuildIterator> pResultIterator(new CBuildIterator());

    uint32_t nCount = 0;
    while (pBuildJobIterator->MoveNext() && (nCount < nMaxCount)) {
        auto pBuildJob = pBuildJobIterator->GetCurrentJob();
        auto pBuild = std::make_shared<CBuild>(pDataModel, pBuildJob->GetUUID(),
            m_pUISystemState->getToolpathHandler(),
            m_pUISystemState->getMeshHandler(),
            m_pUISystemState->getGlobalChronoInstance(),
            m_pUISystemState->getStateJournal());
        pResultIterator->AddBuild(pBuild);
        nCount++;
    }

    return pResultIterator.release();
}

std::string CUIEnvironment::CreateBuildJobFromStorage(const std::string& sStorageStreamUUID, const std::string& sBuildName)
{
    // Validate inputs
    std::string sNormalizedStorageUUID = AMCCommon::CUtils::normalizeUUIDString(sStorageStreamUUID);

    if (sBuildName.empty())
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "build name must not be empty");

    // Get services
    auto pDataModel = m_pUISystemState->getDataModel();
    auto pStorage = pDataModel->CreateStorage();
    auto pGlobalChrono = m_pUISystemState->getGlobalChronoInstance();

    // Verify stream exists and is 3MF
    if (!pStorage->StreamIsReady(sNormalizedStorageUUID))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "storage stream does not exist: " + sNormalizedStorageUUID);

    auto pStream = pStorage->RetrieveStream(sNormalizedStorageUUID);
    if (pStream->GetMIMEType() != "application/3mf")
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "storage stream is not a 3MF file (MIME type: " + pStream->GetMIMEType() + ")");

    // Create build job
    std::string sBuildUUID = AMCCommon::CUtils::createUUID();
    auto pBuildJobHandler = pDataModel->CreateBuildJobHandler();
    pBuildJobHandler->CreateJob(
        sBuildUUID,
        sBuildName,
        m_pAPIAuth->getUserUUID(),
        sNormalizedStorageUUID,
        pGlobalChrono->getUTCTimeStampInMicrosecondsSince1970()
    );

    // Validate and extract metadata
    auto pBuildJob = pBuildJobHandler->RetrieveJob(sBuildUUID);
    auto pToolpathHandler = m_pUISystemState->getToolpathHandler();

    pBuildJob->StartValidating();

    std::set<std::string> attachmentRelationsToRead;
    AMC::CToolpathEntity toolpathEntity(
        pDataModel,
        sNormalizedStorageUUID,
        pToolpathHandler->getLib3MFWrapper(),
        sBuildName,
        true,
        attachmentRelationsToRead
    );

    pBuildJob->FinishValidating(toolpathEntity.getLayerCount());

    // Add toolpath data
    pBuildJob->AddJobData(
        pStream->GetContextIdentifier(),
        pStream->GetName(),
        pStream,
        LibMCData::eCustomDataType::Toolpath,
        m_pAPIAuth->getUserUUID(),
        pGlobalChrono->getUTCTimeStampInMicrosecondsSince1970()
    );

    // Extract and add thumbnail if present
    std::vector<uint8_t> thumbNailBuffer;
    std::string thumbNailMimeType;
    if (toolpathEntity.readThumbnail(thumbNailBuffer, thumbNailMimeType)) {
        std::string sThumbnailUUID = AMCCommon::CUtils::createUUID();
        pStorage->StoreNewStream(
            sThumbnailUUID,
            "thumbnail",
            thumbNailMimeType,
            thumbNailBuffer,
            m_pAPIAuth->getUserUUID(),
            pGlobalChrono->getUTCTimeStampInMicrosecondsSince1970()
        );
        auto pThumbnailStream = pStorage->RetrieveStream(sThumbnailUUID);

        pBuildJob->AddJobData(
            "thumbnail",
            "thumbnail",
            pThumbnailStream,
            LibMCData::eCustomDataType::Thumbnail,
            m_pAPIAuth->getUserUUID(),
            pGlobalChrono->getUTCTimeStampInMicrosecondsSince1970()
        );

        pBuildJob->SetThumbnailStreamUUID(sThumbnailUUID);
    }

    return sBuildUUID;
}


IDiscreteFieldData2D* CUIEnvironment::CreateDiscreteField2D(const LibMCEnv_uint32 nPixelSizeX, const LibMCEnv_uint32 nPixelSizeY, const LibMCEnv_double dDPIValueX, const LibMCEnv_double dDPIValueY, const LibMCEnv_double dOriginX, const LibMCEnv_double dOriginY, const LibMCEnv_double dDefaultValue)
{
    AMC::PDiscreteFieldData2DInstance pInstance = std::make_shared<AMC::CDiscreteFieldData2DInstance>(nPixelSizeX, nPixelSizeY, dDPIValueX, dDPIValueY, dOriginX, dOriginY, dDefaultValue, true);
    return new CDiscreteFieldData2D(pInstance);
}

IDiscreteFieldData2D* CUIEnvironment::CreateDiscreteField2DFromImage(IImageData* pImageDataInstance, const LibMCEnv_double dBlackValue, const LibMCEnv_double dWhiteValue, const LibMCEnv_double dOriginX, const LibMCEnv_double dOriginY)
{
    if (pImageDataInstance == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

    auto pImageDataImpl = dynamic_cast<CImageData*> (pImageDataInstance);
    if (pImageDataImpl == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDCAST);

    uint32_t nPixelSizeX, nPixelSizeY;
    pImageDataImpl->GetSizeInPixels(nPixelSizeX, nPixelSizeY);

    double dDPIValueX, dDPIValueY;
    pImageDataImpl->GetDPI(dDPIValueX, dDPIValueY);

    AMC::PDiscreteFieldData2DInstance pFieldInstance = std::make_shared<AMC::CDiscreteFieldData2DInstance>(nPixelSizeX, nPixelSizeY, dDPIValueX, dDPIValueY, dOriginX, dOriginY, 0.0, false);

    auto pixelFormat = pImageDataImpl->GetPixelFormat();
    auto& rawPixelData = pImageDataImpl->getPixelData();
    pFieldInstance->loadFromRawPixelData (rawPixelData, pixelFormat, dBlackValue, dWhiteValue);
    
    return new CDiscreteFieldData2D(pFieldInstance);

}


bool CUIEnvironment::CheckPermission(const std::string& sPermissionIdentifier)
{
    auto pUserInformation = m_pAPIAuth->getUserInformation();
    return m_pUISystemState->getAccessControl()->checkPermissionInRole(pUserInformation->getRoleIdentifier(), sPermissionIdentifier);
}

std::string CUIEnvironment::GetCurrentUserLogin()
{
    auto pUserInformation = m_pAPIAuth->getUserInformation();
    return pUserInformation->getLogin();
}

std::string CUIEnvironment::GetCurrentUserDescription()
{
    auto pUserInformation = m_pAPIAuth->getUserInformation();
    return pUserInformation->getDescription();
}

std::string CUIEnvironment::GetCurrentUserRole()
{
    auto pUserInformation = m_pAPIAuth->getUserInformation();
    return pUserInformation->getRoleIdentifier();

}

std::string CUIEnvironment::GetCurrentUserLanguage()
{
    auto pUserInformation = m_pAPIAuth->getUserInformation();
    return pUserInformation->getLanguageIdentifier();

}

std::string CUIEnvironment::GetCurrentUserUUID()
{
    auto pUserInformation = m_pAPIAuth->getUserInformation();
    return pUserInformation->getUUID();

}

IUserManagementHandler* CUIEnvironment::CreateUserManagement()
{
    return new CUserManagementHandler(m_pUISystemState->getDataModel(), m_pUISystemState->getAccessControl(), m_pUISystemState->getLanguageHandler());
}

IJournalHandler* CUIEnvironment::GetCurrentJournal()
{
    return new CJournalHandler_Current(m_pUISystemState->getStateJournal());
}

ISceneHandler* CUIEnvironment::CreateSceneHandler() 
{
	auto pToolpathHandler = m_pUISystemState->getToolpathHandler();
	if (pToolpathHandler == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

	auto pLib3MFWrapper = pToolpathHandler->getLib3MFWrapper();
	if (pLib3MFWrapper == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

	auto pMeshHandler = m_pUISystemState->getMeshHandler();
	if (pMeshHandler == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

	auto pCoreResourcePackage = m_pUIHandler->getCoreResourcePackage();
	if (pCoreResourcePackage.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

	return new CSceneHandler(pMeshHandler, pLib3MFWrapper, pCoreResourcePackage);
}

/*IMeshObject* CUIEnvironment::RegisterMeshFrom3MFResource(const std::string& sResourceName, const std::string& sMeshUUID)
{

    auto pResourcePackage = m_pUIHandler->getCoreResourcePackage();
    if (pResourcePackage.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

    auto pResourceEntry = pResourcePackage->findEntryByName(sResourceName, true);

    auto pMeshHandler = m_pUISystemState->getMeshHandler();
    auto pLib3MFWrapper = m_pUISystemState->getToolpathHandler()->getLib3MFWrapper();

    auto pMeshEntity = pMeshHandler->register3MFResource(pLib3MFWrapper.get(), pResourcePackage.get(), sResourceName);

    return new CMeshObject(pMeshHandler, pMeshEntity->getUUID());
}*/

IDataSeries* CUIEnvironment::CreateDataSeries(const std::string& sName, const bool bBoundToLogin)
{    
    auto pDataSeriesHandler = m_pUISystemState->getDataSeriesHandler();
    auto pDataSeries = pDataSeriesHandler->createDataSeries(sName);

    return new CDataSeries(pDataSeries);

}

bool CUIEnvironment::HasDataSeries(const std::string& sDataSeriesUUID)
{
    auto pDataSeriesHandler = m_pUISystemState->getDataSeriesHandler();
    return pDataSeriesHandler->hasDataSeries(sDataSeriesUUID);
}

IDataSeries* CUIEnvironment::FindDataSeries(const std::string& sDataSeriesUUID)
{
    auto pDataSeries = m_pUISystemState->getDataSeriesHandler()->findDataSeries(sDataSeriesUUID, true);

    return new CDataSeries(pDataSeries);


}

void CUIEnvironment::ReleaseDataSeries(const std::string& sDataSeriesUUID)
{
    auto pDataSeriesHandler = m_pUISystemState->getDataSeriesHandler();
    pDataSeriesHandler->unloadDataSeries(sDataSeriesUUID);

}

IAlert* CUIEnvironment::CreateAlert(const std::string& sIdentifier, const std::string& sReadableContextInformation, const bool bAutomaticLogEntry)
{
    if (sIdentifier.empty())
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_EMPTYALERTIDENTIFIER);

    if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sIdentifier))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDALERTIDENTIFIER, "invalid alert identifier: " + sIdentifier);

    auto sNewUUID = AMCCommon::CUtils::createUUID();

    auto pGlobalChrono = m_pUISystemState->getGlobalChronoInstance();
    auto sTimeStamp = pGlobalChrono->getUTCTimeInISO8601 ();

    auto pDefinition = m_pUISystemState->getAlertHandler()->findDefinition(sIdentifier, true);
    auto alertDescription = pDefinition->getDescription();
    auto alertLevel = pDefinition->getAlertLevel();

    auto pDataModel = m_pUISystemState->getDataModel();
    auto pAlertSession = pDataModel->CreateAlertSession();
    auto pAlertData = pAlertSession->AddAlert(sNewUUID, pDefinition->getIdentifier(), alertLevel, alertDescription.getCustomValue(), alertDescription.getStringIdentifier(), sReadableContextInformation, pDefinition->needsAcknowledgement(), sTimeStamp);

    if (bAutomaticLogEntry) {

        std::string sLogString = "Created alert " + sNewUUID + ": " + pDefinition->getIdentifier() + " / " + alertDescription.getCustomValue();
        AMC::eLogLevel logLevel;
        switch (alertLevel) {
        case LibMCData::eAlertLevel::FatalError:
            logLevel = AMC::eLogLevel::FatalError;
            break;
        case LibMCData::eAlertLevel::CriticalError:
            logLevel = AMC::eLogLevel::CriticalError;
            break;
        case LibMCData::eAlertLevel::Message:
            logLevel = AMC::eLogLevel::Message;
            break;
        case LibMCData::eAlertLevel::Warning:
            logLevel = AMC::eLogLevel::Warning;
            break;
        default:
            logLevel = AMC::eLogLevel::Unknown;
            break;

        }

        m_pLogger->logMessage(sLogString, m_sLogSubSystem, logLevel);
    }


    auto pUserInformation = m_pAPIAuth->getUserInformation();
    return new CAlert(pDataModel, pAlertData->GetUUID (), pUserInformation->getUUID(), m_pLogger, m_sLogSubSystem, m_pUISystemState->getGlobalChronoInstance ());
}

IAlert* CUIEnvironment::FindAlert(const std::string& sUUID)
{
    std::string sNormalizedUUID = AMCCommon::CUtils::normalizeUUIDString(sUUID);

    auto pDataModel = m_pUISystemState->getDataModel();
    auto pAlertSession = pDataModel->CreateAlertSession();

    if (!pAlertSession->HasAlert(sNormalizedUUID))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_ALERTNOTFOUND, "alert not found: " + sNormalizedUUID + " (in UIEnvironment::FindAlert)");

    auto pAlertData = pAlertSession->GetAlertByUUID(sNormalizedUUID);
    auto pUserInformation = m_pAPIAuth->getUserInformation();
    return new CAlert(pDataModel, pAlertData->GetUUID(), pUserInformation->getUUID (), m_pLogger, m_sLogSubSystem, m_pUISystemState->getGlobalChronoInstance ());

}

bool CUIEnvironment::AlertExists(const std::string& sUUID)
{
    std::string sNormalizedUUID = AMCCommon::CUtils::normalizeUUIDString(sUUID);

    auto pDataModel = m_pUISystemState->getDataModel();
    auto pAlertSession = pDataModel->CreateAlertSession();

    return pAlertSession->HasAlert(sNormalizedUUID);

}


IAlertIterator* CUIEnvironment::RetrieveAlerts(const bool bOnlyActive)
{
    std::unique_ptr<LibMCEnv::Impl::CAlertIterator> returnIterator(new CAlertIterator());

    auto pDataModel = m_pUISystemState->getDataModel();
    auto pAlertSession = pDataModel->CreateAlertSession();

    auto pAlertIterator = pAlertSession->RetrieveAlerts(bOnlyActive);
    while (pAlertIterator->MoveNext()) {
        auto pAlertData = pAlertIterator->GetCurrentAlert();
        auto pUserInformation = m_pAPIAuth->getUserInformation();
        returnIterator->AddAlert(std::make_shared<CAlert>(pDataModel, pAlertData->GetUUID (), pUserInformation->getUUID (), m_pLogger, m_sLogSubSystem, m_pUISystemState->getGlobalChronoInstance ()));
    }

    return returnIterator.release();

}

IAlertIterator* CUIEnvironment::RetrieveAlertsByType(const std::string& sIdentifier, const bool bOnlyActive)
{
    std::unique_ptr<LibMCEnv::Impl::CAlertIterator> returnIterator(new CAlertIterator());

    auto pDataModel = m_pUISystemState->getDataModel();
    auto pAlertSession = pDataModel->CreateAlertSession();

    auto pAlertIterator = pAlertSession->RetrieveAlertsByType(sIdentifier, bOnlyActive);
    while (pAlertIterator->MoveNext()) {
        auto pAlertData = pAlertIterator->GetCurrentAlert();
        auto pUserInformation = m_pAPIAuth->getUserInformation();
        returnIterator->AddAlert(std::make_shared<CAlert>(pDataModel, pAlertData->GetUUID(), pUserInformation->getUUID(), m_pLogger, m_sLogSubSystem, m_pUISystemState->getGlobalChronoInstance ()));
    }

    return returnIterator.release();

}

bool CUIEnvironment::HasAlertOfType(const std::string& sIdentifier, const bool bOnlyActive)
{
    auto pDataModel = m_pUISystemState->getDataModel();
    auto pAlertSession = pDataModel->CreateAlertSession();

    auto pAlertIterator = pAlertSession->RetrieveAlertsByType(sIdentifier, bOnlyActive);
    return (pAlertIterator->MoveNext());

}

ICryptoContext* CUIEnvironment::CreateCryptoContext()
{
    return new CCryptoContext ();
}


ITempStreamWriter* CUIEnvironment::CreateTemporaryStream(const std::string& sName, const std::string& sMIMEType)
{
    if (sName.empty()) 
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_EMPTYJOURNALSTREAMNAME);
    if (sMIMEType.empty())
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_EMPTYJOURNALSTREAMMIMETYPE);

    auto pUserInformation = m_pAPIAuth->getUserInformation();
    std::string sUserUUID = pUserInformation->getUUID();
    
    return new CTempStreamWriter(m_pUISystemState->getDataModel(), sName, sMIMEType, sUserUUID, m_pUISystemState->getGlobalChronoInstance ());
}

IZIPStreamWriter* CUIEnvironment::CreateZIPStream(const std::string& sName)
{
    if (sName.empty())
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_EMPTYJOURNALSTREAMNAME);

    auto pChrono = m_pUISystemState->getGlobalChronoInstance();

    auto pUserInformation = m_pAPIAuth->getUserInformation();
    std::string sUserUUID = pUserInformation->getUUID();

    std::string sStreamUUID = AMCCommon::CUtils::createUUID();

    auto pDataModel = m_pUISystemState->getDataModel();
    auto pStorage = pDataModel->CreateStorage();
    auto pZIPWriter = pStorage->CreateZIPStream(sStreamUUID, sName, sUserUUID, pChrono->getUTCTimeStampInMicrosecondsSince1970());

    return new CZIPStreamWriter(pDataModel, pZIPWriter, sStreamUUID, sName, pChrono);
}


IStreamReader* CUIEnvironment::LoadStream(const std::string& sUUID, const bool bMustExist)
{
    auto pDataModel = m_pUISystemState->getDataModel();
    auto pStorage = pDataModel->CreateStorage();

    std::string sNormalizedUUID = AMCCommon::CUtils::normalizeUUIDString(sUUID);

    if (pStorage->StreamIsReady(sNormalizedUUID)) {

        auto pStorageStream = pStorage->RetrieveStream(sNormalizedUUID);
        return new CStreamReader (pStorage, pStorageStream);

    }
    else {
        if (bMustExist)
            throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_STORAGESTREAMNOTFOUND, "Storage Stream not found: " + sUUID);
    }

    return nullptr;
}



IDateTime* CUIEnvironment::GetCurrentDateTime()
{
    auto pChrono = m_pUISystemState->getGlobalChronoInstance();
    return new CDateTime(pChrono->getUTCTimeStampInMicrosecondsSince1970());

}

IDateTime* CUIEnvironment::GetCustomDateTime(const LibMCEnv_uint32 nYear, const LibMCEnv_uint32 nMonth, const LibMCEnv_uint32 nDay, const LibMCEnv_uint32 nHour, const LibMCEnv_uint32 nMinute, const LibMCEnv_uint32 nSecond, const LibMCEnv_uint32 nMicrosecond)
{
    return new CDateTime(AMCCommon::CChrono::getMicrosecondsSince1970FromDateTime(nYear, nMonth, nDay, nHour, nMinute, nSecond, nMicrosecond));
}

IDateTime* CUIEnvironment::GetStartDateTime()
{
    auto pGlobalChrono = m_pUISystemState->getGlobalChronoInstance();
    return new CDateTime(pGlobalChrono->getStartTimeStampInMicrosecondsSince1970());
}

void CUIEnvironment::Sleep(const LibMCEnv_uint32 nDelay)
{
    AMCCommon::CChrono chrono;
    chrono.sleepMilliseconds(nDelay);
}

bool CUIEnvironment::HasExternalEventParameter(const std::string& sParameterName)
{
    if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sParameterName))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDEXTERNALEVENTPARAMETERKEY, sParameterName);

    return m_ExternalEventParameters->HasMember(sParameterName.c_str ());

}

std::string CUIEnvironment::GetExternalEventParameter(const std::string& sParameterName)
{
    if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sParameterName))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDEXTERNALEVENTPARAMETERKEY, "invalid external event parameter key: " +  sParameterName);

    if (!m_ExternalEventParameters->HasMember(sParameterName.c_str()))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_COULDNOTFINDEXTERNALEVENTPARAMETER, "could not find external event parameter: " + sParameterName);

    auto member = m_ExternalEventParameters->FindMember(sParameterName.c_str());
    if (!member->value.IsString ())
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_EXTERNALEVENTPARAMETERISNOTSTRING, "external event parameter is not of type string: " + sParameterName);

    return member->value.GetString();

}

void CUIEnvironment::AddExternalEventResultValue(const std::string& sReturnValueName, const std::string& sReturnValue)
{
    if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sReturnValueName))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDEXTERNALEVENTRETURNVALUEKEY, "invalid external return value key: " + sReturnValueName);

    if (AMC::CUIHandleEventResponse::externalValueNameIsReserved (sReturnValueName))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_EXTERNALEVENTRETURNVALUEKEYISRESERVED, "external return value key is reserved: " + sReturnValueName);

    if (m_ExternalEventReturnValues->HasMember(sReturnValueName.c_str()))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_DUPLICATEEXTERNALEVENTRETURNKEY, "duplicate external event return key: " + sReturnValueName);

    rapidjson::Value jsonName;
    rapidjson::Value jsonValue;

    jsonName.SetString(sReturnValueName.c_str(), m_ExternalEventReturnValues->GetAllocator());
    jsonValue.SetString(sReturnValue.c_str(), m_ExternalEventReturnValues->GetAllocator());
    m_ExternalEventReturnValues->AddMember(jsonName, jsonValue, m_ExternalEventReturnValues->GetAllocator ());
}

void CUIEnvironment::SetStringResult(const std::string& sReturnValueName, const std::string& sReturnValue)
{
	// Convenience wrapper for AddExternalEventResultValue
	AddExternalEventResultValue(sReturnValueName, sReturnValue);
}

void CUIEnvironment::SetIntegerResult(const std::string& sReturnValueName, const LibMCEnv_int64 nReturnValue)
{
	if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sReturnValueName))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDEXTERNALEVENTRETURNVALUEKEY, "invalid external return value key: " + sReturnValueName);

	if (AMC::CUIHandleEventResponse::externalValueNameIsReserved(sReturnValueName))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_EXTERNALEVENTRETURNVALUEKEYISRESERVED, "external return value key is reserved: " + sReturnValueName);

	if (m_ExternalEventReturnValues->HasMember(sReturnValueName.c_str()))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_DUPLICATEEXTERNALEVENTRETURNKEY, "duplicate external event return key: " + sReturnValueName);

	rapidjson::Value jsonName;
	rapidjson::Value jsonValue;

	jsonName.SetString(sReturnValueName.c_str(), m_ExternalEventReturnValues->GetAllocator());
	jsonValue.SetInt64(nReturnValue);
	m_ExternalEventReturnValues->AddMember(jsonName, jsonValue, m_ExternalEventReturnValues->GetAllocator());
}

void CUIEnvironment::SetBoolResult(const std::string& sReturnValueName, const bool bReturnValue)
{
	if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sReturnValueName))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDEXTERNALEVENTRETURNVALUEKEY, "invalid external return value key: " + sReturnValueName);

	if (AMC::CUIHandleEventResponse::externalValueNameIsReserved(sReturnValueName))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_EXTERNALEVENTRETURNVALUEKEYISRESERVED, "external return value key is reserved: " + sReturnValueName);

	if (m_ExternalEventReturnValues->HasMember(sReturnValueName.c_str()))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_DUPLICATEEXTERNALEVENTRETURNKEY, "duplicate external event return key: " + sReturnValueName);

	rapidjson::Value jsonName;
	rapidjson::Value jsonValue;

	jsonName.SetString(sReturnValueName.c_str(), m_ExternalEventReturnValues->GetAllocator());
	jsonValue.SetBool(bReturnValue);
	m_ExternalEventReturnValues->AddMember(jsonName, jsonValue, m_ExternalEventReturnValues->GetAllocator());
}

void CUIEnvironment::SetDoubleResult(const std::string& sReturnValueName, const LibMCEnv_double dReturnValue)
{
	if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sReturnValueName))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDEXTERNALEVENTRETURNVALUEKEY, "invalid external return value key: " + sReturnValueName);

	if (AMC::CUIHandleEventResponse::externalValueNameIsReserved(sReturnValueName))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_EXTERNALEVENTRETURNVALUEKEYISRESERVED, "external return value key is reserved: " + sReturnValueName);

	if (m_ExternalEventReturnValues->HasMember(sReturnValueName.c_str()))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_DUPLICATEEXTERNALEVENTRETURNKEY, "duplicate external event return key: " + sReturnValueName);

	rapidjson::Value jsonName;
	rapidjson::Value jsonValue;

	jsonName.SetString(sReturnValueName.c_str(), m_ExternalEventReturnValues->GetAllocator());
	jsonValue.SetDouble(dReturnValue);
	m_ExternalEventReturnValues->AddMember(jsonName, jsonValue, m_ExternalEventReturnValues->GetAllocator());
}

IJSONObject* CUIEnvironment::GetExternalEventParameters()
{
    return new CJSONObject(m_ExternalEventParameters, m_ExternalEventParameters.get());
}

IJSONObject* CUIEnvironment::GetExternalEventResults()
{
    return new CJSONObject(m_ExternalEventReturnValues, m_ExternalEventReturnValues.get());
}

bool CUIEnvironment::HasResourceData(const std::string& sIdentifier)
{

    if (m_pUIHandler == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

    auto pResourcePackage = m_pUIHandler->getCoreResourcePackage();
    if (pResourcePackage.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

    auto pResourceEntry = pResourcePackage->findEntryByName(sIdentifier, false);

    return (pResourceEntry.get() != nullptr);
}


void CUIEnvironment::LoadResourceData(const std::string& sResourceName, LibMCEnv_uint64 nResourceDataBufferSize, LibMCEnv_uint64* pResourceDataNeededCount, LibMCEnv_uint8* pResourceDataBuffer)
{
    
    if (m_pUIHandler == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

    auto pResourcePackage = m_pUIHandler->getCoreResourcePackage();
    if (pResourcePackage.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

    auto pResourceEntry = pResourcePackage->findEntryByName(sResourceName, true);
    auto nResourceSize = pResourceEntry->getSize();

    if (pResourceDataNeededCount != nullptr)
        *pResourceDataNeededCount = nResourceSize;

    if (pResourceDataBuffer != nullptr) {
        if (nResourceDataBufferSize < nResourceSize)
            throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_BUFFERTOOSMALL);

        pResourcePackage->readEntryEx(sResourceName, pResourceDataBuffer, nResourceDataBufferSize);
    }


}

std::string CUIEnvironment::LoadResourceString(const std::string& sResourceName)
{
    
    if (m_pUIHandler == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

    auto pResourcePackage = m_pUIHandler->getCoreResourcePackage();
    if (pResourcePackage.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

    return pResourcePackage->readEntryUTF8String(sResourceName);
}

IJSONObject* CUIEnvironment::CreateJSONObject()
{
    return new CJSONObject();
}

IJSONObject* CUIEnvironment::ParseJSONString(const std::string& sJSONString)
{
    return new CJSONObject(sJSONString);
}

IJSONObject* CUIEnvironment::ParseJSONData(const LibMCEnv_uint64 nJSONDataBufferSize, const LibMCEnv_uint8* pJSONDataBuffer)
{
    return new CJSONObject(pJSONDataBuffer, nJSONDataBufferSize);
}

IMachineConfigurationHandler* CUIEnvironment::CreateMachineConfigurationHandler()
{
    return new CMachineConfigurationHandler(m_pUISystemState->getDataModel(), m_pUISystemState->getStateMachineData(), m_pUIHandler->getCoreResourcePackage());
}

ILibraryHandler* CUIEnvironment::CreateLibraryHandler()
{
    sLibraryEnvironment environment;
    environment.m_pDataModel = m_pUISystemState->getDataModel();
    environment.m_pStateMachineData = m_pUISystemState->getStateMachineData();
    environment.m_pResourcePackage = m_pUIHandler->getCoreResourcePackage();
    environment.m_pOperationSequenceHandler = m_pUISystemState->getOperationSequenceHandler();
    return new CLibraryHandler(environment);
}

AMC::PUIFrontendState CUIEnvironment::getFormulaFrontendState()
{
    if (m_pAPIAuth.get() == nullptr)
        return nullptr;
    return m_pAPIAuth->getFrontendState();
}

IFormula* CUIEnvironment::CreateFormula(const std::string& sFormula)
{
    return new CFormula(sFormula, m_pUISystemState->getStateMachineData(), getFormulaFrontendState());
}

std::string CUIEnvironment::EvaluateFormula(const std::string& sFormula)
{
    CFormula formula(sFormula, m_pUISystemState->getStateMachineData(), getFormulaFrontendState());
    return formula.Evaluate();
}

LibMCEnv_double CUIEnvironment::EvaluateFormulaAsDouble(const std::string& sFormula)
{
    CFormula formula(sFormula, m_pUISystemState->getStateMachineData(), getFormulaFrontendState());
    return formula.EvaluateAsDouble();
}

LibMCEnv_int64 CUIEnvironment::EvaluateFormulaAsInteger(const std::string& sFormula)
{
    CFormula formula(sFormula, m_pUISystemState->getStateMachineData(), getFormulaFrontendState());
    return formula.EvaluateAsInteger();
}

bool CUIEnvironment::EvaluateFormulaAsBool(const std::string& sFormula)
{
    CFormula formula(sFormula, m_pUISystemState->getStateMachineData(), getFormulaFrontendState());
    return formula.EvaluateAsBool();
}

IOperationSequenceHandler* CUIEnvironment::GetOperationSequenceHandler(const std::string& sMachineInstance)
{
    auto pHandler = m_pUISystemState->getOperationSequenceHandler();
    if (pHandler.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INTERNALERROR);

    auto pRegistry = callOperationSequenceCore([&]() { return pHandler->findRegistry(sMachineInstance, true); });

    AMC::PResourcePackage pResourcePackage;
    if (m_pUIHandler != nullptr)
        pResourcePackage = m_pUIHandler->getCoreResourcePackage();

    return new COperationSequenceHandler(pRegistry, false, pResourcePackage, AMC::eOperationSequenceOrigin::Editor);
}
