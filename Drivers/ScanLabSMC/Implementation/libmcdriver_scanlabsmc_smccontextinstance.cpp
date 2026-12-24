/*++

Copyright (C) 2023 Autodesk Inc.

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


Abstract: This is a stub class definition of CSMCContext

*/

#include "libmcdriver_scanlabsmc_smccontextinstance.hpp"
#include "libmcdriver_scanlabsmc_smcconfiguration.hpp"
#include "libmcdriver_scanlabsmc_interfaceexception.hpp"
#include "libmcdriver_scanlabsmc_smcjob.hpp"

// Include custom headers here.
class CSMC_DLLDirectoryCache {
private:
#ifdef _WIN32
	std::wstring m_sCachedDLLDirectoryW;
	std::wstring m_sCachedCurrentDirectoryW;
#endif // _WIN32

public:
	CSMC_DLLDirectoryCache();
	virtual ~CSMC_DLLDirectoryCache();

};

typedef std::shared_ptr<CSMC_DLLDirectoryCache> PSMC_DLLDirectoryCache;


CSMC_DLLDirectoryCache::CSMC_DLLDirectoryCache()
{
#ifdef _WIN32
	std::vector<wchar_t> buffer;
	buffer.resize(MAX_PATH + 1);
	GetDllDirectoryW(MAX_PATH, buffer.data());

	buffer.at(MAX_PATH) = 0;
	m_sCachedDLLDirectoryW = std::wstring(buffer.data());

	GetCurrentDirectoryW(MAX_PATH, buffer.data());
	buffer.at(MAX_PATH) = 0;
	m_sCachedCurrentDirectoryW = std::wstring(buffer.data());
#endif // _WIN32
}

CSMC_DLLDirectoryCache::~CSMC_DLLDirectoryCache()
{
#ifdef _WIN32
	if (!m_sCachedDLLDirectoryW.empty()) {
		SetDllDirectoryW(m_sCachedDLLDirectoryW.c_str());
	}
	if (!m_sCachedCurrentDirectoryW.empty()) {
		SetCurrentDirectoryW(m_sCachedCurrentDirectoryW.c_str());
	}
#endif // _WIN32
}

using namespace LibMCDriver_ScanLabSMC::Impl;

/*************************************************************************************************************************
 Class definition of CSMCContext 
**************************************************************************************************************************/

CSMCContextInstance::CSMCContextInstance(const std::string& sContextName, ISMCConfiguration* pSMCConfiguration, PScanLabSMCSDK pSDK, LibMCEnv::PDriverEnvironment pDriverEnvironment, const std::string& sRTCDLLDirectory)
	: m_pSDK (pSDK), 
	m_pDriverEnvironment (pDriverEnvironment), 
	m_sContextName (sContextName), 
	m_nSerialNumber (0),
	m_bSendToHardware (false),
	m_bSimulationFileOutputEnabled (true),
	m_LaserPowerPolicy (eLaserPowerPolicy::Clamp)
{
	if (pSDK.get() == nullptr)
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);
	if (pDriverEnvironment.get() == nullptr)
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);
	if (sContextName.empty ())
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDCONTEXTNAME);
	if (pSMCConfiguration == nullptr)
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_EMPTYCONFIGURATIONXML);

	auto pCastedConfiguration = dynamic_cast<CSMCConfiguration*> (pSMCConfiguration);
	if (pCastedConfiguration == nullptr)
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDCAST);

	m_nSerialNumber = pSMCConfiguration->GetSerialNumber();

	m_sSimulationSubDirectory = pSMCConfiguration->GetSimulationSubDirectory();

	m_pWorkingDirectory = m_pDriverEnvironment->CreateWorkingDirectory ();

	m_sIPAddress = pSMCConfiguration->GetIPAddress();

	m_bSendToHardware = pSMCConfiguration->GetSendToHardware();
	m_bSimulationFileOutputEnabled = pSMCConfiguration->GetSimulationFileOutputEnabled();

	eSMCConfigVersion configVersion = eSMCConfigVersion::Unknown;
	auto versionInfo = m_pSDK->slsc_cfg_get_scanmotioncontrol_version();
	std::string sVersionString = std::to_string(versionInfo.m_nMajor) + "." + std::to_string(versionInfo.m_nMinor) + "." + std::to_string(versionInfo.m_nRevision);

	if (versionInfo.m_nMajor == 0) {
		switch (versionInfo.m_nMinor) {
		case 8: configVersion = eSMCConfigVersion::Version_0_8; break;
		case 9: configVersion = eSMCConfigVersion::Version_0_9; break;
		default:
			throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_UNKNOWNSMCMINORVERSION, "unknown smc minor version: " + sVersionString);
		}
	}
	else if (versionInfo.m_nMajor == 1) {
		switch (versionInfo.m_nMinor) {
		case 0: configVersion = eSMCConfigVersion::Version_1_0; break;
		case 1: configVersion = eSMCConfigVersion::Version_1_1; break;
		default:
			throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_UNKNOWNSMCMINORVERSION, "unknown smc minor version: " + sVersionString);
		}
	}
	else {
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_UNKNOWNSMCMAJORVERSION, "unknown smc major version: " + sVersionString);
	}

	std::vector<uint8_t> & correctionFileBuffer = pCastedConfiguration->getCorrectionFileData();
	
	m_pDriverEnvironment->LogMessage("RTC Correction file data loaded, size: " + std::to_string(correctionFileBuffer.size()));

	if (correctionFileBuffer.empty ())
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_EMPTYRTCCORRECTIONFILE);

	m_pCorrectionFileInUse = m_pWorkingDirectory->StoreCustomDataInTempFile("ct5", correctionFileBuffer);

	m_pDriverEnvironment->LogMessage("RTC Correction file name " + m_pCorrectionFileInUse->GetAbsoluteFileName ());

	std::string sConfigurationXML = pCastedConfiguration->buildConfigurationXML(m_pWorkingDirectory.get (), configVersion, m_sIPAddress, m_pCorrectionFileInUse);

	std::vector<uint8_t> Buffer (sConfigurationXML.begin (), sConfigurationXML.end ());

	auto pConfigurationFile = m_pWorkingDirectory->StoreCustomDataInTempFile("xml", Buffer);
	std::string sConfigurationFilePath = pConfigurationFile->GetAbsoluteFileName ();
	
	auto pDLLDirectoryCache = std::make_shared<CSMC_DLLDirectoryCache>();

#ifdef _WIN32
	std::string sDLLDirectoryUTF8 = sRTCDLLDirectory;

	int nPathLength = (int)sDLLDirectoryUTF8.length();
	int nPathBufferSize = nPathLength * 2 + 2;
	std::vector<wchar_t> wsDLLPath(nPathBufferSize);
	int nPathResult = MultiByteToWideChar(CP_UTF8, 0, sDLLDirectoryUTF8.c_str(), nPathLength, &wsDLLPath[0], nPathBufferSize);
	if (nPathResult == 0)
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_COULDNOTLOADLIBRARY);
	SetDllDirectoryW(wsDLLPath.data());
	SetCurrentDirectoryW(wsDLLPath.data());
#endif


	slscHandle newHandle = 0;
	m_pSDK->checkError(newHandle, m_pSDK->slsc_cfg_initialize_from_file(&newHandle, sConfigurationFilePath.c_str()));

	m_pContextHandle = std::make_shared<CSMCContextHandle>(m_pSDK, newHandle, configVersion);

	pConfigurationFile = nullptr;

}

CSMCContextInstance::~CSMCContextInstance()
{
	m_pContextHandle = nullptr;
	m_pSDK = nullptr;
	m_pCorrectionFileInUse = nullptr;

	m_pWorkingDirectory = nullptr;

}


void CSMCContextInstance::SetToSimulationMode()
{
}

bool CSMCContextInstance::IsSimulationMode()
{
	return false;
}


void CSMCContextInstance::ReinitializeInstance()
{
}

std::string CSMCContextInstance::GetIPAddress()
{
	return m_sIPAddress;
}

LibMCDriver_ScanLabSMC_uint32 CSMCContextInstance::GetSerialNumber()
{
	return m_nSerialNumber;
}

LibMCDriver_ScanLabSMC_uint32 CSMCContextInstance::GetLaserIndex()
{
	return 1;
}

std::string CSMCContextInstance::GetSimulationSubDirectory()
{
	return m_sSimulationSubDirectory;
}


void CSMCContextInstance::SetLaserPowerPolicy(const LibMCDriver_ScanLabSMC::eLaserPowerPolicy ePolicy)
{
	switch (ePolicy) {
	case eLaserPowerPolicy::Strict:
	case eLaserPowerPolicy::Clamp:
		break;
	default:
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDLASERPOWERPOLICY, "invalid laser power policy: " + std::to_string((int)ePolicy));
	}

	m_LaserPowerPolicy = ePolicy;
}

LibMCDriver_ScanLabSMC::eLaserPowerPolicy CSMCContextInstance::GetLaserPowerPolicy()
{
	return m_LaserPowerPolicy;
}

PSMCJobInstance CSMCContextInstance::BeginJob(const double dStartPositionX, const double dStartPositionY, const double dMaxPowerInWatts)
{
	return std::make_shared<CSMCJobInstance> (m_pContextHandle, m_pDriverEnvironment, dStartPositionX, dStartPositionY, m_pWorkingDirectory, m_sSimulationSubDirectory, m_bSendToHardware, m_bSimulationFileOutputEnabled, dMaxPowerInWatts, m_LaserPowerPolicy);
}

PSMCJobInstance CSMCContextInstance::GetUnfinishedJob()
{
	throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_NOTIMPLEMENTED);
}



