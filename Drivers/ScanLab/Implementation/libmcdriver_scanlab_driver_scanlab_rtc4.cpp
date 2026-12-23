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

#include "libmcdriver_scanlab_driver_scanlab_rtc4.hpp"
#include "libmcdriver_scanlab_interfaceexception.hpp"

// Include custom headers here.

using namespace LibMCDriver_ScanLab::Impl;

#define RTC4DRIVER_DLLFILENAME "RTC4DLLx64.dll"
#define RTC4DRIVER_PROGRAMFILENAME "RTC4Program.hex"
#define RTC4DRIVER_JOURNALFILENAME "journal.txt"

/*************************************************************************************************************************
 Class definition of CDriver_ScanLab_RTC4 
**************************************************************************************************************************/

CDriver_ScanLab_RTC4::CDriver_ScanLab_RTC4(const std::string& sName, const std::string& sType, LibMCEnv::PDriverEnvironment pDriverEnvironment)
	: m_sName(sName), m_sType(sType), m_pDriverEnvironment(pDriverEnvironment),
	m_bSimulationMode(false), m_bEnableJournaling(false),
	m_nAttributeFilterValue(0), m_nQueueTimeoutInMS(RTC4CONTEXT_DEFAULT_QUEUETIMEOUTINMS)
{
	if (pDriverEnvironment.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
}

CDriver_ScanLab_RTC4::~CDriver_ScanLab_RTC4()
{
	m_pContext = nullptr;
	m_pSDK = nullptr;
}

void CDriver_ScanLab_RTC4::Configure(const std::string& sConfigurationString)
{
	m_pDriverEnvironment->RegisterIntegerParameter("serialnumber", "Serial Number", 0);
	m_pDriverEnvironment->RegisterIntegerParameter("board_number", "Board Number", 0);
	m_pDriverEnvironment->RegisterIntegerParameter("laser_index", "Laser Index", 0);
	m_pDriverEnvironment->RegisterIntegerParameter("dll_version", "Scanlab DLL Version", 0);
	m_pDriverEnvironment->RegisterIntegerParameter("hex_version", "Scanlab HEX Version", 0);
	m_pDriverEnvironment->RegisterIntegerParameter("rtc_version", "Scanlab RTC Version", 0);
	m_pDriverEnvironment->RegisterBoolParameter("has_3d_option", "3D Option", false);
	m_pDriverEnvironment->RegisterBoolParameter("position_x_ok", "Scan Position X is ok", false);
	m_pDriverEnvironment->RegisterBoolParameter("position_y_ok", "Scan Position Y is ok", false);
	m_pDriverEnvironment->RegisterBoolParameter("temperature_ok", "Scan Head Temperature is ok", false);
	m_pDriverEnvironment->RegisterBoolParameter("power_ok", "Scan Head Power is ok", false);
	m_pDriverEnvironment->RegisterIntegerParameter("position_x", "Laser Position X", 0);
	m_pDriverEnvironment->RegisterIntegerParameter("position_y", "Laser Position Y", 0);
	m_pDriverEnvironment->RegisterIntegerParameter("list_position", "current List Position", 0);
	m_pDriverEnvironment->RegisterIntegerParameter("list_space", "free List Space", 0);
	m_pDriverEnvironment->RegisterBoolParameter("card_busy", "Card is busy", false);
}

std::string CDriver_ScanLab_RTC4::GetName()
{
	return m_sName;
}

std::string CDriver_ScanLab_RTC4::GetType()
{
	return m_sType;
}

void CDriver_ScanLab_RTC4::QueryParameters()
{
	QueryParametersEx(m_pDriverEnvironment->CreateStatusUpdateSession());
}

void CDriver_ScanLab_RTC4::QueryParametersEx(LibMCEnv::PDriverStatusUpdateSession pDriverUpdateInstance)
{
	updateBoardStatus(pDriverUpdateInstance);
}

void CDriver_ScanLab_RTC4::updateBoardStatus(LibMCEnv::PDriverStatusUpdateSession pDriverUpdateInstance)
{
	if (pDriverUpdateInstance.get() == nullptr)
		return;

	auto pContext = m_pContext.get();
	if (pContext == nullptr)
		return;

	auto status = pContext->queryBoardStatus();
	pDriverUpdateInstance->SetBoolParameter("card_busy", status.m_bBusy);
	pDriverUpdateInstance->SetIntegerParameter("list_position", status.m_nListPosition);

	if (!status.m_bHasIdleStatus)
		return;

	pDriverUpdateInstance->SetBoolParameter("position_x_ok", status.m_bPositionXOK);
	pDriverUpdateInstance->SetBoolParameter("position_y_ok", status.m_bPositionYOK);
	pDriverUpdateInstance->SetBoolParameter("temperature_ok", status.m_bTemperatureOK);
	pDriverUpdateInstance->SetBoolParameter("power_ok", status.m_bPowerOK);
	pDriverUpdateInstance->SetIntegerParameter("position_x", status.m_nPositionX);
	pDriverUpdateInstance->SetIntegerParameter("position_y", status.m_nPositionY);
	pDriverUpdateInstance->SetIntegerParameter("list_space", status.m_nListSpace);
}

void CDriver_ScanLab_RTC4::SetToSimulationMode()
{
	if (m_pContext.get() != nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_CARDALREADYINITIALIZED);

	m_bSimulationMode = true;
}

bool CDriver_ScanLab_RTC4::IsSimulationMode()
{
	return m_bSimulationMode;
}

bool CDriver_ScanLab_RTC4::IsInitialized()
{
	return (m_pContext.get() != nullptr);
}

void CDriver_ScanLab_RTC4::ensureWorkingDirectory()
{
	if (m_pWorkingDirectory.get() == nullptr)
		m_pWorkingDirectory = m_pDriverEnvironment->CreateWorkingDirectory();
}

void CDriver_ScanLab_RTC4::LoadSDK(const std::string& sResourceName)
{
	if (m_pSDK.get() != nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANLABSDKALREADYLOADED);

	std::vector<uint8_t> SDKBuffer;
	if (m_pDriverEnvironment->MachineHasResourceData(sResourceName))
		m_pDriverEnvironment->RetrieveMachineResourceData(sResourceName, SDKBuffer);
	else
		m_pDriverEnvironment->RetrieveDriverResourceData(sResourceName, SDKBuffer);

	if (SDKBuffer.size() == 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSCANLABSDK);

	LoadCustomSDK(SDKBuffer.size(), SDKBuffer.data());
}

void CDriver_ScanLab_RTC4::LoadCustomSDK(const LibMCDriver_ScanLab_uint64 nScanlabDLLBufferSize, const LibMCDriver_ScanLab_uint8* pScanlabDLLBuffer)
{
	if (m_pSDK.get() != nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANLABSDKALREADYLOADED);

	if ((pScanlabDLLBuffer == nullptr) || (nScanlabDLLBufferSize == 0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSCANLABSDK);

#ifndef _WIN32
	throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4NOTSUPPORTEDONPLATFORM);
#endif

	ensureWorkingDirectory();
	m_pSDKLibraryFile = m_pWorkingDirectory->StoreCustomData(RTC4DRIVER_DLLFILENAME, LibMCEnv::CInputVector<uint8_t>(pScanlabDLLBuffer, nScanlabDLLBufferSize));

	auto pSDK = std::make_shared<CScanLabRTC4SDK>(m_pSDKLibraryFile->GetAbsoluteFileName());

	if (m_bEnableJournaling) {
		m_pJournalFile = m_pWorkingDirectory->AddManagedFile(RTC4DRIVER_JOURNALFILENAME);
		pSDK->setJournal(std::make_shared<CScanLabSDKJournal>(m_pJournalFile->GetAbsoluteFileName()));
		m_pDriverEnvironment->LogMessage("Writing ScanLab RTC4 SDK journal to " + m_pJournalFile->GetAbsoluteFileName() + " (deleted at server shutdown)");
	}

	m_pSDK = pSDK;
	m_pDriverEnvironment->SetIntegerParameter("dll_version", m_pSDK->get_dll_version());
}

void CDriver_ScanLab_RTC4::EnableJournaling()
{
	m_bEnableJournaling = true;
}

void CDriver_ScanLab_RTC4::SetProgramFile(const std::string& sResourceName)
{
	std::vector<uint8_t> programFileData;
	if (m_pDriverEnvironment->MachineHasResourceData(sResourceName))
		m_pDriverEnvironment->RetrieveMachineResourceData(sResourceName, programFileData);
	else
		m_pDriverEnvironment->RetrieveDriverResourceData(sResourceName, programFileData);

	SetCustomProgramFile(programFileData.size(), programFileData.data());
}

void CDriver_ScanLab_RTC4::SetCustomProgramFile(const LibMCDriver_ScanLab_uint64 nProgramFileBufferSize, const LibMCDriver_ScanLab_uint8* pProgramFileBuffer)
{
	if ((pProgramFileBuffer == nullptr) || (nProgramFileBufferSize == 0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4NOPROGRAMFILE, "empty RTC4 program file");

	m_ProgramFileData.assign(pProgramFileBuffer, pProgramFileBuffer + nProgramFileBufferSize);
}

void CDriver_ScanLab_RTC4::Initialise(const LibMCDriver_ScanLab_uint32 nSerialNumber, const LibMCDriver_ScanLab_uint32 nLaserIndex)
{
	if (m_pContext.get() != nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_CARDALREADYINITIALIZED);

	CRTC4Context* pContext = nullptr;

	if (m_bSimulationMode) {
		pContext = new CRTC4Context(nullptr, 1, nLaserIndex, m_pDriverEnvironment);
	}
	else {
		if (m_pSDK.get() == nullptr)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANLABSDKNOTLOADED);
		if (m_ProgramFileData.empty())
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4NOPROGRAMFILE);

		uint32_t nBoardCount = m_pSDK->rtc4_count_cards();
		uint32_t nFoundBoardNo = 0;
		for (uint32_t nBoardNo = 1; nBoardNo <= nBoardCount; nBoardNo++) {
			uint32_t nBoardSerialNumber = m_pSDK->n_get_serial_number_32(nBoardNo);
			if ((nSerialNumber == 0) || (nBoardSerialNumber == nSerialNumber)) {
				nFoundBoardNo = nBoardNo;
				break;
			}
		}

		if (nFoundBoardNo == 0)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4BOARDNOTFOUND, "RTC4 board not found: serial number " + std::to_string(nSerialNumber) + ", " + std::to_string(nBoardCount) + " boards present");

		pContext = new CRTC4Context(m_pSDK, nFoundBoardNo, nLaserIndex, m_pDriverEnvironment);
	}

	// The managed pointer takes over the initial reference.
	act_managed_ptr<CRTC4Context> pManagedContext(pContext);
	pContext->DecRefCount();

	if (!m_bSimulationMode) {
		ensureWorkingDirectory();
		auto pProgramFile = m_pWorkingDirectory->StoreCustomData(RTC4DRIVER_PROGRAMFILENAME, LibMCEnv::CInputVector<uint8_t>(m_ProgramFileData.data(), m_ProgramFileData.size()));
		pContext->loadProgramFile(pProgramFile->GetAbsoluteFileName());
	}

	pContext->SetQueueTimeout(m_nQueueTimeoutInMS);

	uint32_t nDLLVersion = 0;
	uint32_t nHexVersion = 0;
	uint32_t nRTCVersion = 0;
	pContext->GetVersions(nDLLVersion, nHexVersion, nRTCVersion);

	m_pDriverEnvironment->SetIntegerParameter("serialnumber", pContext->GetSerialNumber());
	m_pDriverEnvironment->SetIntegerParameter("board_number", pContext->GetBoardNumber());
	m_pDriverEnvironment->SetIntegerParameter("laser_index", nLaserIndex);
	m_pDriverEnvironment->SetIntegerParameter("dll_version", nDLLVersion);
	m_pDriverEnvironment->SetIntegerParameter("hex_version", nHexVersion);
	m_pDriverEnvironment->SetIntegerParameter("rtc_version", nRTCVersion);
	m_pDriverEnvironment->SetBoolParameter("has_3d_option", pContext->Has3DOption());

	m_pContext = std::move(pManagedContext);
}

CRTC4Context* CDriver_ScanLab_RTC4::getContextInstance()
{
	auto pContext = m_pContext.get();
	if (pContext == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_CARDNOTINITIALIZED);

	return pContext;
}

LibMCDriver_ScanLab_uint32 CDriver_ScanLab_RTC4::GetSerialNumber()
{
	return getContextInstance()->GetSerialNumber();
}

LibMCDriver_ScanLab_uint32 CDriver_ScanLab_RTC4::GetLaserIndex()
{
	return getContextInstance()->GetLaserIndex();
}

IRTC4Context* CDriver_ScanLab_RTC4::GetContext()
{
	// Attention, Caller MUST reduce Reference count with the result
	auto pContext = getContextInstance();
	pContext->IncRefCount();

	return pContext;
}

void CDriver_ScanLab_RTC4::SetCorrectionFile(const LibMCDriver_ScanLab_uint64 nCorrectionFileBufferSize, const LibMCDriver_ScanLab_uint8* pCorrectionFileBuffer, const LibMCDriver_ScanLab_uint32 nTableNumber, const LibMCDriver_ScanLab_double dCalibrationFactor)
{
	auto pContext = getContextInstance();
	pContext->LoadCorrectionFile(nCorrectionFileBufferSize, pCorrectionFileBuffer, nTableNumber, 1.0, 1.0, 0.0, 0.0, 0.0);
	pContext->SetCalibrationFactor(dCalibrationFactor);
}

void CDriver_ScanLab_RTC4::ConfigureLaserMode(const LibMCDriver_ScanLab::eLaserMode eLaserMode, const LibMCDriver_ScanLab::eRTC4PowerOutput ePowerOutput, const LibMCDriver_ScanLab_double dMaxLaserPowerInWatts)
{
	auto pContext = getContextInstance();
	pContext->SetLaserMode(eLaserMode);
	pContext->SetPowerOutput(ePowerOutput);
	pContext->SetLinearLaserPowerCalibration(0.0, dMaxLaserPowerInWatts);
}

void CDriver_ScanLab_RTC4::SetLaserSignalTiming(const LibMCDriver_ScanLab_double dHalfPeriodInMicroseconds, const LibMCDriver_ScanLab_double dPulseWidth1InMicroseconds, const LibMCDriver_ScanLab_double dPulseWidth2InMicroseconds)
{
	getContextInstance()->SetLaserSignalTiming(dHalfPeriodInMicroseconds, dPulseWidth1InMicroseconds, dPulseWidth2InMicroseconds);
}

void CDriver_ScanLab_RTC4::SetStandby(const LibMCDriver_ScanLab_double dHalfPeriodInMicroseconds, const LibMCDriver_ScanLab_double dPulseWidthInMicroseconds)
{
	getContextInstance()->SetStandby(dHalfPeriodInMicroseconds, dPulseWidthInMicroseconds);
}

void CDriver_ScanLab_RTC4::ConfigureDelays(const LibMCDriver_ScanLab_double dLaserOnDelayInMicroseconds, const LibMCDriver_ScanLab_double dLaserOffDelayInMicroseconds, const LibMCDriver_ScanLab_double dMarkDelayInMicroseconds, const LibMCDriver_ScanLab_double dJumpDelayInMicroseconds, const LibMCDriver_ScanLab_double dPolygonDelayInMicroseconds)
{
	getContextInstance()->SetDelays(dLaserOnDelayInMicroseconds, dLaserOffDelayInMicroseconds, dMarkDelayInMicroseconds, dJumpDelayInMicroseconds, dPolygonDelayInMicroseconds);
}

void CDriver_ScanLab_RTC4::EnableAttributeFilter(const std::string& sAttributeNameSpace, const std::string& sAttributeName, const LibMCDriver_ScanLab_int64 nAttributeValue)
{
	if (sAttributeNameSpace.empty() || sAttributeName.empty())
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM, "attribute filter needs a namespace and a name");

	m_sAttributeFilterNameSpace = sAttributeNameSpace;
	m_sAttributeFilterName = sAttributeName;
	m_nAttributeFilterValue = nAttributeValue;
}

void CDriver_ScanLab_RTC4::DisableAttributeFilter()
{
	m_sAttributeFilterNameSpace.clear();
	m_sAttributeFilterName.clear();
	m_nAttributeFilterValue = 0;
}

void CDriver_ScanLab_RTC4::DrawLayer(const std::string& sStreamUUID, const LibMCDriver_ScanLab_uint32 nLayerIndex)
{
	auto pContext = getContextInstance();

	auto pToolpathAccessor = m_pDriverEnvironment->CreateToolpathAccessor(sStreamUUID);
	auto pLayer = pToolpathAccessor->LoadLayer(nLayerIndex);

	pContext->drawLayer(pLayer, m_sAttributeFilterNameSpace, m_sAttributeFilterName, m_nAttributeFilterValue);
}

void CDriver_ScanLab_RTC4::Stop()
{
	auto pContext = m_pContext.get();
	if (pContext != nullptr)
		pContext->Stop();
}

void CDriver_ScanLab_RTC4::SetQueueTimeout(const LibMCDriver_ScanLab_uint32 nTimeoutInMilliseconds)
{
	if ((nTimeoutInMilliseconds == 0) || (nTimeoutInMilliseconds > RTC4CONTEXT_MAX_QUEUETIMEOUTINMS))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDQUEUETIMEOUT, "invalid RTC4 queue timeout: " + std::to_string(nTimeoutInMilliseconds));

	m_nQueueTimeoutInMS = nTimeoutInMilliseconds;

	auto pContext = m_pContext.get();
	if (pContext != nullptr)
		pContext->SetQueueTimeout(nTimeoutInMilliseconds);
}

LibMCDriver_ScanLab_uint32 CDriver_ScanLab_RTC4::GetQueueTimeout()
{
	return m_nQueueTimeoutInMS;
}
