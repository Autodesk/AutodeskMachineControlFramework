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


#include "libmc_mccontext.hpp"
#include "libmc_interfaceexception.hpp"
#include "libmc_apirequesthandler.hpp"
#include "libmc_streamconnection.hpp"
#include "amc_streamregistry.hpp"

#include "pugixml.hpp"

#include "amc_statemachineinstance.hpp"
#include "amc_logger.hpp"
#include "amc_alerthandler.hpp"
#include "amc_telemetry.hpp"
#include "amc_parameterhandler.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_logger_multi.hpp"
#include "amc_logger_callback.hpp"
#include "amc_logger_database.hpp"
#include "amc_ui_handler.hpp"
#include "amc_resourcepackage.hpp"
#include "amc_accesscontrol.hpp"
#include "amc_accessrole.hpp"
#include "amc_firstrunhandler.hpp"
#include "amc_statesignalhandler.hpp"
#include "amc_operationsequencehandler.hpp"

#include "amc_api_factory.hpp"
#include "amc_api_sessionhandler.hpp"

#include "common_importstream_native.hpp"
#include "libmc_exceptiontypes.hpp"


// Include custom headers here.
#include <iostream>

#define MACHINEDEFINITION_XMLSCHEMA "http://schemas.autodesk.com/amc/machinedefinitions/2020/02"
#define MACHINEDEFINITIONTEST_XMLSCHEMA "http://schemas.autodesk.com/amc/testdefinitions/2020/02"

#define LIBMC_SYSTEMTHREAD_INTERVAL_MILLISECONDS 10

using namespace LibMC::Impl;
using namespace AMC;

/*************************************************************************************************************************
 Class definition of CMCContext 
**************************************************************************************************************************/

CMCContext::CMCContext(LibMCData::PDataModel pDataModel)
    : m_bIsTestingEnvironment (false)
{
    LibMCAssertNotNull(pDataModel.get());

    bool bEnableJournalLogging = false;

    // Create Chrono Object
    auto pGlobalChrono = std::make_shared<AMCCommon::CChrono>();

    m_pEnvironmentWrapper = LibMCEnv::CWrapper::loadLibraryFromSymbolLookupMethod((void*) LibMCEnv::Impl::LibMCEnv_GetProcAddress);

    // Create Log Multiplexer to StdOut and Database
    auto pMultiLogger = std::make_shared<AMC::CLogger_Multi>(pGlobalChrono);
    pMultiLogger->addLogger(std::make_shared<AMC::CLogger_Database> (pDataModel, pGlobalChrono));
    if (pDataModel->HasLogCallback())
        pMultiLogger->addLogger(std::make_shared<AMC::CLogger_Callback>(pDataModel, pGlobalChrono));

    // Create State Journal
    m_pStateJournal = std::make_shared<CStateJournal>(std::make_shared<CStateJournalStream>(pDataModel->CreateJournalSession(), pMultiLogger, bEnableJournalLogging), pGlobalChrono);

    // Create system state
    m_pSystemState = std::make_shared <CSystemState> (pMultiLogger, pDataModel, m_pEnvironmentWrapper, m_pStateJournal, "./testoutput", pGlobalChrono);

    // Create API Handlers for data model requests
    m_pAPI = std::make_shared<AMC::CAPI>(pGlobalChrono, pDataModel);
    CAPIFactory factory (m_pAPI, m_pSystemState, m_InstanceList);

    // State machines address client sessions through the system state, for example to hand a download over.
    m_pSystemState->setSessionHandler(m_pAPI->getSessionHandler());

    // ZIP streams of exports that a crash or a forced stop interrupted can not be resumed; their files only
    // hold disk space and are removed before the state machines start.
    uint32_t nDiscardedZIPStreams = pDataModel->CreateStorage()->DiscardUnfinishedZIPStreams();
    if (nDiscardedZIPStreams > 0)
        m_pSystemState->logger()->logMessage("Discarded " + std::to_string(nDiscardedZIPStreams) + " unfinished ZIP stream(s) from an earlier run", "system", AMC::eLogLevel::Message);

    // Create API Documentation handler
    m_pAPIDocumentationHandler = std::make_shared <CAPIHandler_APIDocs>(m_pSystemState->getClientHash());
    m_pAPI->registerHandler(m_pAPIDocumentationHandler);

    // Create Client Dist Handler
    m_pClientDistHandler = std::make_shared <CAPIHandler_Root>(m_pSystemState->getClientHash ());
    m_pAPI->registerHandler(m_pClientDistHandler);

    // Proper threadsafe reading out of Base Temp directory (even if it might not matter at startup).
    auto pInstallationInformation = pDataModel->GetInstallationInformationObject();
    std::string sTempPath = pInstallationInformation->GetBaseTempDirectory();

    if (sTempPath.empty()) {
        // Set Temporary Path (as default value)
#ifdef _WIN32
        std::vector<wchar_t> TempPathBuffer;
        TempPathBuffer.resize(MAX_PATH + 1);
        auto nSize = GetTempPathW(MAX_PATH, TempPathBuffer.data());
        if (nSize == 0)
            throw ELibMCNoContextException(LIBMC_ERROR_COULDNOTGETTEMPPATHFROMWINDOWS);

        TempPathBuffer[MAX_PATH] = 0;
        sTempPath = AMCCommon::CUtils::UTF16toUTF8(TempPathBuffer.data());
        m_pSystemState->driverHandler()->setTempBasePath(sTempPath);

#else
        sTempPath = "/tmp";
#endif
    }

    m_pSystemState->driverHandler()->setTempBasePath(sTempPath);
}

CMCContext::~CMCContext()
{
    // Workers still use the system state and the dynamically loaded plugin code.
    TerminateAllThreads();
    m_Instances.clear();
    m_InstanceList.clear();
    m_Plugins.clear();
}


void CMCContext::ParseConfiguration(const std::string & sXMLString)
{

    try {

        pugi::xml_document doc;
        pugi::xml_parse_result result = doc.load_string(sXMLString.c_str());
        if (!result)
            throw ELibMCNoContextException(LIBMC_ERROR_COULDNOTPARSECONFIGURATION);

        pugi::xml_node mainNode;

        auto machinedefinitionNode = doc.child("machinedefinition");
        auto testdefinitionNode = doc.child("testdefinition");

        if (!machinedefinitionNode.empty()) {
            mainNode = machinedefinitionNode;
            m_bIsTestingEnvironment = false;
        }

        if (!testdefinitionNode.empty()) {
            if (!mainNode.empty ())
                throw ELibMCNoContextException(LIBMC_ERROR_AMBIGIOUSMAINNODE);
            mainNode = testdefinitionNode;
            m_bIsTestingEnvironment = true;
        } 


        if (mainNode.empty()) {
            throw ELibMCNoContextException(LIBMC_ERROR_MISSINGMAINNODE);
        }


        auto xmlnsAttrib = mainNode.attribute("xmlns");
        if (xmlnsAttrib.empty())
            throw ELibMCNoContextException(LIBMC_ERROR_MISSINGXMLSCHEMA);

        std::string xmlns(xmlnsAttrib.as_string());
        if (m_bIsTestingEnvironment) {
            if (xmlns != MACHINEDEFINITIONTEST_XMLSCHEMA)
                throw ELibMCCustomException(LIBMC_ERROR_INVALIDXMLSCHEMA, xmlns);
        }
        else {
            if (xmlns != MACHINEDEFINITION_XMLSCHEMA)
                throw ELibMCCustomException(LIBMC_ERROR_INVALIDXMLSCHEMA, xmlns);

        }


        m_pSystemState->logger()->logMessage("Reading access control information", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
        auto accessControlNode = mainNode.child("accesscontrol");
        if (!accessControlNode.empty()) {

            loadAccessControl(accessControlNode);

        }
        else {
            // Fall back is a single role with no specific permissions
            m_pSystemState->accessControl()->setToNoAccessControl ();
            loadFirstRunSettings(pugi::xml_node());
        }

        auto internationalizationNode = mainNode.child("internationalization");
        if (!internationalizationNode.empty()) {
            auto pUserManagementPolicy = m_pSystemState->accessControl()->getUserManagementPolicy();
            for (auto languageNode : internationalizationNode.children("language")) {
                std::string sLanguageIdentifier = languageNode.attribute("identifier").as_string();
                std::string sLanguageName = languageNode.attribute("name").as_string();
                pUserManagementPolicy->addLanguage(sLanguageIdentifier, sLanguageName);
            }
        }


        m_pSystemState->logger()->logMessage("Reading alert information", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
        auto alertsNode = mainNode.child("alerts");
        if (!alertsNode.empty()) {

            loadAlertDefinitions(alertsNode);

        }

        auto enumerationsNode = mainNode.child("enumerations");
        if (!enumerationsNode.empty()) {
            m_pSystemState->logger()->logMessage("Reading enumerations", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
            loadEnumerations(enumerationsNode);
            checkEnumerationRegistry();
        }

        auto sCoreResourcePath = m_pSystemState->getLibraryResourcePath("core");
        m_pSystemState->logger()->logMessage("Loading core resources from " + sCoreResourcePath + "...", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
        auto pResourcePackageStream = std::make_shared<AMCCommon::CImportStream_Native>(sCoreResourcePath);
        m_pCoreResourcePackage = CResourcePackage::makeFromStream(pResourcePackageStream, sCoreResourcePath, AMCPACKAGE_SCHEMANAMESPACE);


        m_pSystemState->logger()->logMessage("Loading drivers...", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
        auto driversNodes = mainNode.children("driver");
        for (pugi::xml_node driversNode : driversNodes)
        {
            addDriver(driversNode);
        }

        auto apiNode = mainNode.child("api");
        bool bHasDocumentationResource = false;
        if (!apiNode.empty()) {

            auto documentationResourceAttrib = apiNode.attribute("documentationresource");
            std::string sDocumentationResource = documentationResourceAttrib.as_string();

            if (!sDocumentationResource.empty()) {

                m_pSystemState->logger()->logMessage("Loading documentation resource: " + sDocumentationResource, LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);

                std::string sAPIDocumentationJSON = m_pCoreResourcePackage->readEntryUTF8String(sDocumentationResource);
                m_pAPIDocumentationHandler->setCustomDocumentationJSON(sAPIDocumentationJSON);

                bHasDocumentationResource = true;
            }

        }

        if (!bHasDocumentationResource)
            m_pSystemState->logger()->logMessage("No custom API definition given.", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);


        m_pSystemState->logger()->logMessage("Initializing state machines...", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
        auto statemachinesNodes = mainNode.children("statemachine");
        for (pugi::xml_node instanceNode : statemachinesNodes)
        {
            addMachineInstance(instanceNode);
        }


        m_pSystemState->logger()->logMessage("Starting Journal recording...", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
        // Start journal recording
        m_pStateJournal->startRecording();

        // Load persistent parameters
        auto pDataModel = m_pSystemState->getDataModelInstance();
        auto pPersistencyHandler = pDataModel->CreatePersistencyHandler();
        std::vector<std::string> persistencyWarnings;
        for (auto pStateMachineInstance : m_InstanceList)
            pStateMachineInstance->getParameterHandler()->loadPersistentParameters(pPersistencyHandler, m_pSystemState->getAbsoluteTimeStamp (), &persistencyWarnings);
        for (auto& sWarning : persistencyWarnings)
            m_pSystemState->logger()->logMessage("Persistent parameter: " + sWarning, LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Warning);

        // Load User Interface
        auto userInterfaceNode = mainNode.child("userinterface");
        if (userInterfaceNode.empty()) {

            if (!m_bIsTestingEnvironment)
                throw ELibMCNoContextException(LIBMC_ERROR_NOUSERINTERFACEDEFINITION);

            m_pSystemState->logger()->logMessage("Using default testing UI Handler...", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
            m_pSystemState->uiHandler()->setCoreResourcePackage(m_pCoreResourcePackage);
        }
        else {

            // Load user interface
            auto uiLibraryAttrib = userInterfaceNode.attribute("library");
            if (uiLibraryAttrib.empty())
                throw ELibMCNoContextException(LIBMC_ERROR_NOUSERINTERFACEPLUGIN);

            auto sUILibraryPath = m_pSystemState->getLibraryPath(uiLibraryAttrib.as_string());

            m_pSystemState->logger()->logMessage("Loading UI Handler...", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
            m_pSystemState->uiHandler()->setCoreResourcePackage(m_pCoreResourcePackage);
            m_pSystemState->uiHandler()->loadFromXML(userInterfaceNode, sUILibraryPath);
        }

        initializeFirstRun();

    }
    catch (std::exception& E) {
        m_pSystemState->logger()->logMessage(std::string ("initialization error: ") + E.what(), LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::CriticalError);
        throw;
    }

}


void CMCContext::SetParameterOverride(const std::string& sParameterPath, const std::string& sParameterValue)
{
    auto pStateMachineData = m_pSystemState->stateMachineData();

    std::string sParameterInstance;
    std::string sParameterGroup;
    std::string sParameterName;

    pStateMachineData->extractParameterDetailsFromDotString(sParameterPath, sParameterInstance, sParameterGroup, sParameterName, false, false);

    auto pParameterInstanceHandler = pStateMachineData->getParameterHandler(sParameterInstance);
    auto pParameterGroup = pParameterInstanceHandler->findGroup(sParameterGroup, true);

    auto eDataType = pParameterGroup->getParameterDataTypeByName(sParameterName);

    switch (eDataType) {
    case AMC::eParameterDataType::String:
    case AMC::eParameterDataType::UUID:
    case AMC::eParameterDataType::ScalarFunction:
    case AMC::eParameterDataType::Asset:
    case AMC::eParameterDataType::Enum:
    case AMC::eParameterDataType::UUIDList:
        pParameterGroup->setParameterValueByName(sParameterName, sParameterValue);
        break;
    case AMC::eParameterDataType::Integer:
        pParameterGroup->setIntParameterValueByName(sParameterName, AMCCommon::CUtils::stringToInteger(sParameterValue));
        break;
    case AMC::eParameterDataType::Double:
        pParameterGroup->setDoubleParameterValueByName(sParameterName, AMCCommon::CUtils::stringToDouble(sParameterValue));
        break;
    case AMC::eParameterDataType::Bool:
        pParameterGroup->setBoolParameterValueByName(sParameterName, AMCCommon::CUtils::stringToBool(sParameterValue));
        break;
    default:
        throw ELibMCCustomException(LIBMC_ERROR_INVALIDVARIABLETYPE, sParameterPath);
    }
}


void CMCContext::RegisterLibraryPath(const std::string& sLibraryName, const std::string& sLibraryPath, const std::string& sLibraryResource)
{
    m_pSystemState->logger()->logMessage("mapping " + sLibraryName + " to " + sLibraryPath + "...", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
    m_pSystemState->addLibraryPath(sLibraryName, sLibraryPath, sLibraryResource);    
}

void CMCContext::SetTempBasePath(const std::string& sTempBasePath)
{
    if (sTempBasePath.empty())
        throw ELibMCNoContextException(LIBMC_ERROR_TEMPBASEPATHEMPTY);

    m_pSystemState->driverHandler()->setTempBasePath(sTempBasePath);

}

void CMCContext::SetFirstRunSetupCode(const std::string& sSetupCode)
{
    m_pSystemState->getFirstRunHandlerInstance()->setServerSetupCode(sSetupCode);
}


void CMCContext::LoadClientPackage(const std::string& sResourcePath)
{
    auto pStream = std::make_shared<AMCCommon::CImportStream_Native>(sResourcePath);
    auto pPackage = CResourcePackage::makeFromStream(pStream, sResourcePath, AMCPACKAGE_SCHEMANAMESPACE);

    m_pClientDistHandler->LoadClientPackage (pPackage);
}

void CMCContext::LoadAPIDocumentation(const std::string& sResourcePath)
{
    auto pStream = std::make_shared<AMCCommon::CImportStream_Native>(sResourcePath);
    auto pPackage = CResourcePackage::makeFromStream(pStream, sResourcePath, AMCPACKAGE_SCHEMANAMESPACE);

    m_pAPIDocumentationHandler->LoadAPIDocsPackage(pPackage);

}

struct xml_sstream_writer : pugi::xml_writer
{
    std::stringstream resultStream;

    virtual void write(const void* data, size_t size)
    {
        resultStream << std::string (static_cast<const char*>(data), size);
    }
};

void CMCContext::addDriver(const pugi::xml_node& xmlNode)
{
    auto nameAttrib = xmlNode.attribute("name");
    if (nameAttrib.empty())
        throw ELibMCNoContextException(LIBMC_ERROR_MISSINGDRIVERNAME);
    std::string sName(nameAttrib.as_string());


    auto typeAttrib = xmlNode.attribute("type");
    if (typeAttrib.empty())
        throw ELibMCCustomException(LIBMC_ERROR_MISSINGDRIVERTYPE, sName);
    std::string sType(typeAttrib.as_string());

    auto libraryAttrib = xmlNode.attribute("library");
    if (libraryAttrib.empty())
        throw ELibMCCustomException(LIBMC_ERROR_MISSINGDRIVERLIBRARY, sName);
    std::string sLibraryName(libraryAttrib.as_string());
    
    m_pSystemState->logger()->logMessage("Initializing " + sName + " (" + sType + "@" + sLibraryName + ")", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);

    std::string sConfigurationData = "";

    std::string sConfigSchema = xmlNode.attribute("configurationschema").as_string ();
    std::string sConfigResource = xmlNode.attribute("configurationresource").as_string ();
    if ((!sConfigResource.empty()) && (!sConfigSchema.empty()))
        throw ELibMCCustomException(LIBMC_ERROR_AMBIGUOUSDRIVERCONFIGURATION, sName);

    // If configuration schema is given, then the driver configuration is inlined in the config XML.
    if (!sConfigSchema.empty()) {
        pugi::xml_document config_document;
        xml_sstream_writer config_writer;

        // Copy driver node content into driver configuration XML.
        auto driverNode = config_document.append_child("driverconfiguration");
        driverNode.append_attribute("xmlns").set_value(sConfigSchema.c_str());
        for (auto subNode : xmlNode.children()) {
            driverNode.prepend_copy(subNode);
        }
       
        config_document.save(config_writer);

        sConfigurationData = config_writer.resultStream.str();
    }

    if (!sConfigResource.empty()) {
        sConfigurationData = m_pCoreResourcePackage->readEntryUTF8String(sConfigResource);
    }

    // A missing library registration is a configuration error, before any driver is loaded.
    auto libraryPath = m_pSystemState->getLibraryPath(sLibraryName);
    auto resourcePath = m_pSystemState->getLibraryResourcePath(sLibraryName);
    try {
        m_pSystemState->driverHandler()->registerDriver(sName, sType, sLibraryName, libraryPath, resourcePath, sConfigurationData, m_pCoreResourcePackage);
        m_pSystemState->addDriverVersionInfo(sName);
    } 
    catch (std::exception & E) {
        m_pSystemState->logger()->logMessage(std::string ("Driver error: ") + E.what(), LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::FatalError);
    }

}

AMC::PStateMachineInstance CMCContext::addMachineInstance(const pugi::xml_node& xmlNode)
{
    auto nameAttrib = xmlNode.attribute("name");
    if (nameAttrib.empty())
        throw ELibMCNoContextException(LIBMC_ERROR_MISSINGINSTANCENAME);
    std::string sName (nameAttrib.as_string());

    auto descriptionAttrib = xmlNode.attribute("description");
    if (descriptionAttrib.empty())
        throw ELibMCCustomException(LIBMC_ERROR_MISSINGINSTANCEDESCRIPTION, sName);
    std::string sDescription(descriptionAttrib.as_string());

    auto initstateAttrib = xmlNode.attribute("initstate");
    if (initstateAttrib.empty())
        throw ELibMCCustomException(LIBMC_ERROR_MISSINGINITSTATE, sName);
    std::string sInitState(initstateAttrib.as_string());
    if (sInitState.length() == 0)
        throw ELibMCCustomException(LIBMC_ERROR_EMPTYINITSTATE, sName);

    auto failedstateAttrib = xmlNode.attribute("failedstate");
    if (failedstateAttrib.empty())
        throw ELibMCCustomException(LIBMC_ERROR_MISSINGFAILEDSTATE, sName);
    std::string sFailedState(failedstateAttrib.as_string());
    if (sFailedState.length() == 0)
        throw ELibMCCustomException(LIBMC_ERROR_EMPTYFAILEDSTATE, sName);

    auto successstateAttrib = xmlNode.attribute("successstate");
    std::string sSuccessState = successstateAttrib.as_string ();

    auto libraryAttrib = xmlNode.attribute("library");
    if (libraryAttrib.empty())
        throw ELibMCCustomException(LIBMC_ERROR_MISSINGPLUGINNAME, sName);
    std::string slibraryName (libraryAttrib.as_string());
    if (slibraryName.length() == 0)
        throw ELibMCCustomException(LIBMC_ERROR_EMPTYPLUGINNAME, sName);

    auto pInstance = findMachineInstance(sName, false);
    if (pInstance.get() != nullptr)
        throw ELibMCCustomException(LIBMC_ERROR_DUPLICATESTATENAME, sName);

    if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sName))
        throw ELibMCCustomException(LIBMC_ERROR_INVALIDSTATEMACHINENAME, sName);

    
    m_pSystemState->logger()->logMessage("Creating state machine \"" + sName + "\"", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
    pInstance = std::make_shared<CStateMachineInstance> (sName, sDescription, m_pEnvironmentWrapper, m_pSystemState, m_pStateJournal);

    // Signal statistics change with every signal, so they do not wake the frontend; they arrive with the status heartbeat.
    auto pSystemParameterHandler = m_pSystemState->stateMachineData()->getParameterHandler("system");
    auto pSignalInformationGroup = std::make_shared<CParameterGroup>("signals_" + sName, sName + " Signals", m_pSystemState->getGlobalChronoInstance());
    pSystemParameterHandler->addGroup(pSignalInformationGroup);

    auto pStateSignalHandler = m_pSystemState->stateSignalHandler();
	auto pStateSignalInstance = pStateSignalHandler->registerInstance(sName);

    auto signalNodes = xmlNode.children("signaldefinition");
    for (pugi::xml_node signalNode : signalNodes) {
        auto signalNameAttrib = signalNode.attribute("name");
        if (signalNameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGSIGNALNAME, "statemachine " + sName);

        std::vector<CStateSignalParameter> SignalParameters;
        std::vector<CStateSignalParameter> SignalResults;
        uint32_t nSignalReactionTimeOut = 0;
		uint32_t nAutomaticArchiveTimeInMS = 0;
        uint32_t nSignalQueueSize = 0;

        std::string sSignalName = signalNameAttrib.as_string();
        readSignalParameters(sSignalName, signalNode, SignalParameters, SignalResults, nSignalReactionTimeOut, nAutomaticArchiveTimeInMS, nSignalQueueSize);

        pStateSignalInstance->addSignalDefinition(sSignalName, SignalParameters, SignalResults, nSignalReactionTimeOut, nAutomaticArchiveTimeInMS, nSignalQueueSize, pSignalInformationGroup);

    }





    auto pParameterHandler = pInstance->getParameterHandler();

    // Load all value parameters
    auto parameterGroupNodes = xmlNode.children("parametergroup");
    for (pugi::xml_node parameterGroupNode : parameterGroupNodes) {
        auto groupNameAttrib = parameterGroupNode.attribute("name");
        if (groupNameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERGROUPNAME, "statemachine " + sName);
        auto groupDescriptionAttrib = parameterGroupNode.attribute("description");
        if (groupDescriptionAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERGROUPDESCRIPTION, groupNameAttrib.as_string ());

        auto pGroup = pParameterHandler->addGroup(groupNameAttrib.as_string(), groupDescriptionAttrib.as_string());
        pGroup->setJournal(m_pStateJournal, sName);
        loadParameterGroup(parameterGroupNode, pGroup);
    }

    // Load all driver parameters
    auto driverParameterGroupNodes = xmlNode.children("driverparametergroup");
    for (pugi::xml_node driverParameterGroupNode : driverParameterGroupNodes) {
        auto groupNameAttrib = driverParameterGroupNode.attribute("name");
        if (groupNameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERGROUPNAME, "statemachine " + sName);
        auto groupDescriptionAttrib = driverParameterGroupNode.attribute("description");
        if (groupDescriptionAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERGROUPDESCRIPTION, groupNameAttrib.as_string ());

        auto pGroup = pParameterHandler->addGroup(groupNameAttrib.as_string(), groupDescriptionAttrib.as_string());
        pGroup->setJournal(m_pStateJournal, sName);
        loadDriverParameterGroup(driverParameterGroupNode, pGroup);
    }


    // Load all derived parameters
    for (pugi::xml_node parameterGroupNode : parameterGroupNodes) {
        auto groupNameAttrib = parameterGroupNode.attribute("name");
        if (groupNameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERGROUPNAME, "statemachine " + sName);

        auto pGroup = pParameterHandler->findGroup(groupNameAttrib.as_string(), true);
        loadParameterGroupDerives(parameterGroupNode, pGroup, sName);
    }


    auto statesNodes = xmlNode.children("state");
    for (pugi::xml_node stateNode : statesNodes)
    {

        auto stateNameAttrib = stateNode.attribute("name");
        if (stateNameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGSTATENAME, "statemachine " + sName);

        uint32_t nRepeatDelay;

        auto repeatDelayAttrib = stateNode.attribute("repeatdelay");
        if (!repeatDelayAttrib.empty()) {
            nRepeatDelay = repeatDelayAttrib.as_int();
        }
        else {
            if (m_bIsTestingEnvironment) {
                nRepeatDelay = AMC_DEFAULTREPEATDELAY_FOR_TESTING_MS;
            }
            else
            {
                throw ELibMCCustomException(LIBMC_ERROR_MISSINGREPEATDELAY, stateNameAttrib.as_string());
            }
            
        }

        auto pState = pInstance->addState(stateNameAttrib.as_string(), nRepeatDelay);
        

    }


    // Load Out States
    auto pOperationSequenceRegistry = m_pSystemState->operationSequenceHandler()->createRegistry(sName);
    for (pugi::xml_node stateNode : statesNodes)
    {
        auto stateNameAttrib = stateNode.attribute("name");
        if (stateNameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGSTATENAME, "statemachine " + sName);

        auto pState = pInstance->findState(stateNameAttrib.as_string(), true);
        std::set<std::string> outStateNames;

        auto outstateNodes = stateNode.children("outstate");
        for (pugi::xml_node outstateNode : outstateNodes) {
            auto targetAttrib = outstateNode.attribute("target");
            if (targetAttrib.empty())
                throw ELibMCCustomException(LIBMC_ERROR_MISSINGOUTSTATETARGET, pState->getName ());

            auto pTargetState = pInstance->findState(targetAttrib.as_string (), false);
            if (pTargetState.get() == nullptr)
                throw ELibMCCustomException(LIBMC_ERROR_INVALIDOUTSTATETARGET, targetAttrib.as_string());

            pState->addOutState(pTargetState);
            outStateNames.insert(pTargetState->getName());
        }

        pOperationSequenceRegistry->registerState(pState->getName(), outStateNames);
    }

    pOperationSequenceRegistry->loadFromStore();

    // Load all telemetry channels for the state machine
    auto pTelemetryHandler = m_pSystemState->getTelemetryHandlerInstance();

	auto telemetryNode = xmlNode.child("telemetry");
    if (!telemetryNode.empty()) {
        auto telemetryNodes = telemetryNode.children("channel");
        for (pugi::xml_node telemetryChannelNode : telemetryNodes) {
            auto channelIdentifierAttrib = telemetryChannelNode.attribute("identifier");
            auto channelDescriptionAttrib = telemetryChannelNode.attribute("description");
            auto channelTypeAttrib = telemetryChannelNode.attribute("type");

            std::string sChannelIdentifier = channelIdentifierAttrib.as_string();
            std::string sChannelDescription = channelDescriptionAttrib.as_string();
            std::string sChannelType = channelTypeAttrib.as_string();

            if (sChannelIdentifier.empty())
                throw ELibMCCustomException(LIBMC_ERROR_MISSINGTELEMETRYCHANNELIDENTIFIER, "state machine " + sName);
            if (sChannelDescription.empty())
                throw ELibMCCustomException(LIBMC_ERROR_MISSINGTELEMETRYCHANNELDESCRIPTION, "state machine " + sName);
            if (!AMCCommon::CUtils::stringIsValidAlphanumericPathString(sChannelIdentifier))
                throw ELibMCCustomException(LIBMC_ERROR_INVALIDTELEMETRYCHANNELIDENTIFIER, sChannelIdentifier + " (state machine " + sName + ")");

            LibMCData::eTelemetryChannelType eChannelType = LibMCData::eTelemetryChannelType::CustomMarker;
            if (!sChannelType.empty())
                eChannelType = CTelemetryChannel::mapChannelTypeStringToDataChannelType(sChannelType);

            std::string sGlobalChannelIdentifier = sName + "." + sChannelIdentifier;
            pTelemetryHandler->registerChannel(sGlobalChannelIdentifier, sChannelDescription, eChannelType);

        }
    }



    pInstance->setInitState(sInitState);
    pInstance->setFailedState(sFailedState);
    if (!sSuccessState.empty()) {
        pInstance->setSuccessState(sSuccessState);
    }

    // load Plugin DLLs
    auto pPlugin = loadPlugin (m_pSystemState->getLibraryPath (slibraryName));
    LibMCPlugin::PStateFactory pStateFactory;
    try {
        pStateFactory = pPlugin->CreateStateFactory(sName);
    }
    catch (std::exception & E) {
        throw ELibMCInterfaceException(LIBMC_ERROR_COULDNOTCREATESTATEFACTORY, E.what());
    }

    pInstance->setStateFactory(pStateFactory);
        
    if (m_InstanceList.size() >= MAXSTATEMACHINEINSTANCECOUNT)
        throw ELibMCNoContextException(LIBMC_ERROR_TOOMANYMACHINEINSTANCES);

    m_Instances.insert(std::make_pair(sName, pInstance));
    m_InstanceList.push_back(pInstance);

    return pInstance;
}


void CMCContext::readSignalParameters(const std::string& sSignalName, const pugi::xml_node& xmlNode, std::vector<AMC::CStateSignalParameter>& Parameters, std::vector<AMC::CStateSignalParameter>& Results, uint32_t & nSignalReactionTimeOut, uint32_t& nAutomaticArchiveTimeInMS, uint32_t& nSignalQueueSize)
{

    auto reactionTimeOutAttrib = xmlNode.attribute("reactiontimeout");
    if (!reactionTimeOutAttrib.empty()) {
		nSignalReactionTimeOut = reactionTimeOutAttrib.as_uint();
        if (nSignalReactionTimeOut < AMC_SIGNAL_MINREACTIONTIMEINMS)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDSIGNALREACTIONTIMEOUT, sSignalName);
        if (nSignalReactionTimeOut > AMC_SIGNAL_MAXREACTIONTIMEINMS)
            throw ELibMCCustomException(LIBMC_ERROR_INVALIDSIGNALREACTIONTIMEOUT, sSignalName);
    }
    else {
		nSignalReactionTimeOut = 3600000; // Default value is 1 hour
    }
		

    auto archiveTimeAttrib = xmlNode.attribute("archivetime");
    if (!archiveTimeAttrib.empty()) {
        nAutomaticArchiveTimeInMS = archiveTimeAttrib.as_uint();
        if (nAutomaticArchiveTimeInMS < AMC_SIGNAL_MINARCHIVETIMEINMS)
            throw ELibMCCustomException(LIBMC_ERROR_INVALIDSIGNALARCHIVETIMEOUT, sSignalName);
        if (nAutomaticArchiveTimeInMS > AMC_SIGNAL_MAXARCHIVETIMEINMS)
            throw ELibMCCustomException(LIBMC_ERROR_INVALIDSIGNALARCHIVETIMEOUT, sSignalName);
    }
    else {
        nAutomaticArchiveTimeInMS = 3600000; // Default value is 1 hour
    }
    

    auto queueSizeAttrib = xmlNode.attribute("queuesize");
    if (!queueSizeAttrib.empty()) {
        nSignalQueueSize = queueSizeAttrib.as_uint();
        if (nSignalQueueSize < AMC_SIGNAL_MINQUEUESIZE)
            throw ELibMCCustomException(LIBMC_ERROR_INVALIDSIGNALQUEUESIZE, sSignalName);

        if (nSignalQueueSize > AMC_SIGNAL_MAXQUEUESIZE)
            throw ELibMCCustomException(LIBMC_ERROR_INVALIDSIGNALQUEUESIZE, sSignalName);
    }
    else {
		nSignalQueueSize = 1; // Default value is 1
    }

    auto signalParameters = xmlNode.children("parameter");
    for (pugi::xml_node signalParameter : signalParameters) {
        auto parameterNameAttrib = signalParameter.attribute("name");
        if (parameterNameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERNAME, sSignalName);

        auto parameterTypeAttrib = signalParameter.attribute("type");
        if (parameterTypeAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERTYPE, sSignalName + "/" + parameterNameAttrib.as_string ());

        Parameters.push_back(CStateSignalParameter(parameterNameAttrib.as_string(), parameterTypeAttrib.as_string(), true));
    }

    auto optionalParameters = xmlNode.children("optionalparameter");
    for (pugi::xml_node signalParameter : optionalParameters) {
        auto parameterNameAttrib = signalParameter.attribute("name");
        if (parameterNameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERNAME, sSignalName);

        auto parameterTypeAttrib = signalParameter.attribute("type");
        if (parameterTypeAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERTYPE, sSignalName + "/" + parameterNameAttrib.as_string());

        Parameters.push_back(CStateSignalParameter(parameterNameAttrib.as_string(), parameterTypeAttrib.as_string(), false));
    }

    auto signalResults = xmlNode.children("result");
    for (pugi::xml_node signalResult : signalResults) {
        auto parameterNameAttrib = signalResult.attribute("name");
        if (parameterNameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERNAME, sSignalName);

        auto parameterTypeAttrib = signalResult.attribute("type");
        if (parameterTypeAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERTYPE, sSignalName + "/" + parameterNameAttrib.as_string());

        Results.push_back(CStateSignalParameter(parameterNameAttrib.as_string(), parameterTypeAttrib.as_string(), true));
    }

    auto optionalResults = xmlNode.children("optionalresult");
    for (pugi::xml_node signalResult : optionalResults) {
        auto parameterNameAttrib = signalResult.attribute("name");
        if (parameterNameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERNAME, sSignalName);

        auto parameterTypeAttrib = signalResult.attribute("type");
        if (parameterTypeAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERTYPE, sSignalName + "/" + parameterNameAttrib.as_string());

        Results.push_back(CStateSignalParameter(parameterNameAttrib.as_string(), parameterTypeAttrib.as_string(), false));
    }

}


void CMCContext::loadDriverParameterGroup(const pugi::xml_node& xmlNode, AMC::PParameterGroup pGroup)
{
    LibMCAssertNotNull (pGroup.get ())

    auto driverNameAttrib = xmlNode.attribute("driver");
    if (driverNameAttrib.empty())
        throw ELibMCCustomException(LIBMC_ERROR_MISSINGDRIVERNAME, pGroup->getName ());

    auto driverGroup = m_pSystemState->driverHandler()->getDriverParameterGroup(driverNameAttrib.as_string ());
    pGroup->addDerivativesFromGroup(driverGroup);

}

void CMCContext::loadAlertDefinitions(const pugi::xml_node& xmlNode)
{
    auto alertHandler = m_pSystemState->alertHandler();

    auto alertNodes = xmlNode.children("alert");
    for (auto alertNode : alertNodes) {
        std::string sIdentifier = alertNode.attribute("identifier").as_string();
        std::string sLevel = alertNode.attribute("level").as_string();
        std::string sAcknowledgePermission = alertNode.attribute("acknowledgepermission").as_string();

        if (sIdentifier.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGALERTIDENTIFIER);
        if (sLevel.empty())
            throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGALERTLEVEL);

        bool bNeedsAcknowledgement = !sAcknowledgePermission.empty();

        LibMCData::eAlertLevel alertLevel = CAlertDefinition::stringToAlertLevel(sLevel, true);

        AMC::CLanguageString description(alertNode, "description");

        auto pDefinition = alertHandler->addDefinition(sIdentifier, alertLevel, description, bNeedsAcknowledgement);
        if (bNeedsAcknowledgement) {
            auto accessControl = m_pSystemState->accessControl();
            auto pNeededPermission = accessControl->findPermission(sAcknowledgePermission, true);
            pDefinition->setAckPermissionIdentifier(pNeededPermission->getIdentifier());
        }

    }

}

void CMCContext::loadAccessControl(const pugi::xml_node& xmlNode)
{
    auto accessControl = m_pSystemState->accessControl();

    auto permissionsNode = xmlNode.child("permissions");
    if (permissionsNode.empty ())
        throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGACCESSCONTROLPERMISSIONS);

    auto permissionNodes = permissionsNode.children("permission");

    for (pugi::xml_node permissionNode : permissionNodes) {
        auto identifierAttrib = permissionNode.attribute("identifier");
        CLanguageString displaynameAttrib(permissionNode, "displayname");
        CLanguageString descriptionAttrib(permissionNode, "description");

        accessControl->addPermission(identifierAttrib.as_string(), displaynameAttrib, descriptionAttrib);
    }

    auto rolesNode = xmlNode.child("roles");
    if (rolesNode.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGACCESSCONTROLROLES);

    auto defaultRoleAttrib = rolesNode.attribute("default");
    if (defaultRoleAttrib.empty ())
        throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGDEFAULTACCESSROLE);
    std::string sDefaultRole = defaultRoleAttrib.as_string();
    if (sDefaultRole.empty ())
        throw ELibMCInterfaceException(LIBMC_ERROR_MISSINGDEFAULTACCESSROLE);

    auto roleNodes = rolesNode.children("role");
    for (pugi::xml_node roleNode : roleNodes) {
        auto identifierAttrib = roleNode.attribute("identifier");
        CLanguageString displaynameAttrib(roleNode, "displayname");
        CLanguageString descriptionAttrib(roleNode, "description");

        auto pRole = accessControl->addRole(identifierAttrib.as_string(), displaynameAttrib, descriptionAttrib);

        auto rolePermissionsNodes = roleNode.children("permission");
        if (!rolePermissionsNodes.empty()) {

            for (auto rolePermissionNode : rolePermissionsNodes) {
                auto rolePermissionIdentifier = rolePermissionNode.attribute("identifier");

                if (rolePermissionIdentifier.empty())
                    throw ELibMCCustomException(LIBMC_ERROR_MISSINGROLEPERMISSIONIDENTIFIER, pRole->getIdentifier());

                auto pPermission = accessControl->findPermission(rolePermissionIdentifier.as_string(), true);
                pRole->addPermission(pPermission);
            }
        }

        pRole->setMigrateTo(roleNode.attribute("migrateto").as_string());
    }

    for (auto pRole : accessControl->getRoles()) {
        std::string sMigrateTo = pRole->getMigrateTo();
        if (!sMigrateTo.empty())
            accessControl->findRole(sMigrateTo, true);
    }

    for (auto pRole : accessControl->getRoles())
        accessControl->resolveMigratedRole(pRole->getIdentifier());

    accessControl->setDefaultRole(sDefaultRole);
    if (accessControl->getDefaultRole()->isDeprecated())
        throw ELibMCCustomException(LIBMC_ERROR_INVALIDACCESSROLEIDENTIFIER, "default role must not be deprecated: " + sDefaultRole);

    if (!xmlNode.child("defaultusers").empty())
        m_pSystemState->logger()->logMessage("<defaultusers> in <accesscontrol> is deprecated and ignored. Create users with the user management instead.", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Warning);

    auto userManagementNode = xmlNode.child("usermanagement");
    if (!userManagementNode.empty())
        loadUserManagementPolicy(userManagementNode);

    loadFirstRunSettings(xmlNode.child("firstrun"));

}

void CMCContext::loadFirstRunSettings(const pugi::xml_node& xmlNode)
{
    auto accessControl = m_pSystemState->accessControl();
    auto pFirstRunHandler = m_pSystemState->getFirstRunHandlerInstance();

    std::string sAdminRole = xmlNode.attribute("adminrole").as_string();
    bool bAdminRoleIsConfigured = !sAdminRole.empty();
    if (!bAdminRoleIsConfigured)
        sAdminRole = accessControl->findRoleWithAllPermissions();

    if (!sAdminRole.empty()) {
        auto pAdminRole = accessControl->findRole(sAdminRole, false);
        if (pAdminRole.get() == nullptr)
            throw ELibMCCustomException(LIBMC_ERROR_FIRSTRUNADMINROLEINVALID, "role not found: " + sAdminRole);
        if (pAdminRole->isDeprecated())
            throw ELibMCCustomException(LIBMC_ERROR_FIRSTRUNADMINROLEINVALID, "role is deprecated: " + sAdminRole);

        // Without the guard permission the first administrator could not create any other account.
        std::string sGuardPermission = accessControl->getUserManagementPolicy()->getGuardPermission();
        if ((!sGuardPermission.empty()) && (!pAdminRole->hasPermission(sGuardPermission))) {
            if (bAdminRoleIsConfigured)
                throw ELibMCCustomException(LIBMC_ERROR_FIRSTRUNADMINROLEINVALID, "role " + sAdminRole + " does not hold the user management permission " + sGuardPermission);

            m_pSystemState->logger()->logMessage("First-run: role " + sAdminRole + " does not hold the user management permission " + sGuardPermission + ". Set <firstrun adminrole=\"...\"/>.", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Warning);
            sAdminRole = "";
        }
    }

    pFirstRunHandler->setAdminRoleIdentifier(sAdminRole);

    if (!xmlNode.empty()) {
        pFirstRunHandler->setSetupCodeMode(AMC::CFirstRunHandler::stringToSetupCodeMode(xmlNode.attribute("setupcode").as_string()));
        pFirstRunHandler->setWelcomeTexts(xmlNode.attribute("welcometitle").as_string(), xmlNode.attribute("welcometext").as_string());

        for (auto nextStepNode : xmlNode.children("nextstep"))
            pFirstRunHandler->addNextStep(nextStepNode.attribute("text").as_string(), nextStepNode.attribute("page").as_string());
    }
}

void CMCContext::initializeFirstRun()
{
    auto pLoginHandler = m_pSystemState->getDataModelInstance()->CreateLoginHandler();
    bool bHasActiveUsers = pLoginHandler->GetActiveUsers()->Count() > 0;

    // Databases created by older versions contain the hard-coded account test/test.
    bool bDefaultTestUserPresent = false;
    if (pLoginHandler->UserExists("test")) {
        std::string sSalt;
        std::string sHashedPassword;
        pLoginHandler->GetUserDetails("test", sSalt, sHashedPassword);
        std::string sDefaultHash = AMCCommon::CUtils::calculateSHA256FromString(sSalt + "test");
        bDefaultTestUserPresent = AMCCommon::CUtils::normalizeSHA256String(sDefaultHash) == AMCCommon::CUtils::normalizeSHA256String(sHashedPassword);
    }

    if (bDefaultTestUserPresent)
        m_pSystemState->logger()->logMessage("The default account 'test' with password 'test' still exists. Delete it or change its password in the user management.", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Warning);

    m_pSystemState->getFirstRunHandlerInstance()->initialize(bHasActiveUsers);
}

void CMCContext::loadUserManagementPolicy(const pugi::xml_node& xmlNode)
{
    auto accessControl = m_pSystemState->accessControl();
    auto pPolicy = accessControl->getUserManagementPolicy();

    std::set<AMC::eUserManagementCapability> configuredCapabilities;
    for (auto capabilityNode : xmlNode.children("capability")) {
        auto capability = AMC::CUserManagementPolicy::stringToCapability(capabilityNode.attribute("name").as_string());
        if (configuredCapabilities.find(capability) != configuredCapabilities.end())
            throw ELibMCCustomException(LIBMC_ERROR_DUPLICATEUSERMANAGEMENTCAPABILITY, AMC::CUserManagementPolicy::capabilityToString(capability));
        configuredCapabilities.insert(capability);

        std::string sPermission = capabilityNode.attribute("permission").as_string();
        if (!sPermission.empty())
            accessControl->findPermission(sPermission, true);

        auto enabledAttrib = capabilityNode.attribute("enabled");
        bool bEnabled = enabledAttrib.empty() ? true : enabledAttrib.as_bool();

        pPolicy->setCapability(capability, bEnabled, sPermission);
    }

    std::string sGuardPermission = xmlNode.attribute("guardpermission").as_string();
    if (sGuardPermission.empty()) {
        auto assignRoleGrant = pPolicy->getCapability(AMC::eUserManagementCapability::AssignRole);
        if (assignRoleGrant.m_bEnabled)
            sGuardPermission = assignRoleGrant.m_sPermission;
    }
    if (!sGuardPermission.empty())
        accessControl->findPermission(sGuardPermission, true);
    pPolicy->setGuardPermission(sGuardPermission);

    auto minimumManagersAttrib = xmlNode.attribute("minimummanagers");
    if (!minimumManagersAttrib.empty())
        pPolicy->setMinimumManagers(minimumManagersAttrib.as_uint());

    auto assignableRolesNode = xmlNode.child("assignableroles");
    if (!assignableRolesNode.empty()) {
        std::set<std::string> assignableRoles;
        for (auto roleNode : assignableRolesNode.children("role")) {
            auto pRole = accessControl->findRole(roleNode.attribute("identifier").as_string(), true);
            assignableRoles.insert(pRole->getIdentifier());
        }
        if (!assignableRoles.empty())
            pPolicy->restrictAssignableRoles(assignableRoles);
    }

    auto passwordPolicyNode = xmlNode.child("passwordpolicy");
    if (!passwordPolicyNode.empty()) {
        // The client rejects anything shorter, so a smaller value would silently not apply.
        const uint32_t nAbsoluteMinimumCharacters = 5;
        uint32_t nMinCharacters = passwordPolicyNode.attribute("mincharacters").as_uint(pPolicy->getPasswordMinimumLength());
        if (nMinCharacters < nAbsoluteMinimumCharacters) {
            m_pSystemState->logger()->logMessage("<passwordpolicy mincharacters=\"" + std::to_string(nMinCharacters) + "\"> is below the minimum of " + std::to_string(nAbsoluteMinimumCharacters) + ", using " + std::to_string(nAbsoluteMinimumCharacters) + ".", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Warning);
            nMinCharacters = nAbsoluteMinimumCharacters;
        }

        pPolicy->setPasswordPolicy(nMinCharacters,
            passwordPolicyNode.attribute("enforcedigit").as_bool(false),
            passwordPolicyNode.attribute("enforceletter").as_bool(false));
    }

}


static double readScalarFunctionDeclarationNumber(const pugi::xml_attribute& attribute, const std::string& sContext)
{
    std::string sValue = attribute.as_string();
    try {
        return AMCCommon::CUtils::stringToDouble(sValue);
    }
    catch (...) {
        throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, sContext + ": " + attribute.name() + " is not a number: " + sValue);
    }
}

AMC::PScalarFunctionDefinition CMCContext::readScalarFunctionDefinition(const pugi::xml_node& parameterNode, const std::string& sContext)
{
    try {
        auto pDefinition = std::make_shared<AMC::CScalarFunctionDefinition>();

        auto xMinAttrib = parameterNode.attribute("xmin");
        auto xMaxAttrib = parameterNode.attribute("xmax");
        auto yMinAttrib = parameterNode.attribute("ymin");
        auto yMaxAttrib = parameterNode.attribute("ymax");

        pDefinition->setXLimits(!xMinAttrib.empty(), xMinAttrib.empty() ? 0.0 : readScalarFunctionDeclarationNumber(xMinAttrib, sContext),
            !xMaxAttrib.empty(), xMaxAttrib.empty() ? 0.0 : readScalarFunctionDeclarationNumber(xMaxAttrib, sContext));
        pDefinition->setYLimits(!yMinAttrib.empty(), yMinAttrib.empty() ? 0.0 : readScalarFunctionDeclarationNumber(yMinAttrib, sContext),
            !yMaxAttrib.empty(), yMaxAttrib.empty() ? 0.0 : readScalarFunctionDeclarationNumber(yMaxAttrib, sContext));

        auto toleranceAttrib = parameterNode.attribute("tolerance");
        double dTolerance = toleranceAttrib.empty() ? 0.0 : readScalarFunctionDeclarationNumber(toleranceAttrib, sContext);
        pDefinition->setMonotonicity(AMC::CScalarFunctionDefinition::stringToMonotonicity(parameterNode.attribute("monotonicity").as_string()), dTolerance);
        pDefinition->setInterpolation(AMC::CScalarFunctionDefinition::stringToInterpolation(parameterNode.attribute("interpolation").as_string()));
        pDefinition->setExtrapolation(AMC::CScalarFunctionDefinition::stringToExtrapolation(parameterNode.attribute("extrapolation").as_string()));
        pDefinition->setSpanXDomain(parameterNode.attribute("spanxdomain").as_bool(false));
        pDefinition->setFixedX(parameterNode.attribute("fixedx").as_bool(false));

        auto minPointsAttrib = parameterNode.attribute("minpoints");
        auto maxPointsAttrib = parameterNode.attribute("maxpoints");
        int64_t nMinPoints = minPointsAttrib.empty() ? AMC_SCALARFUNCTION_DEFAULTMINPOINTS : minPointsAttrib.as_llong(0);
        int64_t nMaxPoints = maxPointsAttrib.empty() ? AMC_SCALARFUNCTION_MAXPOINTS : maxPointsAttrib.as_llong(0);
        if ((nMinPoints < 1) || (nMinPoints > AMC_SCALARFUNCTION_MAXPOINTS) || (nMaxPoints < 1) || (nMaxPoints > AMC_SCALARFUNCTION_MAXPOINTS))
            throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, sContext + ": minpoints and maxpoints must be between 1 and " + std::to_string(AMC_SCALARFUNCTION_MAXPOINTS));
        pDefinition->setPointLimits((uint32_t)nMinPoints, (uint32_t)nMaxPoints);

        pDefinition->setCaptions(parameterNode.attribute("xcaption").as_string(), parameterNode.attribute("ycaption").as_string());
        pDefinition->setUnits(parameterNode.attribute("xunit").as_string(), parameterNode.attribute("yunit").as_string());

        std::vector<AMC::sScalarFunctionPoint> defaultPoints;
        for (pugi::xml_node pointNode : parameterNode.children("point")) {
            auto xAttrib = pointNode.attribute("x");
            auto yAttrib = pointNode.attribute("y");
            if (xAttrib.empty() || yAttrib.empty())
                throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, sContext + ": every point needs x and y");

            AMC::sScalarFunctionPoint point;
            point.m_dX = readScalarFunctionDeclarationNumber(xAttrib, sContext);
            point.m_dY = readScalarFunctionDeclarationNumber(yAttrib, sContext);
            defaultPoints.push_back(point);
        }

        if (defaultPoints.empty())
            throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, sContext + ": a scalar function parameter needs default point children");

        pDefinition->setDefaultPoints(defaultPoints);

        return pDefinition;
    }
    catch (ELibMCCustomException& E) {
        if (E.getErrorCode() == LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION)
            throw;
        throw ELibMCCustomException(LIBMC_ERROR_INVALIDSCALARFUNCTIONDEFINITION, sContext + ": " + E.what());
    }
}

AMC::PAssetDefinition CMCContext::readAssetDefinition(const pugi::xml_node& parameterNode, const std::string& sContext)
{
    auto assetClassAttrib = parameterNode.attribute("assetclass");
    if (assetClassAttrib.empty())
        throw ELibMCCustomException(LIBMC_ERROR_INVALIDASSETDEFINITION, sContext + ": missing assetclass");

    uint64_t nMaxSize = AMC_ASSET_DEFAULTMAXSIZE;
    auto maxSizeAttrib = parameterNode.attribute("maxsize");
    if (!maxSizeAttrib.empty()) {
        int64_t nValue = maxSizeAttrib.as_llong(0);
        if (nValue <= 0)
            throw ELibMCCustomException(LIBMC_ERROR_INVALIDASSETDEFINITION, sContext + ": invalid maxsize " + maxSizeAttrib.as_string());
        nMaxSize = (uint64_t)nValue;
    }

    std::string sDefaultResource = parameterNode.attribute("defaultresource").as_string();
    if (!sDefaultResource.empty() && !AMCCommon::CUtils::stringIsValidAlphanumericNameString(sDefaultResource))
        throw ELibMCCustomException(LIBMC_ERROR_INVALIDASSETDEFINITION, sContext + ": invalid defaultresource " + sDefaultResource);

    return std::make_shared<AMC::CAssetDefinition>(assetClassAttrib.as_string(), parameterNode.attribute("accept").as_string(), nMaxSize, sDefaultResource);
}

AMC::PUUIDListDefinition CMCContext::readUUIDListDefinition(const pugi::xml_node& parameterNode, const std::string& sContext)
{
    try {
        auto minItemsAttrib = parameterNode.attribute("minitems");
        auto maxItemsAttrib = parameterNode.attribute("maxitems");
        int64_t nMinItems = minItemsAttrib.empty() ? 0 : minItemsAttrib.as_llong(-1);
        int64_t nMaxItems = maxItemsAttrib.empty() ? AMC_UUIDLIST_DEFAULTMAXITEMS : maxItemsAttrib.as_llong(0);
        if ((nMinItems < 0) || (nMinItems > AMC_UUIDLIST_MAXITEMS) || (nMaxItems < 1) || (nMaxItems > AMC_UUIDLIST_MAXITEMS))
            throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLISTDEFINITION, sContext + ": minitems and maxitems must be between 0 and " + std::to_string(AMC_UUIDLIST_MAXITEMS));

        auto pDefinition = std::make_shared<AMC::CUUIDListDefinition>(parameterNode.attribute("ordered").as_bool(false), (uint32_t)nMinItems, (uint32_t)nMaxItems);
        for (pugi::xml_node itemNode : parameterNode.children("item"))
            pDefinition->addDefaultItem(itemNode.attribute("uuid").as_string());

        // Validates the default items against the declaration.
        pDefinition->getDefaultJSON();

        return pDefinition;
    }
    catch (ELibMCCustomException& E) {
        if (E.getErrorCode() == LIBMC_ERROR_INVALIDUUIDLISTDEFINITION)
            throw;
        throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLISTDEFINITION, sContext + ": " + E.what());
    }
}

AMC::PEnumDefinition CMCContext::readEnumDefinition(const pugi::xml_node& enumNode)
{
    std::string sName = enumNode.attribute("name").as_string();
    try {
        auto pDefinition = std::make_shared<AMC::CEnumDefinition>(sName, enumNode.attribute("description").as_string());

        for (pugi::xml_node optionNode : enumNode.children("option")) {
            if (!optionNode.attribute("code").empty())
                throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "options have no code attribute");

            pDefinition->addOption(optionNode.attribute("value").as_string(), optionNode.attribute("caption").as_string(),
                AMC::CEnumDefinition::stringToStatus(optionNode.attribute("status").as_string()),
                optionNode.attribute("replacedby").as_string(), optionNode.attribute("note").as_string());
        }

        pDefinition->finalize();
        return pDefinition;
    }
    catch (ELibMCCustomException& E) {
        throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "enum " + sName + ": " + E.what());
    }
}

void CMCContext::loadEnumerations(const pugi::xml_node& xmlNode)
{
    auto pStateMachineData = m_pSystemState->stateMachineData();
    for (pugi::xml_node enumNode : xmlNode.children("enum"))
        pStateMachineData->addEnumDefinition(readEnumDefinition(enumNode));
}

void CMCContext::checkEnumerationRegistry()
{
    auto pStateMachineData = m_pSystemState->stateMachineData();
    auto enumDefinitions = pStateMachineData->getEnumDefinitions();
    if (enumDefinitions.empty())
        return;

    auto pPersistencyHandler = m_pSystemState->getDataModelInstance()->CreatePersistencyHandler();

    std::string sRemovedOptions;
    for (auto pEnumDefinition : enumDefinitions) {
        std::string sKnownOptions = pPersistencyHandler->GetKnownEnumerationOptions(pEnumDefinition->getName());

        size_t nStart = 0;
        while (nStart < sKnownOptions.length()) {
            size_t nEnd = sKnownOptions.find(',', nStart);
            if (nEnd == std::string::npos)
                nEnd = sKnownOptions.length();

            std::string sOption = sKnownOptions.substr(nStart, nEnd - nStart);
            if (!sOption.empty() && !pEnumDefinition->hasOption(sOption)) {
                if (!sRemovedOptions.empty())
                    sRemovedOptions += ", ";
                sRemovedOptions += pEnumDefinition->getName() + "." + sOption;
            }

            nStart = nEnd + 1;
        }
    }

    if (!sRemovedOptions.empty())
        throw ELibMCCustomException(LIBMC_ERROR_ENUMOPTIONREMOVED, sRemovedOptions);

    uint64_t nTimeStamp = m_pSystemState->getAbsoluteTimeStamp();
    for (auto pEnumDefinition : enumDefinitions) {
        size_t nOptionCount = pEnumDefinition->getOptionCount();
        for (size_t nIndex = 0; nIndex < nOptionCount; nIndex++) {
            auto& option = pEnumDefinition->getOption(nIndex);
            pPersistencyHandler->RecordEnumerationOption(pEnumDefinition->getName(), option.m_sValue, AMC::CEnumDefinition::statusToString(option.m_Status), nTimeStamp);
        }
    }
}

void CMCContext::loadParameterGroup(const pugi::xml_node& xmlNode, AMC::PParameterGroup pGroup)
{
    LibMCAssertNotNull(pGroup.get());

    // Parameters without their own mapping are mapped to <configpath>/<parameter name> of the group schema.
    std::string sGroupConfigurationSchema = xmlNode.attribute("configschema").as_string();
    std::string sGroupConfigurationPath = xmlNode.attribute("configpath").as_string();
    if (sGroupConfigurationSchema.empty() != sGroupConfigurationPath.empty())
        throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAM, "configschema and configpath must be specified together for parameter group " + pGroup->getName());

    auto parameterNodes = xmlNode.children("parameter");
    for (pugi::xml_node parameterNode : parameterNodes) {
        auto nameAttrib = parameterNode.attribute("name");
        if (nameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERNAME, pGroup->getName ());
        auto descriptionAttrib = parameterNode.attribute("description");
        if (descriptionAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERDESCRIPTION, pGroup->getName () + "/" + nameAttrib.as_string ());
        auto typeAttrib = parameterNode.attribute("type");
        if (typeAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERTYPE, pGroup->getName() + "/" + nameAttrib.as_string());
        std::string sType = typeAttrib.as_string();
        bool bIsScalarFunction = (sType == "scalarfunction");
        bool bIsAsset = (sType == "asset");
        bool bIsEnum = (sType == "enum");
        bool bIsUUIDList = (sType == "uuidlist");

        auto defaultValueAttrib = parameterNode.attribute("default");
        if (defaultValueAttrib.empty() && !bIsScalarFunction && !bIsAsset && !bIsUUIDList)
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERDEFAULTVALUE, pGroup->getName() + "/" + nameAttrib.as_string());
        auto unitsAttrib = parameterNode.attribute("units");
        auto persistentAttrib = parameterNode.attribute("persistent");
        auto configurationSchemaAttrib = parameterNode.attribute("configschema");
        auto configurationPathAttrib = parameterNode.attribute("configpath");

        std::string sName = nameAttrib.as_string();
        std::string sPersistentUUID = persistentAttrib.as_string();
        std::string sConfigurationSchema = configurationSchemaAttrib.as_string();
        std::string sConfigurationPath = configurationPathAttrib.as_string();
        if (sConfigurationSchema.empty() && sConfigurationPath.empty() && !sGroupConfigurationSchema.empty()) {
            sConfigurationSchema = sGroupConfigurationSchema;
            sConfigurationPath = sGroupConfigurationPath + "/" + sName;
        }
       
        if (bIsScalarFunction) {
            pGroup->addNewScalarFunctionParameter(sName, descriptionAttrib.as_string(), readScalarFunctionDefinition(parameterNode, pGroup->getName() + "/" + sName));
        }
        else if (bIsAsset) {
            pGroup->addNewAssetParameter(sName, descriptionAttrib.as_string(), readAssetDefinition(parameterNode, pGroup->getName() + "/" + sName));
        }
        else if (bIsEnum) {
            std::string sEnumName = parameterNode.attribute("enum").as_string();
            if (sEnumName.empty())
                throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, pGroup->getName() + "/" + sName + ": missing enum attribute");

            try {
                auto pEnumDefinition = m_pSystemState->stateMachineData()->findEnumDefinition(sEnumName, true);
                pGroup->addNewEnumParameter(sName, descriptionAttrib.as_string(), pEnumDefinition, defaultValueAttrib.as_string());
            }
            catch (ELibMCCustomException& E) {
                throw ELibMCCustomException(E.getErrorCode(), pGroup->getName() + "/" + sName + ": " + E.what());
            }
        }
        else if (bIsUUIDList) {
            pGroup->addNewUUIDListParameter(sName, descriptionAttrib.as_string(), readUUIDListDefinition(parameterNode, pGroup->getName() + "/" + sName));
        }
        else {
            pGroup->addNewTypedParameter(sName, sType, descriptionAttrib.as_string(), defaultValueAttrib.as_string(), unitsAttrib.as_string());
        }
        if (!sPersistentUUID.empty())
            pGroup->setParameterPersistentUUID(sName, sPersistentUUID);

        if (sConfigurationSchema.empty() != sConfigurationPath.empty())
            throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAM, "configschema and configpath must be specified together for " + pGroup->getName() + "/" + sName);
        if (!sConfigurationSchema.empty()) {
            if ((sConfigurationPath.front() == '/') || (sConfigurationPath.back() == '/') || (sConfigurationPath.find("//") != std::string::npos))
                throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAM, "invalid configpath for " + pGroup->getName() + "/" + sName + ": " + sConfigurationPath);
            pGroup->setParameterConfigurationMapping(sName, sConfigurationSchema, sConfigurationPath);
        }
    }

}

void CMCContext::loadParameterGroupDerives(const pugi::xml_node& xmlNode, AMC::PParameterGroup pGroup, const std::string& sStateMachineInstance)
{
    LibMCAssertNotNull(pGroup.get ());

    auto parameterNodes = xmlNode.children("derivedparameter");
    for (pugi::xml_node parameterNode : parameterNodes) {
        auto nameAttrib = parameterNode.attribute("name");
        if (nameAttrib.empty())
            throw ELibMCCustomException(LIBMC_ERROR_MISSINGPARAMETERNAME, pGroup->getName ());

        AMC::PParameterHandler pParameterHandler;

        auto sourceStateMachineAttrib = parameterNode.attribute("statemachine");
        if (sourceStateMachineAttrib.empty()) {
            pParameterHandler = m_pSystemState->stateMachineData()->getParameterHandler(sStateMachineInstance);
        }
        else {
            pParameterHandler = m_pSystemState->stateMachineData()->getParameterHandler(sourceStateMachineAttrib.as_string());
        }


        std::string sSourceGroupName;
        auto groupAttrib = parameterNode.attribute("group");
        if (!groupAttrib.empty()) {
            sSourceGroupName = groupAttrib.as_string();
        }
        else {
            sSourceGroupName = pGroup->getName();
        }
   

        AMC::PParameterGroup pSourceGroup = pParameterHandler->findGroup (sSourceGroupName, true);

        std::string sSourceParameterName;
        auto sourceParameterAttrib = parameterNode.attribute("parameter");
        if (!sourceParameterAttrib.empty()) {
            sSourceParameterName = sourceParameterAttrib.as_string();
        }
        else {
            sSourceParameterName = nameAttrib.as_string();
        }

        pGroup->addNewDerivedParameter (nameAttrib.as_string(), pSourceGroup, sSourceParameterName);
    }

}



AMC::PStateMachineInstance CMCContext::findMachineInstance(std::string sName, bool bFailIfNotExisting)
{
    auto iter = m_Instances.find(sName);
    if (iter == m_Instances.end()) {
        if (bFailIfNotExisting)
            throw ELibMCCustomException(LIBMC_ERROR_MACHINEINSTANCENOTFOUND, sName);

        return nullptr;
    }

    return iter->second;
}


LibMCPlugin::PWrapper CMCContext::loadPlugin(std::string sPluginName)
{

    m_pSystemState->logger()->logMessage("loading plugin: " + sPluginName, LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);

    auto iPluginIter = m_Plugins.find(sPluginName);

    if (iPluginIter == m_Plugins.end()) {
        
        LibMCPlugin::PWrapper pPlugin;

        try {
            pPlugin = LibMCPlugin::CWrapper::loadLibrary(sPluginName);
            pPlugin->InjectComponent("LibMCEnv", (void*) LibMCEnv::Impl::LibMCEnv_GetProcAddress);

        } catch (std::exception& E) {
            throw ELibMCInterfaceException (LIBMC_ERROR_COULDNOTLOADPLUGIN, E.what ());
        }

        m_Plugins.insert(std::make_pair (sPluginName, pPlugin));

        return pPlugin;

    }
    else {
        return iPluginIter->second ;
    }

}


void CMCContext::executeSystemThread()
{
    auto pLogger = m_pSystemState->getLoggerInstance();

    try {

        while (!systemThreadShallTerminate()) {


            auto pSignalHandler = m_pSystemState->getStateSignalHandlerInstance();
            pSignalHandler->checkForReactionTimeouts(m_pSystemState->globalChrono()->getElapsedMicroseconds());
            pSignalHandler->autoArchiveMessages(m_pSystemState->globalChrono()->getElapsedMicroseconds());            
            pSignalHandler->writeMessagesToArchive(nullptr);
            
			auto pTelemetryHandler = m_pSystemState->getTelemetryHandlerInstance();
            pTelemetryHandler->archiveOldChunksToDB();

            m_pSystemState->updateMemoryUsageParameters();            



        }
    }
    catch (std::exception & E)
    {
        try {
            std::string sErrorMessage(E.what());
            pLogger->logMessage("Fatal system thread error: " + sErrorMessage, "system", AMC::eLogLevel::FatalError);
        } 
        catch (...) {
        }
    }
    catch (...)
    {
        try {
            pLogger->logMessage("Untyped fatal system thread error", "system", AMC::eLogLevel::FatalError);
        }
        catch (...) {
        }
    }


}


void CMCContext::startSystemThread()
{

    if (systemThreadIsRunning())
        throw ELibMCCustomException(LIBMC_ERROR_THREADISRUNNING, "system");

    // Initialise signals
    m_SystemTerminateSignal = std::promise<void>();
    m_SystemTerminateFuture = m_SystemTerminateSignal.get_future();

    // Start Thread
    try {
        m_SystemThread = std::thread(&CMCContext::executeSystemThread, this);
    }
    catch (...) {
        m_SystemTerminateFuture = std::future<void>();
        throw;
    }

}

bool CMCContext::systemThreadIsRunning()
{
    return m_SystemTerminateFuture.valid();
}

bool CMCContext::systemThreadShallTerminate()
{
    if (m_SystemTerminateFuture.wait_for(std::chrono::milliseconds(LIBMC_SYSTEMTHREAD_INTERVAL_MILLISECONDS)) == std::future_status::timeout)
        return false;

    return true;
}

void CMCContext::terminateSystemThread()
{
    if (!systemThreadIsRunning())
        throw ELibMCCustomException(LIBMC_ERROR_THREADISNOTRUNNING, "system");

    // Set termination flag
    m_SystemTerminateSignal.set_value();

    // Wait for thread to finish
    m_SystemThread.join();

    // Clean up signals
    m_SystemTerminateFuture = std::future<void>();
    try {
        m_pSystemState->logger()->logMessage("system thread terminated", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
    }
    catch (...) {
        // Shutdown can run from the destructor or while propagating a startup error.
    }
}

void CMCContext::StartAllThreads()
{

    m_pSystemState->logger()->logMessage("starting system thread...", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
    startSystemThread();

    size_t started = 0;
    try {
        m_pSystemState->logger()->logMessage("starting threads...", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);
        for (auto& instance : m_InstanceList) {
            instance->startThread();
            ++started;
        }
    }
    catch (...) {
        // Only unwind workers started here. An individually started instance belongs to the caller.
        while (started > 0)
            m_InstanceList[--started]->terminateThread();
        terminateSystemThread();
        throw;
    }
}

void CMCContext::TerminateAllThreads()
{
	auto pLogger = m_pSystemState->getLoggerInstance();
    for (auto& instance : m_InstanceList) {
        if (!instance->threadIsRunning())
            continue;
		std::string sInstanceName = instance->getName();
        try {
            instance->terminateThread();
        } catch (std::exception & E) {
            pLogger->logMessage(std::string("could not terminate thread of instance '") + sInstanceName + "': " + E.what(), LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Warning);
		}
        catch (...) {
            pLogger->logMessage(std::string("could not terminate thread of instance '") + sInstanceName + "': unknown error", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Warning);
		}
    }
        

    try {
        if (systemThreadIsRunning())
            terminateSystemThread();
    }
    catch (std::exception & E) {
		pLogger->logMessage(std::string("could not terminate system thread: ") + E.what(), LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Warning);
    }
    catch (...) {
		pLogger->logMessage("could not terminate system thread: unknown error", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Warning);
    }


}


void CMCContext::StartInstanceThread(const std::string& sInstanceName)
{
    if (sInstanceName.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDSTATEMACHINENAME);

    m_pSystemState->logger()->logMessage("starting thread " + sInstanceName + "...", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);

    auto pInstance = findMachineInstance(sInstanceName, true);
    pInstance->startThread();

}

void CMCContext::TerminateInstanceThread(const std::string& sInstanceName) 
{
    if (sInstanceName.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDSTATEMACHINENAME);

    m_pSystemState->logger()->logMessage("terminating thread " + sInstanceName + "...", LOG_SUBSYSTEM_SYSTEM, AMC::eLogLevel::Message);

    auto pInstance = findMachineInstance(sInstanceName, true);
    pInstance->terminateThread();
}

bool CMCContext::InstanceStateIsSuccessful(const std::string& sInstanceName)
{
    if (sInstanceName.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDSTATEMACHINENAME);

    auto pInstance = findMachineInstance(sInstanceName, true);
    return pInstance->currentStateIsSuccessState();
}

bool CMCContext::InstanceStateHasFailed(const std::string& sInstanceName)
{
    if (sInstanceName.empty())
        throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDSTATEMACHINENAME);

    auto pInstance = findMachineInstance(sInstanceName, true);
    return pInstance->currentStateIsFailureState();
}


void CMCContext::Log(const std::string& sMessage, const LibMC::eLogSubSystem eSubsystem, const LibMC::eLogLevel eLogLevel)
{
    std::string sSubSystem;

    switch (eSubsystem) {
    case LibMC::eLogSubSystem::Network: sSubSystem = LOG_SUBSYSTEM_NETWORK; break;
    case LibMC::eLogSubSystem::System: sSubSystem = LOG_SUBSYSTEM_SYSTEM; break;
    case LibMC::eLogSubSystem::Testing: sSubSystem = LOG_SUBSYSTEM_TESTING; break;
    default:
        sSubSystem = LOG_SUBSYSTEM_UNKNOWN;
    }

    // LibMCData has no separate severity for user acknowledgements.
    AMC::eLogLevel level;
    switch (eLogLevel) {
    case LibMC::eLogLevel::FatalError: level = AMC::eLogLevel::FatalError; break;
    case LibMC::eLogLevel::CriticalError: level = AMC::eLogLevel::CriticalError; break;
    case LibMC::eLogLevel::Warning: level = AMC::eLogLevel::Warning; break;
    case LibMC::eLogLevel::UserAcknowledge:
    case LibMC::eLogLevel::Message: level = AMC::eLogLevel::Message; break;
    case LibMC::eLogLevel::Info: level = AMC::eLogLevel::Info; break;
    case LibMC::eLogLevel::Debug: level = AMC::eLogLevel::Debug; break;
    default: level = AMC::eLogLevel::Unknown;
    }
    m_pSystemState->logger()->logMessage (sMessage, sSubSystem, level);
}

IAPIRequestHandler* CMCContext::CreateAPIRequestHandler(const std::string& sURI, const std::string& sRequestMethod, const std::string& sAuthorization)
{

    auto pSessionHandler = m_pAPI->getSessionHandler();
    auto requestType = m_pAPI->getRequestTypeFromString(sRequestMethod);
  
    PAPIAuth pAuth;
    if (sAuthorization.empty()) {

        bool bNeedsToBeAuthorized = true;
        bool bCreateNewSession = false;
        m_pAPI->checkAuthorizationMode(sURI, requestType, bNeedsToBeAuthorized, bCreateNewSession);

        if (bNeedsToBeAuthorized)
            throw ELibMCNoContextException(LIBMC_ERROR_INVALIDAUTHORIZATION);

        if (bCreateNewSession) {
            auto pFrontendDefinition = m_pSystemState->uiHandler()->getFrontendDefinition();

            pAuth = pSessionHandler->createNewAuthenticationSession(pFrontendDefinition);
            LibMCAssertNotNull(pAuth);

			auto pLegacyParameterHandler = pAuth->getLegacyParameterHandler(true);
            if (pLegacyParameterHandler != nullptr)
                m_pSystemState->uiHandler()->populateClientVariables (pLegacyParameterHandler);
        }
        else
            pAuth = pSessionHandler->createEmptyAuthenticationSession();

    }
    else {

        if (sAuthorization.length () < 7)
            throw ELibMCNoContextException(LIBMC_ERROR_INVALIDAUTHORIZATION);
        if (sAuthorization.substr (0, 7) != "Bearer ")
            throw ELibMCNoContextException(LIBMC_ERROR_INVALIDAUTHORIZATION);

        auto sAuthJSONString = AMCCommon::CUtils::decodeBase64ToASCIIString(sAuthorization.substr (7), AMCCommon::eBase64Type::URL);


        pAuth = pSessionHandler->createAuthentication(sAuthJSONString, m_pSystemState->getGlobalChronoInstance ());
    }

     

    return new CAPIRequestHandler(m_pAPI, sURI, requestType, pAuth, m_pSystemState->getLoggerInstance ());

}

IStreamConnection* CMCContext::CreateStreamConnection(const std::string& sStreamUUID)
{
    std::string sNormalizedStreamUUID = AMCCommon::CUtils::normalizeUUIDString(sStreamUUID);

    // Look up the stream in the registry
    AMC::PStreamInstance pStream;
    std::string sClientID;
    auto pRegistry = m_pSystemState->getStreamRegistryInstance();
    if (pRegistry.get() != nullptr) {
        pStream = pRegistry->findStream(sNormalizedStreamUUID);

        // JSON event streams carry session data and are only reachable through a stream ticket.
        if ((pStream.get() != nullptr) && (pStream->getStreamType() == AMC::eStreamType::JSONEventStream))
            pStream = nullptr;

        if (pStream.get() == nullptr)
            pStream = pRegistry->redeemStreamTicket(sNormalizedStreamUUID, m_pSystemState->globalChrono()->getUTCTimeStampInMicrosecondsSince1970(), sClientID);
    }

    return new CStreamConnection(sNormalizedStreamUUID, pStream, sClientID);
}
