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


#ifndef __LIBMC_MCCONTEXT
#define __LIBMC_MCCONTEXT

#include "libmc_interfaces.hpp"
#include "amc_statemachineinstance.hpp"
#include "amc_logger_multi.hpp"
#include "amc_logger.hpp"

#include "amc_statesignalhandler.hpp"
#include "amc_resourcepackage.hpp"

#include "API/amc_api_handler_root.hpp"
#include "API/amc_api_handler_apidocs.hpp"
#include "API/amc_api.hpp"

// Parent classes
#include "libmc_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

#include <map>  
#include <memory>
#include <vector> 

#include "amc_driverhandler.hpp"
#include "amc_scalarfunction.hpp"
#include "amc_assetdefinition.hpp"

#include "pugixml.hpp"
#include "libmcplugin_dynamic.hpp"

// Include custom headers here.


namespace AMCUnitTest { struct CMachineContextFixture; }

namespace LibMC {
namespace Impl {


#define MAXSTATEMACHINEINSTANCECOUNT (1024 * 1024)

/*************************************************************************************************************************
 Class declaration of CMCContext 
**************************************************************************************************************************/

class CMCContext : public virtual IMCContext, public virtual CBase {
private:
	// Exercise the configured router with a test identity without exposing it through the SDK.
	friend struct AMCUnitTest::CMachineContextFixture;

	bool m_bIsTestingEnvironment;

	std::map <std::string, AMC::PStateMachineInstance> m_Instances;
	std::vector <AMC::PStateMachineInstance> m_InstanceList;

	std::map <std::string, LibMCPlugin::PWrapper> m_Plugins;

	LibMCPlugin::PWrapper loadPlugin (std::string sPluginName);
	LibMCEnv::PWrapper m_pEnvironmentWrapper;

	// All Global Handler objects of the system
 	AMC::PSystemState m_pSystemState;
	AMC::PStateJournal m_pStateJournal;

	// API Objects
	AMC::PAPI m_pAPI;
	AMC::PAPIHandler_Root m_pClientDistHandler;
	AMC::PAPIHandler_APIDocs m_pAPIDocumentationHandler;

	AMC::PResourcePackage m_pCoreResourcePackage;

	// System thread (executes repetitive maintenance tasks)
	std::thread m_SystemThread;
	std::promise<void> m_SystemTerminateSignal;
	std::future<void> m_SystemTerminateFuture;

	void startSystemThread();
	void terminateSystemThread();
	void executeSystemThread();
	bool systemThreadIsRunning();
	bool systemThreadShallTerminate();


	void loadParameterGroup (const pugi::xml_node& xmlNode, AMC::PParameterGroup pGroup);
	static AMC::PScalarFunctionDefinition readScalarFunctionDefinition(const pugi::xml_node& parameterNode, const std::string& sContext);
	static AMC::PAssetDefinition readAssetDefinition(const pugi::xml_node& parameterNode, const std::string& sContext);
	static AMC::PUUIDListDefinition readUUIDListDefinition(const pugi::xml_node& parameterNode, const std::string& sContext);
	static AMC::PEnumDefinition readEnumDefinition(const pugi::xml_node& enumNode);
	void loadEnumerations(const pugi::xml_node& xmlNode);
	// Fails if an option that this machine has seen before was removed from config.xml.
	void checkEnumerationRegistry();
	void loadParameterGroupDerives (const pugi::xml_node& xmlNode, AMC::PParameterGroup pGroup, const std::string & sStateMachineInstance);
	void loadDriverParameterGroup (const pugi::xml_node& xmlNode, AMC::PParameterGroup pGroup);
	void loadAccessControl(const pugi::xml_node& xmlNode);
	void loadUserManagementPolicy(const pugi::xml_node& xmlNode);
	void loadFirstRunSettings(const pugi::xml_node& xmlNode);
	void initializeFirstRun();
	void loadAlertDefinitions(const pugi::xml_node& xmlNode);

	void readSignalParameters(const std::string& sSignalName, const pugi::xml_node& xmlNode, std::vector<AMC::CStateSignalParameter>& Parameters, std::vector<AMC::CStateSignalParameter>& Results, uint32_t& nSignalReactionTimeOut, uint32_t & nAutomaticArchiveTimeInMS, uint32_t& nSignalQueueSize);


protected:


public:

	CMCContext(LibMCData::PDataModel pDataModel);

	virtual ~CMCContext();

	void ParseConfiguration(const std::string & sXMLString) override;

	void SetParameterOverride(const std::string& sParameterPath, const std::string& sParameterValue) override;

	void RegisterLibraryPath(const std::string& sLibraryName, const std::string& sLibraryPath, const std::string& sLibraryResource) override;

	void SetTempBasePath(const std::string& sTempBasePath) override;

	void SetFirstRunSetupCode(const std::string& sSetupCode) override;

	void StartAllThreads() override;	

	void TerminateAllThreads() override;

	void Log(const std::string& sMessage, const LibMC::eLogSubSystem eSubsystem, const LibMC::eLogLevel eLogLevel) override;

	void LoadClientPackage(const std::string& sResourcePath) override;

	void LoadAPIDocumentation(const std::string& sResourcePath) override;

	IAPIRequestHandler* CreateAPIRequestHandler(const std::string& sURI, const std::string& sRequestMethod, const std::string& sAuthorization) override;

	IStreamConnection* CreateStreamConnection(const std::string& sStreamUUID) override;

	void StartInstanceThread(const std::string& sInstanceName) override;

	void TerminateInstanceThread(const std::string& sInstanceName) override;

	bool InstanceStateIsSuccessful(const std::string& sInstanceName) override;

	bool InstanceStateHasFailed(const std::string& sInstanceName) override;

	AMC::PStateMachineInstance addMachineInstance (const pugi::xml_node & xmlNode);
	AMC::PStateMachineInstance findMachineInstance (std::string sName, bool bFailIfNotExisting);	

	void addDriver(const pugi::xml_node& xmlNode);

	


};

} // namespace Impl
} // namespace LibMC

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMC_MCCONTEXT
