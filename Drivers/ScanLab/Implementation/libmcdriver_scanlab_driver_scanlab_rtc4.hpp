/*++

Copyright (C) 2026 Autodesk Inc.

All rights reserved.

Abstract: This is the class declaration of CDriver_ScanLab_RTC4

*/


#ifndef __LIBMCDRIVER_SCANLAB_DRIVER_SCANLAB_RTC4
#define __LIBMCDRIVER_SCANLAB_DRIVER_SCANLAB_RTC4

#include "libmcdriver_scanlab_interfaces.hpp"
#include "libmcdriver_scanlab_rtc4sdk.hpp"
#include "libmcdriver_scanlab_rtc4context.hpp"
#include "libmcdriver_scanlab_managedptr.hpp"

// Parent classes
#include "libmcdriver_scanlab_driver.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.
#include <vector>

namespace LibMCDriver_ScanLab {
namespace Impl {


/*************************************************************************************************************************
 Class declaration of CDriver_ScanLab_RTC4 
**************************************************************************************************************************/

// Derives from CDriver and not from CDriver_ScanLab, because the members of CDriver_ScanLab are bound to the RTC6 SDK.
// See Documentation/Architecture/ScanLabRTC4Support.html.
class CDriver_ScanLab_RTC4 : public virtual IDriver_ScanLab_RTC4, public virtual CDriver {
private:

	std::string m_sName;
	std::string m_sType;

	LibMCEnv::PDriverEnvironment m_pDriverEnvironment;
	LibMCEnv::PWorkingDirectory m_pWorkingDirectory;
	LibMCEnv::PWorkingFile m_pSDKLibraryFile;
	LibMCEnv::PWorkingFile m_pJournalFile;

	PScanLabRTC4SDK m_pSDK;

	bool m_bSimulationMode;
	bool m_bEnableJournaling;

	std::vector<uint8_t> m_ProgramFileData;

	act_managed_ptr<CRTC4Context> m_pContext;

	std::string m_sAttributeFilterNameSpace;
	std::string m_sAttributeFilterName;
	int64_t m_nAttributeFilterValue;

	uint32_t m_nQueueTimeoutInMS;

	void ensureWorkingDirectory();

	CRTC4Context* getContextInstance();

	void updateBoardStatus(LibMCEnv::PDriverStatusUpdateSession pDriverUpdateInstance);

public:

	CDriver_ScanLab_RTC4(const std::string& sName, const std::string& sType, LibMCEnv::PDriverEnvironment pDriverEnvironment);

	virtual ~CDriver_ScanLab_RTC4();

	void Configure(const std::string& sConfigurationString) override;

	std::string GetName() override;

	std::string GetType() override;

	void QueryParameters() override;

	void QueryParametersEx(LibMCEnv::PDriverStatusUpdateSession pDriverUpdateInstance) override;

	void SetToSimulationMode() override;

	bool IsSimulationMode() override;

	bool IsInitialized() override;

	void LoadSDK(const std::string& sResourceName) override;

	void LoadCustomSDK(const LibMCDriver_ScanLab_uint64 nScanlabDLLBufferSize, const LibMCDriver_ScanLab_uint8* pScanlabDLLBuffer) override;

	void EnableJournaling() override;

	void SetProgramFile(const std::string& sResourceName) override;

	void SetCustomProgramFile(const LibMCDriver_ScanLab_uint64 nProgramFileBufferSize, const LibMCDriver_ScanLab_uint8* pProgramFileBuffer) override;

	void Initialise(const LibMCDriver_ScanLab_uint32 nSerialNumber, const LibMCDriver_ScanLab_uint32 nLaserIndex) override;

	LibMCDriver_ScanLab_uint32 GetSerialNumber() override;

	LibMCDriver_ScanLab_uint32 GetLaserIndex() override;

	IRTC4Context* GetContext() override;

	void SetCorrectionFile(const LibMCDriver_ScanLab_uint64 nCorrectionFileBufferSize, const LibMCDriver_ScanLab_uint8* pCorrectionFileBuffer, const LibMCDriver_ScanLab_uint32 nTableNumber, const LibMCDriver_ScanLab_double dCalibrationFactor) override;

	void ConfigureLaserMode(const LibMCDriver_ScanLab::eLaserMode eLaserMode, const LibMCDriver_ScanLab::eRTC4PowerOutput ePowerOutput, const LibMCDriver_ScanLab_double dMaxLaserPowerInWatts) override;

	void SetLaserSignalTiming(const LibMCDriver_ScanLab_double dHalfPeriodInMicroseconds, const LibMCDriver_ScanLab_double dPulseWidth1InMicroseconds, const LibMCDriver_ScanLab_double dPulseWidth2InMicroseconds) override;

	void SetStandby(const LibMCDriver_ScanLab_double dHalfPeriodInMicroseconds, const LibMCDriver_ScanLab_double dPulseWidthInMicroseconds) override;

	void ConfigureDelays(const LibMCDriver_ScanLab_double dLaserOnDelayInMicroseconds, const LibMCDriver_ScanLab_double dLaserOffDelayInMicroseconds, const LibMCDriver_ScanLab_double dMarkDelayInMicroseconds, const LibMCDriver_ScanLab_double dJumpDelayInMicroseconds, const LibMCDriver_ScanLab_double dPolygonDelayInMicroseconds) override;

	void EnableAttributeFilter(const std::string& sAttributeNameSpace, const std::string& sAttributeName, const LibMCDriver_ScanLab_int64 nAttributeValue) override;

	void DisableAttributeFilter() override;

	void DrawLayer(const std::string& sStreamUUID, const LibMCDriver_ScanLab_uint32 nLayerIndex) override;

	void Stop() override;

	void SetQueueTimeout(const LibMCDriver_ScanLab_uint32 nTimeoutInMilliseconds) override;

	LibMCDriver_ScanLab_uint32 GetQueueTimeout() override;

};

} // namespace Impl
} // namespace LibMCDriver_ScanLab

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCDRIVER_SCANLAB_DRIVER_SCANLAB_RTC4
