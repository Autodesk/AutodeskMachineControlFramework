/*++

Copyright (C) 2026 Autodesk Inc.

All rights reserved.

Abstract: This is the class declaration of CRTC4Context

*/


#ifndef __LIBMCDRIVER_SCANLAB_RTC4CONTEXT
#define __LIBMCDRIVER_SCANLAB_RTC4CONTEXT

#include "libmcdriver_scanlab_interfaces.hpp"
#include "libmcdriver_scanlab_rtc4sdk.hpp"

// Parent classes
#include "libmcdriver_scanlab_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.
#include "libmcdriver_scanlab_rtccontext.hpp"
#include "libmcdriver_scanlab_rtc4commandbuffer.hpp"
#include "libmcdriver_scanlab_rtcpowerramp.hpp"

#include <atomic>
#include <mutex>
#include <vector>

#define RTC4CONTEXT_DEFAULT_QUEUETIMEOUTINMS 60000
#define RTC4CONTEXT_MAX_QUEUETIMEOUTINMS 3600000

namespace LibMCDriver_ScanLab {
namespace Impl {

typedef struct _sRTC4BoardStatus {
	bool m_bBusy;
	uint32_t m_nListPosition;

	// The remaining values are only read while no list executes.
	bool m_bHasIdleStatus;
	bool m_bPositionXOK;
	bool m_bPositionYOK;
	bool m_bTemperatureOK;
	bool m_bPowerOK;
	int32_t m_nPositionX;
	int32_t m_nPositionY;
	uint32_t m_nListSpace;
} sRTC4BoardStatus;


/*************************************************************************************************************************
 Class declaration of CRTC4Context 
**************************************************************************************************************************/

// The context of one RTC4 PCIe board. Without SDK, the context is simulated and executes every list instantly.
class CRTC4Context : public virtual IRTC4Context, public virtual CBase {
private:

	PScanLabRTC4SDK m_pSDK;
	LibMCEnv::PDriverEnvironment m_pDriverEnvironment;

	uint32_t m_nBoardNo;
	uint32_t m_nSerialNumber;
	uint32_t m_nLaserIndex;

	uint32_t m_nDLLVersion;
	uint32_t m_nHexVersion;
	uint32_t m_nRTCVersion;
	bool m_bHas3DOption;

	CRTC4CoordinateMapping m_CoordinateMapping;

	LibMCDriver_ScanLab::eLaserMode m_LaserMode;
	LibMCDriver_ScanLab::eRTC4PowerOutput m_PowerOutput;

	int32_t m_nHalfPeriodInTicks;
	int32_t m_nPulseWidth1InTicks;
	int32_t m_nPulseWidth2InTicks;

	int32_t m_nLaserOnDelay;
	int32_t m_nLaserOffDelay;
	int32_t m_nMarkDelayInTicks;
	int32_t m_nJumpDelayInTicks;
	int32_t m_nPolygonDelayInTicks;
	bool m_bVariablePolygonDelay;

	PRTCPowerMapping m_pPowerMapping;
	LibMCDriver_ScanLab::eLaserPowerPolicy m_LaserPowerPolicy;
	double m_dPowerRampStepLengthInMM;
	LibMCDriver_ScanLab::ePowerRampSubdivision m_PowerRampSubdivision;
	double m_dPowerRampToleranceInWatts;

	uint32_t m_nQueueTimeoutInMS;

	std::atomic<bool> m_bAbortFlag;
	std::atomic<bool> m_bIsExecuting;
	std::atomic<uint32_t> m_nExecutingListPosition;

	// Guards the executing flag together with every DLL call outside of the streaming thread, so that the DLL
	// is never called from two threads at once. Recursive, because loadProgramFile re-applies the laser mode.
	std::recursive_mutex m_BoardMutex;

	CRTC4CommandBuffer m_ListBuffer;
	bool m_bListIsOpen;
	int32_t m_nListFocusZ;

	bool m_bRecordingEnabled;
	LibMCDriver_ScanLab::eRTC4RecordingSignal m_RecordingSignal1;
	LibMCDriver_ScanLab::eRTC4RecordingSignal m_RecordingSignal2;
	uint32_t m_nRecordingPeriodInMicroseconds;

	bool m_bHasRecording;
	uint32_t m_nRecordedPeriodInMicroseconds;
	std::vector<int32_t> m_RecordedSamplesChannel1;
	std::vector<int32_t> m_RecordedSamplesChannel2;

	uint32_t m_nLastCommandCount;
	double m_dLastEstimatedDurationInMS;
	double m_dLastDurationInMS;

	bool isSimulated();

	void checkNotExecuting();
	void checkListIsOpen();

	// Locks the board for a DLL call and fails if a list is executing.
	std::unique_lock<std::recursive_mutex> lockIdleBoard();
	void setExecuting(bool bIsExecuting);

	void mapPointOrThrow(double dX, double dY, int32_t& nX, int32_t& nY);
	int32_t mapFocusOrThrow(double dFocusInMM);
	double mapSpeedOrThrow(double dSpeedInMMPerSecond);
	double mapPowerToPercent(double dLaserPowerInWatts, const std::string& sProfileUUID);
	eRTC4PowerChannel getPowerChannel();
	void setPowerOrThrow(CRTC4CommandBuffer& buffer, double dPowerInPercent);

	void beginBuffer(CRTC4CommandBuffer& buffer);
	void executeBuffer(CRTC4CommandBuffer& buffer);
	void readRecording();

	void validateProfileModifiersOfLayer(LibMCEnv::CToolpathLayer* pLayer);
	void compileSegmentDelay(CRTC4CommandBuffer& buffer, double dWaitTimeInMicroseconds, int32_t nCustomDelayAttributeID, LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex);
	void compilePolyline(CRTC4CommandBuffer& buffer, LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex, uint32_t nPointCount, double dUnits, double dPowerInPercent, int32_t nZ);
	void compileHatches(CRTC4CommandBuffer& buffer, LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex, uint32_t nPointCount, double dUnits, double dPowerInPercent, int32_t nZ);

	sRTCPowerRampSettings getPowerRampSettings();

	// The context settings with the overrides of the segment profile. Throws if a profile value is invalid.
	sRTCPowerRampSettings resolvePowerRampSettingsOfSegment(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex);

	static int32_t microsecondsToTicks(double dMicroseconds, double dTicksPerMicrosecond, int32_t nMinTicks, int32_t nMaxTicks, uint32_t nErrorCode, const std::string& sName);

public:

	CRTC4Context(PScanLabRTC4SDK pSDK, uint32_t nBoardNo, uint32_t nLaserIndex, LibMCEnv::PDriverEnvironment pDriverEnvironment);

	virtual ~CRTC4Context();

	// Loads the program file and enables the circular list queue. Loading the program file resets the board to its defaults.
	void loadProgramFile(const std::string& sAbsoluteFileName);

	void drawLayer(LibMCEnv::PToolpathLayer pLayer, const std::string& sAttributeFilterNameSpace, const std::string& sAttributeFilterName, int64_t nAttributeFilterValue);

	// Safe to call from another thread while a layer is drawn.
	sRTC4BoardStatus queryBoardStatus();

	LibMCDriver_ScanLab_uint32 GetSerialNumber() override;

	LibMCDriver_ScanLab_uint32 GetBoardNumber() override;

	LibMCDriver_ScanLab_uint32 GetLaserIndex() override;

	void GetVersions(LibMCDriver_ScanLab_uint32& nDLLVersion, LibMCDriver_ScanLab_uint32& nHexVersion, LibMCDriver_ScanLab_uint32& nRTCVersion) override;

	bool Has3DOption() override;

	bool IsSimulated() override;

	void LoadCorrectionFile(const LibMCDriver_ScanLab_uint64 nCorrectionFileBufferSize, const LibMCDriver_ScanLab_uint8* pCorrectionFileBuffer, const LibMCDriver_ScanLab_uint32 nTableNumber, const LibMCDriver_ScanLab_double dScaleX, const LibMCDriver_ScanLab_double dScaleY, const LibMCDriver_ScanLab_double dRotationInDegrees, const LibMCDriver_ScanLab_double dOffsetX, const LibMCDriver_ScanLab_double dOffsetY) override;

	void SelectCorrectionTable(const LibMCDriver_ScanLab_uint32 nTableHeadA, const LibMCDriver_ScanLab_uint32 nTableHeadB) override;

	void SetCalibrationFactor(const LibMCDriver_ScanLab_double dBitsPerMM) override;

	LibMCDriver_ScanLab_double GetCalibrationFactor() override;

	void SetDefocusFactor(const LibMCDriver_ScanLab_double dBitsPerMM) override;

	LibMCDriver_ScanLab_double GetDefocusFactor() override;

	void SetLaserOrigin(const LibMCDriver_ScanLab_double dOriginX, const LibMCDriver_ScanLab_double dOriginY) override;

	void GetLaserOrigin(LibMCDriver_ScanLab_double& dOriginX, LibMCDriver_ScanLab_double& dOriginY) override;

	void SetFieldTransformation(const LibMCDriver_ScanLab_double dRotationInDegrees, const LibMCDriver_ScanLab_double dScaleX, const LibMCDriver_ScanLab_double dScaleY, const LibMCDriver_ScanLab_double dOffsetX, const LibMCDriver_ScanLab_double dOffsetY) override;

	void GetFieldTransformation(LibMCDriver_ScanLab_double& dRotationInDegrees, LibMCDriver_ScanLab_double& dScaleX, LibMCDriver_ScanLab_double& dScaleY, LibMCDriver_ScanLab_double& dOffsetX, LibMCDriver_ScanLab_double& dOffsetY) override;

	void SetLaserField(const LibMCDriver_ScanLab_double dMinX, const LibMCDriver_ScanLab_double dMinY, const LibMCDriver_ScanLab_double dMaxX, const LibMCDriver_ScanLab_double dMaxY) override;

	void ResetLaserField() override;

	bool GetLaserField(LibMCDriver_ScanLab_double& dMinX, LibMCDriver_ScanLab_double& dMinY, LibMCDriver_ScanLab_double& dMaxX, LibMCDriver_ScanLab_double& dMaxY) override;

	void SetLaserMode(const LibMCDriver_ScanLab::eLaserMode eLaserMode) override;

	LibMCDriver_ScanLab::eLaserMode GetLaserMode() override;

	void SetPowerOutput(const LibMCDriver_ScanLab::eRTC4PowerOutput ePowerOutput) override;

	LibMCDriver_ScanLab::eRTC4PowerOutput GetPowerOutput() override;

	void SetLaserSignalTiming(const LibMCDriver_ScanLab_double dHalfPeriodInMicroseconds, const LibMCDriver_ScanLab_double dPulseWidth1InMicroseconds, const LibMCDriver_ScanLab_double dPulseWidth2InMicroseconds) override;

	void GetLaserSignalTiming(LibMCDriver_ScanLab_double& dHalfPeriodInMicroseconds, LibMCDriver_ScanLab_double& dPulseWidth1InMicroseconds, LibMCDriver_ScanLab_double& dPulseWidth2InMicroseconds) override;

	void SetStandby(const LibMCDriver_ScanLab_double dHalfPeriodInMicroseconds, const LibMCDriver_ScanLab_double dPulseWidthInMicroseconds) override;

	void SetFirstPulseKiller(const LibMCDriver_ScanLab_double dLengthInMicroseconds) override;

	void SetDelays(const LibMCDriver_ScanLab_double dLaserOnDelayInMicroseconds, const LibMCDriver_ScanLab_double dLaserOffDelayInMicroseconds, const LibMCDriver_ScanLab_double dMarkDelayInMicroseconds, const LibMCDriver_ScanLab_double dJumpDelayInMicroseconds, const LibMCDriver_ScanLab_double dPolygonDelayInMicroseconds) override;

	void GetDelays(LibMCDriver_ScanLab_double& dLaserOnDelayInMicroseconds, LibMCDriver_ScanLab_double& dLaserOffDelayInMicroseconds, LibMCDriver_ScanLab_double& dMarkDelayInMicroseconds, LibMCDriver_ScanLab_double& dJumpDelayInMicroseconds, LibMCDriver_ScanLab_double& dPolygonDelayInMicroseconds) override;

	void SetVariablePolygonDelay(const bool bEnable) override;

	void EnableLaser() override;

	void DisableLaser() override;

	bool LaserPowerCalibrationIsLinear() override;

	void GetLaserPowerCalibration(LibMCDriver_ScanLab_double& dLaserPowerAt0Percent, LibMCDriver_ScanLab_double& dLaserPowerAt100Percent, LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, LibMCDriver_ScanLab_uint64* pCalibrationPointsNeededCount, LibMCDriver_ScanLab::sLaserCalibrationPoint* pCalibrationPointsBuffer) override;

	void SetLinearLaserPowerCalibration(const LibMCDriver_ScanLab_double dLaserPowerAt0Percent, const LibMCDriver_ScanLab_double dLaserPowerAt100Percent) override;

	void SetPiecewiseLinearLaserPowerCalibration(const LibMCDriver_ScanLab_double dLaserPowerAt0Percent, const LibMCDriver_ScanLab_double dLaserPowerAt100Percent, const LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, const LibMCDriver_ScanLab::sLaserCalibrationPoint* pCalibrationPointsBuffer) override;

	LibMCDriver_ScanLab_double MapPowerPercentageToWatts(const LibMCDriver_ScanLab_double dLaserPowerInPercent) override;

	void SetLaserPowerPolicy(const LibMCDriver_ScanLab::eLaserPowerPolicy ePolicy) override;

	LibMCDriver_ScanLab::eLaserPowerPolicy GetLaserPowerPolicy() override;

	LibMCDriver_ScanLab_double MapLaserPowerToPercent(const LibMCDriver_ScanLab_double dLaserPowerInWatts) override;

	void SetPowerRampStepLength(const LibMCDriver_ScanLab_double dStepLengthInMM) override;

	LibMCDriver_ScanLab_double GetPowerRampStepLength() override;

	void SetPowerRampSubdivision(const LibMCDriver_ScanLab::ePowerRampSubdivision eSubdivision, const LibMCDriver_ScanLab_double dToleranceInWatts) override;

	void GetPowerRampSubdivision(LibMCDriver_ScanLab::ePowerRampSubdivision& eSubdivision, LibMCDriver_ScanLab_double& dToleranceInWatts) override;

	void SetQueueTimeout(const LibMCDriver_ScanLab_uint32 nTimeoutInMilliseconds) override;

	LibMCDriver_ScanLab_uint32 GetQueueTimeout() override;

	void GotoXY(const LibMCDriver_ScanLab_double dX, const LibMCDriver_ScanLab_double dY) override;

	void WriteAnalogOut(const LibMCDriver_ScanLab_uint32 nPort, const LibMCDriver_ScanLab_double dValue) override;

	void WriteDigitalOut(const LibMCDriver_ScanLab_uint32 nValue) override;

	LibMCDriver_ScanLab_uint32 ReadDigitalIn() override;

	void GetStatus(bool& bBusy, LibMCDriver_ScanLab_uint32& nPosition) override;

	LibMCDriver_ScanLab_uint32 GetListSpace() override;

	void GetHeadStatus(const LibMCDriver_ScanLab_uint32 nHead, bool& bPositionXOK, bool& bPositionYOK, bool& bTemperatureOK, bool& bPowerOK) override;

	void GetXYPosition(LibMCDriver_ScanLab_int32& nX, LibMCDriver_ScanLab_int32& nY) override;

	LibMCDriver_ScanLab_uint32 GetStartStopInfo() override;

	void BeginList() override;

	void AddJump(const LibMCDriver_ScanLab_double dX, const LibMCDriver_ScanLab_double dY) override;

	void AddMark(const LibMCDriver_ScanLab_double dX, const LibMCDriver_ScanLab_double dY) override;

	void AddSetPower(const LibMCDriver_ScanLab_double dLaserPowerInWatts) override;

	void AddSetJumpSpeed(const LibMCDriver_ScanLab_double dJumpSpeedInMMPerSecond) override;

	void AddSetMarkSpeed(const LibMCDriver_ScanLab_double dMarkSpeedInMMPerSecond) override;

	void AddSetFocus(const LibMCDriver_ScanLab_double dFocusInMM) override;

	void AddDelay(const LibMCDriver_ScanLab_double dDelayInMicroseconds) override;

	void AddSetDigitalOut(const LibMCDriver_ScanLab_uint32 nValue) override;

	void AddSetAnalogOut(const LibMCDriver_ScanLab_uint32 nPort, const LibMCDriver_ScanLab_double dValue) override;

	LibMCDriver_ScanLab_uint32 GetListCommandCount() override;

	void ExecuteListAndWait() override;

	void Stop() override;

	void EnableLayerRecording(const LibMCDriver_ScanLab::eRTC4RecordingSignal eSignal1, const LibMCDriver_ScanLab::eRTC4RecordingSignal eSignal2, const LibMCDriver_ScanLab_uint32 nSamplePeriodInMicroseconds) override;

	void DisableLayerRecording() override;

	bool HasRecording() override;

	LibMCDriver_ScanLab_uint32 GetRecordingSamplePeriod() override;

	void GetRecordedSamples(const LibMCDriver_ScanLab_uint32 nChannel, LibMCDriver_ScanLab_uint64 nSamplesBufferSize, LibMCDriver_ScanLab_uint64* pSamplesNeededCount, LibMCDriver_ScanLab_int32* pSamplesBuffer) override;

	void AddRecordingToDataTable(const LibMCDriver_ScanLab_uint32 nChannel, LibMCEnv::PDataTable pDataTable, const std::string& sColumnIdentifier, const std::string& sColumnDescription) override;

	void GetLastLayerStatistics(LibMCDriver_ScanLab_uint32& nCommandCount, LibMCDriver_ScanLab_double& dEstimatedDurationInMilliseconds, LibMCDriver_ScanLab_double& dDurationInMilliseconds) override;

};

typedef std::shared_ptr<CRTC4Context> PRTC4Context;

} // namespace Impl
} // namespace LibMCDriver_ScanLab

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCDRIVER_SCANLAB_RTC4CONTEXT
