/*++

Copyright (C) 2020 Autodesk Inc.

All rights reserved.

Abstract: This is the class declaration of CRTCContext

*/


#ifndef __LIBMCDRIVER_SCANLAB_RTCCONTEXT
#define __LIBMCDRIVER_SCANLAB_RTCCONTEXT

#include "libmcdriver_scanlab_interfaces.hpp"
#include "libmcdriver_scanlab_rtc6sdk.hpp"
#include "libmcdriver_scanlab_rtcrecordinginstance.hpp"
#include "libmcdriver_scanlab_nlightafxprofileselector.hpp"
#include "libmcdriver_scanlab_gpiosequence.hpp"
#include "libmcdriver_scanlab_measurementtagmapinstance.hpp"

#define RTC_TIMINGDEFAULT_LASERPULSEHALFPERIOD 5.0
#define RTC_TIMINGDEFAULT_LASERPULSELENGTH 5.0
#define RTC_TIMINGDEFAULT_STANDBYPULSEHALFPERIOD 1.0
#define RTC_TIMINGDEFAULT_STANDBYPULSELENGTH 1.0

#define RTC6_MIN_DELTALASERPOWER 0.1
#define RTC6_MIN_MAXLASERPOWER 0.1
#define RTC6_MAX_MAXLASERPOWER 10000.0

// Parent classes
#include "libmcdriver_scanlab_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.
#include "libmcdriver_scanlab_rtcjumpfilter.hpp"
#include "libmcdriver_scanlab_rtcpowerramp.hpp"

#include <set>
#include <atomic>
#include <chrono>

namespace LibMCDriver_ScanLab {
namespace Impl {


/*************************************************************************************************************************
 Class declaration of CRTCContext 
**************************************************************************************************************************/

class CRTCPowerMapping {
private:
	struct sPowerMappingKnot { double x; double y; }; // generic point; interpret x/y per table

	// Invariants:
	// - m_wattsToPercent is sorted by x = watts, y = percent, spans [w0..w100] -> [0..100]
	// - m_percentToWatts is sorted by x = percent, y = watts, spans [0..100] -> [w0..w100]
	std::vector<sPowerMappingKnot> m_wattsToPercent;
	std::vector<sPowerMappingKnot> m_percentToWatts;

	double m_d0PercentLaserPowerInWatts;
	double m_d100PercentLaserPowerInWatts;

	double m_dEpsilon;

	bool nearlyEqual(double a, double b, double eps);
	void buildAndValidateMappings(const std::map<double, double>& userMap);
	bool interpolate(const std::vector<sPowerMappingKnot>& pts, double x, double& y);

public:

	CRTCPowerMapping();

	virtual ~CRTCPowerMapping();

	void setMaxLaserPowerNoPowerCorrection(double d100PercentLaserPowerInWatts);
	void setMaxLaserPowerLinearPowerCorrection(double d0PercentLaserPowerInWatts, double d100PercentLaserPowerInWatts);
	void setMaxLaserPowerNonlinearPowerCorrection(double d0PercentLaserPowerInWatts, double d100PercentLaserPowerInWatts, std::map<double, double> laserPowerMapping);

	double get0PercentLaserPowerInWatts();
	double get100PercentLaserPowerInWatts();
	bool mapLaserPowerFromWattsToPercent(double dLaserPowerInWatts, double& dPercent);
	bool mapLaserPowerFromPercentToWatts(double dLaserPowerInPercent, double& dWatts);
	std::vector<sPowerMappingKnot>& getPercentToWattTable();
	bool getLaserPowerCalibrationIsLinear();

};

typedef std::shared_ptr<CRTCPowerMapping> PRTCPowerMapping;


class CRTCDefocusCorrectionByPower {
private:
	struct sDefocusKnot { double x; double y; }; // x = power in watts, y = defocus offset in mm

	// Sorted by x = watts, maps to y = defocus offset in mm
	std::vector<sDefocusKnot> m_DefocusTable;

	double m_dEpsilon;

	bool nearlyEqual(double a, double b, double eps);
	bool interpolate(const std::vector<sDefocusKnot>& pts, double x, double& y);

public:

	CRTCDefocusCorrectionByPower();

	virtual ~CRTCDefocusCorrectionByPower();

	// Sets the correction table from a map of (powerInWatts -> defocusOffsetInMM).
	// Power values MUST be non-negative and strictly increasing.
	void setDefocusCorrectionTable(const std::map<double, double>& defocusByPowerMap);

	// Looks up the defocus offset in mm for a given laser power in watts.
	// Returns true if the lookup was interpolated within the table range,
	// false if it was clamped to an endpoint.
	bool mapPowerToDefocusOffset(double dLaserPowerInWatts, double& dDefocusOffsetInMM);

	// Returns the number of calibration points in the table.
	size_t getTableSize();

	// Returns the internal table for serialization / API retrieval.
	const std::vector<sDefocusKnot>& getTable();

};

typedef std::shared_ptr<CRTCDefocusCorrectionByPower> PRTCDefocusCorrectionByPower;


class CRTCContextOwnerData {
private:



	PScanLabSDK m_pScanlabSDK;
	std::string m_sAttributeFilterNameSpace;
	std::string m_sAttributeFilterName;
	int64_t m_nAttributeFilterValue;

	eOIERecordingMode m_OIERecordingMode;



public:
	CRTCContextOwnerData();
	virtual ~CRTCContextOwnerData();

	void getAttributeFilters(std::string& sAttributeFilterNameSpace, std::string& sAttributeFilterName, int64_t& nAttributeFilterValue);
	void setAttributeFilters(const std::string& sAttributeFilterNameSpace, const std::string& sAttributeFilterName, const int64_t sAttributeFilterValue);
	
	void setOIERecordingMode(eOIERecordingMode oieRecordingMode);
	eOIERecordingMode getOIERecordingMode();
	PScanLabSDK getScanLabSDK();
	void setScanLabSDK(PScanLabSDK pScanLabSDK);
};

typedef std::shared_ptr<CRTCContextOwnerData> PRTCContextOwnerData;



class CRTCContext : public virtual IRTCContext, public virtual CBase {

protected:
	PRTCContextOwnerData m_pOwnerData;

	PScanLabSDK m_pScanLabSDK;
	uint32_t m_CardNo;
	double m_dCorrectionFactor;
	double m_dZCorrectionFactor;
	double m_dDefocusFactor;

	eLaserPort m_LaserPort;
	bool m_bIsNetwork;
	std::vector<uint32_t> m_MCBSPSignalChannels;

	bool m_b2DMarkOnTheFlyEnabled;
	double m_dScaleXInBitsPerEncoderStep;
	double m_dScaleYInBitsPerEncoderStep;


	std::string m_sIPAddress;
	std::string m_sNetmask;
	uint32_t m_nLaserIndex;

	int32_t m_nCurrentScanPositionX;
	int32_t m_nCurrentScanPositionY;

	PRTCMeasurementTagMapInstance m_pMeasurementTagMap;
	sOIEMeasurementTagData m_CurrentMeasurementTagInfo;

	bool m_bEnableOIEPIDControl;
	uint32_t m_nCurrentFreeVariable0;
	bool m_bMeasurementTagging;

	double m_dLaserOriginX;
	double m_dLaserOriginY;
	double m_dLaserFieldMinX;
	double m_dLaserFieldMinY;
	double m_dLaserFieldMaxX;
	double m_dLaserFieldMaxY;
	bool m_bHasLaserField;

	SpatialPowerModulationCallback m_pModulationCallback;
	void* m_pModulationCallbackUserData;
	bool m_bEnableLineSubdivision;
	double m_dLineSubdivisionThreshold;
	double m_dLaserPulseHalfPeriodInMS;
	double m_dLaserPulseLengthInMS;
	double m_dStandbyPulseHalfPeriodInMS;
	double m_dStandbyPulseLengthInMS;

	// Cache used only while AddMicrovectorMovement writes one microvector block. Normal power
	// writes never consult or update it, so their semantics remain independent of this optimization.
	int32_t m_nMicrovectorPowerCacheDACValue;				// -1 == invalid, re-issue unconditionally
	uint32_t m_nMicrovectorPowerCachePulseHalfPeriodInBits;	// for eLaserPort::LaserPulseModulation
	uint32_t m_nMicrovectorPowerCachePulseLengthInBits;		// for eLaserPort::LaserPulseModulation

	// Monotonic count of power commands emitted while the microvector cache is enabled.
	uint64_t m_nMicrovectorPowerCommandsWritten;

	// List sizes as passed to ConfigureLists / n_config_list. 0 == never configured, capacity
	// checks are skipped then.
	uint32_t m_nConfiguredListSizeA;
	uint32_t m_nConfiguredListSizeB;

	// true while list execution has already been started out of AddMicrovectorMovement in
	// streaming mode. While set, the next ExecuteList() / executeListWithRecording() MUST NOT
	// issue a second n_execute_list_pos: the list is already running and the RTC6 would report
	// RTC6_BUSY. Shared with CRTCRecordingInstance (see PrepareRecording), because the recording
	// path starts list execution itself and bypasses this context.
	std::shared_ptr<std::atomic<bool>> m_pMicrovectorStreamExecutionStarted;

	// true while a stepwise microvector download (BeginMicrovectorStreaming .. completion) is in
	// progress. Shared with CRTCRecordingInstance: its readout must not report completion while
	// the card may just be between two segments of the layer (BUSY drops in the fallback case).
	std::shared_ptr<std::atomic<bool>> m_pMicrovectorStreamDownloadActive;

	// List index / position of the last SetStartList() call, i.e. where the currently open list
	// begins. The streaming path starts execution from here (prologue included).
	uint32_t m_nCurrentStartListIndex;
	uint32_t m_nCurrentStartListPosition;

	// Opt-in switch set via the public SetMicrovectorStreamingEnabled(). The machine plugin
	// forwards cardconfig/enablemicrovectorstreaming here at initialization. Default false:
	// a plugin that never calls the setter gets the sequential download path.
	bool m_bMicrovectorStreamingEnabled;

	// Streaming threshold in microvectors, also set via SetMicrovectorStreamingEnabled().
	// Layers below this size always download sequentially. Clamped to at least
	// RTCCONTEXT_MICROVECTORSTREAM_MINPREBUFFER, because below that the prebuffer would cover
	// the whole layer and the margin checks would never run.
	uint64_t m_nMicrovectorStreamMinLayerSize;

	// Fraction of the layer downloaded before execution starts, also set via
	// SetMicrovectorStreamingEnabled(). Range (0..1]; values below the safe minimum only make
	// sense for testing the overrun detector and are accepted with a logged warning.
	double m_dMicrovectorStreamPrebufferFraction;

	// --- Alternating List1/List2 execution for layers that do not fit into one list -----------
	// Opt-in via the public SetMicrovectorListSwitchingEnabled(); only effective together with
	// the streamed download. See the constant block in the .cpp.
	bool m_bMicrovectorListSwitchingEnabled;
	uint32_t m_nMicrovectorListCapacityLimit;		// 0 == full configured list size (test aid)
	uint32_t m_nMicrovectorSegmentTailReserve;		// positions kept free at the end of a segment

	// Per-layer state of the segmented download, reset by SetStartList() and on any abort.
	uint32_t m_nCurrentOpenListIndex;				// list the PC currently writes into (1 or 2)
	uint32_t m_nSegmentsClosed;						// set_end_of_list issued by the driver this layer
	bool m_bListChangeArmed;						// auto_change_pos armed and not yet confirmed consumed
	bool m_bPendingExplicitStart;					// fallback: the open list has to be started by execute_list_pos
	uint64_t m_nMaxSegmentVectors;					// largest closed segment, sizes the wait timeout
	uint32_t m_nListSwitchFallbackCount;

	// Statistics of the last AddMicrovectorMovement call for GetMicrovectorListSwitchingStatistics().
	uint32_t m_nLastLayerSegmentCount;
	uint32_t m_nLastLayerFallbackCount;
	uint64_t m_nLastLayerMinMargin;
	uint64_t m_nLastLayerMaxWaitInMS;

	LibMCEnv::PDriverEnvironment m_pDriverEnvironment;

	LibMCDriver_ScanLab::eOIEOperationMode m_OIEOperationMode;

	std::mutex m_RecordingsMutex;
	std::map<std::string, PRTCRecordingInstance> m_Recordings;

	std::map<std::string, PGPIOSequenceInstance> m_GPIOSequences;

	PNLightAFXProfileSelectorInstance m_pNLightAFXSelectorInstance;

	PRTCPowerMapping m_pPowerMapping;
	LibMCDriver_ScanLab::eLaserPowerPolicy m_LaserPowerPolicy;

	// Optional defocus correction based on laser power (for thermal lensing compensation).
	// nullptr when disabled.
	PRTCDefocusCorrectionByPower m_pDefocusCorrectionByPower;

	PRTCJumpFilter m_pJumpFilter;

	double m_dPowerRampStepLengthInMM;
	LibMCDriver_ScanLab::ePowerRampSubdivision m_PowerRampSubdivision;
	double m_dPowerRampToleranceInWatts;
	
	void writeJumpSpeed (float jumpSpeed);

	void writeMarkSpeed(float markSpeed);

	// bCheckError == false suppresses the per-call n_get_last_error query. That query is a control
	// command, and on RTC6 Ethernet boards every control command forces the DLL to wait until the
	// board has acknowledged all previously buffered list commands (RTC6 manual, ch. 16.9 "High
	// Performance Mode"), i.e. one network round trip per call. Only pass false from bulk list
	// writers that check the accumulated error (n_get_error) once after the whole block.
	void writePower(double dPowerInPercent, bool bOIEPIDControlFlag, bool bUseMicrovectorPowerCache, bool bCheckError = true);

	// Drops the microvector-local power cache, so the next cached write re-issues the command.
	void invalidateMicrovectorPowerCache();

	void writeSpeeds(const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, bool bOIEPIDControlFlag);

	uint32_t getCurrentFreeVariable0 ();

	void sendFreeVariable0 (uint32_t nValue);

	void sendOIEMeasurementTag (uint32_t nCurrentVectorID);

	void addGPIOSequenceToList (const std::string & sSequenceName);

	void addLayerToListEx(LibMCEnv::PToolpathLayer pLayer, eOIERecordingMode oieRecordingMode, uint32_t nAttributeFilterID, int64_t nAttributeFilterValue, bool bFailIfNonAssignedDataExists);

	// Fails if a segment profile has a modifier that the driver cannot execute, or, with the Strict laser power policy, a laser power or laser power range outside of the power calibration.
	void validateProfileModifiersOfLayer(LibMCEnv::CToolpathLayer* pLayer);

	void checkLaserPowerIsInCalibratedRange(double dLaserPowerInWatts, const std::string& sProfileUUID);

	// Returns false if the segment runs with its nominal power. Ramp values are in percent.
	bool evaluatePolylinePowerModulation(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex, std::vector<double>& linePowersInPercent);
	bool evaluateHatchPowerModulation(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex, const std::vector<sHatch2D>& hatches, CRTCPowerRampList& powerRamps);

	sRTCPowerRampSettings getPowerRampSettings();

	// The context settings with the overrides of the segment profile. Throws if a profile value is invalid.
	sRTCPowerRampSettings resolvePowerRampSettingsOfSegment(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex);

	// pLinePowersInPercent contains one value per line, or is nullptr for the constant power fPower.
	void drawPolylineEx(const LibMCDriver_ScanLab_uint64 nPointsBufferSize, const LibMCDriver_ScanLab::sPoint2D* pPointsBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue, const uint32_t nOIEPIDControlIndex, const double* pLinePowersInPercent);

	// pPowerRamps contains one element per hatch, or is nullptr for the constant power fPower.
	void drawHatchesEx(const LibMCDriver_ScanLab_uint64 nHatchesBufferSize, const LibMCDriver_ScanLab::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue, const uint32_t nOIEPIDControlIndex, const CRTCPowerRampList* pPowerRamps);

	void writeDefocusForPower(const LibMCDriver_ScanLab_single fZValue, const LibMCDriver_ScanLab_single fPowerInPercent);

	void updateLaserField(double dMinXInMM, double dMaxXInMM, double dMinYInMM, double dMaxYInMM);
	
	void clearLaserField();

	double adjustLaserPowerCalibration(double dLaserPowerInPercent, double dPowerOffsetInPercent, double ddPowerOutputScaling);

	// Performs a marking with the settings given by modulation and subdivision
	void jumpAbsoluteEx (double dTargetXInMM, double dTargetYInMM);
	void markAbsoluteEx (double dStartXInMM, double dStartYInMM, double dTargetXInMM, double dTargetYInMM, double dLaserPowerInPercent, bool bOIEControlFlag);

	// Calls the SetTriggerX Call that is necessary for the specific OIE board
	void callSetTriggerOIE(uint32_t nPeriod);

	// Converts a delay in seconds to RTC ticks
	int32_t ConvertDelaySecondsToTicks(double delay);

	// Writes nCount microvectors into the currently open list without any per-command or
	// per-block error checking. Shared loop body of the sequential and the streaming download
	// paths of AddMicrovectorMovement; callers bracket it with n_reset_error / n_get_error.
	void emitMicroVectorsToOpenList(const LibMCDriver_ScanLab::sMicroVector* pBegin, uint64_t nCount);

	// Where an absolute list memory address lies: list 1 or 2 with the offset relative to that
	// list, or list index 0 for the protected area / unconfigured lists.
	struct sListLocation {
		uint32_t nListIndex;
		uint64_t nOffset;
		uint64_t nListSize;
	};
	sListLocation resolveListLocation(uint64_t nAbsolutePointer) const;

	// Usable positions of a list: its configured size, capped by the test-aid capacity limit.
	uint64_t effectiveListCapacity(const sListLocation& location) const;

	// Power quantization shared by writePower() and the exact capacity pre-scan, so that both
	// agree on when two consecutive microvectors need a power command.
	int32_t quantizeDigitalPowerValue(double dClippedPowerFactor) const;
	void quantizePulseModulationPower(double dClippedPowerFactor, uint32_t& nHalfPeriodInBits, uint32_t& nPulseLength) const;

	// Number of list positions the power commands of a microvector block take when it is written
	// from an invalid power cache (first vector always counts). Exact for a whole block,
	// conservative for a suffix.
	uint64_t countMicrovectorPowerPositions(const LibMCDriver_ScanLab::sMicroVector* pBegin, uint64_t nCount) const;

	// Streaming download only: reads input and output pointer (two control commands, so this
	// drains the High Performance Mode pipeline - call sparingly) and verifies that the output
	// pointer has not caught up with the download. Throws if the margin is exhausted; the caller
	// stops list execution. Pointers in different lists cannot collide, the margin is then only
	// diagnostic. Returns min(nMinObservedMargin, current margin) and the input pointer location.
	uint64_t checkStreamMargin(uint64_t nMinObservedMargin, sListLocation& inputLocation);

	// Segmented download helpers (see BeginMicrovectorStreaming / ContinueMicrovectorStreaming).
	void resetListSwitchingLayerState();
	void closeSegment(uint64_t nSegmentVectors);
	bool armListChangeIfBusy();
	void drainPendingListChange();

	// --- Stepwise microvector download ---------------------------------------------------------
	// One download of a layer is a session: BeginMicrovectorStreaming() opens it (and starts list
	// execution on the streamed path), ContinueMicrovectorStreaming() advances it in time-boxed
	// steps and never waits for the card, so the caller can interleave other work - the plugin
	// reads out the RTC recording between the steps. AddMicrovectorMovement() is the blocking
	// wrapper around the same state machine.
	enum class eMicrovectorStreamState : uint32_t {
		None = 0,				// no session
		Writing = 1,			// Continue writes blocks
		WaitingForList = 2,		// the next segment's list is still executing; Continue polls load_list
		Complete = 3			// all vectors written, statistics published
	};

	struct sMicrovectorStreamSession {
		eMicrovectorStreamState eState = eMicrovectorStreamState::None;

		// The caller's buffer. The interface contract requires it to stay valid and unchanged
		// until the session is complete or aborted; the layer is far too large to copy.
		const LibMCDriver_ScanLab::sMicroVector* pVectors = nullptr;
		uint64_t nTotal = 0;
		uint64_t nWritten = 0;
		uint64_t nSegmentVectors = 0;			// vectors written into the open segment
		uint64_t nPrebufferCount = 0;
		bool bExecutionStarted = false;			// streamed path: execute_list_pos has been issued
		bool bSwitchLists = false;
		bool bRestFitsExactly = false;
		uint64_t nRoomLeft = 0;
		sListLocation inputLocation = { 0, 0, 0 };
		uint64_t nMinObservedMargin = 0;
		uint64_t nMaxWaitInMS = 0;
		uint64_t nPowerCommandsBefore = 0;
		std::chrono::steady_clock::time_point tLoadStart;

		// WaitingForList: which list has to be reported as processed by load_list(3, 0), since when,
		// and the timeout derived from the largest segment so far.
		uint32_t nWaitTargetList = 0;
		std::chrono::steady_clock::time_point tWaitStart;
		uint64_t nWaitTimeoutInMS = 0;
	};
	sMicrovectorStreamSession m_StreamSession;

	void resetMicrovectorStreamSession();
	// Writes one check block of the session, closing the segment and opening the next list first
	// if the block does not fit. Leaves the session in WaitingForList when the next list is not
	// free yet; the block is then written by a later call.
	void writeNextMicrovectorBlock();
	// Closes the current segment's list and opens the other one. The first switch opens it at
	// once; later switches have to wait until the card has left the target list and only start
	// that wait (state WaitingForList).
	void beginOpenNextSegmentList();
	// One load_list(3, 0) poll of the WaitingForList state. True once the target list is open.
	bool pollListConsumed();
	// Arms the next list change and makes the freed list the open one. Follows a successful poll.
	void finishOpenNextSegmentList();
	void completeSegmentListOpen(uint32_t nTargetList, uint64_t nWaitInMS, bool bArmed);
	void refreshRoomAfterSegmentOpen();
	void finishMicrovectorStreamSession();
	// Stops list execution, consumes an armed list change and forgets the session.
	void abortMicrovectorStreamSession();

private:

	// Converts a segment wait time to n_long_delay ticks of 10 microseconds. Fails if it exceeds one hour.
	uint32_t segmentWaitTimeInTicks(double dWaitTimeInMicroseconds);

public:

	CRTCContext(PRTCContextOwnerData pOwnerData, uint32_t nCardNo, bool bIsNetwork, LibMCEnv::PDriverEnvironment pDriverEnvironment);

	~CRTCContext();

	static void loadFirmwareEx(PScanLabSDK pSDK, uint32_t nCardID, const LibMCDriver_ScanLab_uint64 nFirmwareDataBufferSize, const LibMCDriver_ScanLab_uint8* pFirmwareDataBuffer, const LibMCDriver_ScanLab_uint64 nFPGADataBufferSize, const LibMCDriver_ScanLab_uint8* pFPGADataBuffer, const LibMCDriver_ScanLab_uint64 nAuxiliaryDataBufferSize, const LibMCDriver_ScanLab_uint8* pAuxiliaryDataBuffer, bool bIsNetwork, LibMCEnv::PDriverEnvironment pDriverEnvironment);

	static void setCommunicationTimeoutsEx(PScanLabSDK pSDK, uint32_t nCardID, const LibMCDriver_ScanLab_double dInitialTimeout, const LibMCDriver_ScanLab_double dMaxTimeout, const LibMCDriver_ScanLab_double dMultiplier);

	std::string GetIPAddress();

	std::string GetNetmask();

	void setIPAddress(const std::string & sIPAddress, const std::string & sNetmask);

	// setLaserIndex should not be exposed via API from the Context.
	// Laser Index Management should be implemented in the Driver.
	void setLaserIndex (const uint32_t nLaserIndex);

	void LoadFirmware(const LibMCDriver_ScanLab_uint64 nFirmwareDataBufferSize, const LibMCDriver_ScanLab_uint8* pFirmwareDataBuffer, const LibMCDriver_ScanLab_uint64 nFPGADataBufferSize, const LibMCDriver_ScanLab_uint8* pFPGADataBuffer, const LibMCDriver_ScanLab_uint64 nAuxiliaryDataBufferSize, const LibMCDriver_ScanLab_uint8* pAuxiliaryDataBuffer);


	void LoadCorrectionFile(const LibMCDriver_ScanLab_uint64 nCorrectionFileBufferSize, const LibMCDriver_ScanLab_uint8* pCorrectionFileBuffer, const LibMCDriver_ScanLab_uint32 nTableNumber, const LibMCDriver_ScanLab_uint32 nDimension);

	void SelectCorrectionTable(const LibMCDriver_ScanLab_uint32 nTableNumberHeadA, const LibMCDriver_ScanLab_uint32 nTableNumberHeadB) override;

	void SetCorrectionFactors(const LibMCDriver_ScanLab_double dCorrectionFactorXY, const LibMCDriver_ScanLab_double dCorrectionFactorZ) override;

	void ConfigureLists(const LibMCDriver_ScanLab_uint32 nSizeListA, const LibMCDriver_ScanLab_uint32 nSizeListB) override;

	void SetLaserMode(const LibMCDriver_ScanLab::eLaserMode eLaserMode, const LibMCDriver_ScanLab::eLaserPort eLaserPort) override;

	void DisableAutoLaserControl() override;

	void SetLaserControlParameters(const bool DisableLaser, const bool bFinishLaserPulseAfterOn, const bool bPhaseShiftOfLaserSignal, const bool bLaserOnSignalLowActive, const bool bLaserHalfSignalsLowActive, const bool bSetDigitalInOneHighActive, const bool bOutputSynchronizationActive) override;

	void SetLaserPulsesInBits(const LibMCDriver_ScanLab_uint32 nHalfPeriod, const LibMCDriver_ScanLab_uint32 nPulseLength) override;

	void SetLaserPulsesInMicroSeconds(const LibMCDriver_ScanLab_double dHalfPeriod, const LibMCDriver_ScanLab_double dPulseLength) override;

	void SetStandbyInBits(const LibMCDriver_ScanLab_uint32 nHalfPeriod, const LibMCDriver_ScanLab_uint32 nPulseLength) override;

	void SetStandbyInMicroSeconds(const LibMCDriver_ScanLab_double dHalfPeriod, const LibMCDriver_ScanLab_double dPulseLength) override;

	void GetLaserPulsesInBits(LibMCDriver_ScanLab_uint32& nHalfPeriod, LibMCDriver_ScanLab_uint32& nPulseLength) override;

	void GetLaserPulsesInMicroSeconds(LibMCDriver_ScanLab_double& dHalfPeriod, LibMCDriver_ScanLab_double& dPulseLength) override;

	void GetStandbyInBits(LibMCDriver_ScanLab_uint32& nHalfPeriod, LibMCDriver_ScanLab_uint32& nPulseLength) override;
	
	void GetStandbyInMicroSeconds(LibMCDriver_ScanLab_double& dHalfPeriod, LibMCDriver_ScanLab_double& dPulseLength) override;

	void writeLaserTimingsToCard();

	LibMCDriver_ScanLab_uint32 GetSerialNumber() override;

	LibMCDriver_ScanLab_uint32 GetLaserIndex() override;


	void SetStartList(const LibMCDriver_ScanLab_uint32 nListIndex, const LibMCDriver_ScanLab_uint32 nPosition) override;

	void SetEndOfList() override;

	void ExecuteList(const LibMCDriver_ScanLab_uint32 nListIndex, const LibMCDriver_ScanLab_uint32 nPosition) override;

	void SetAutoChangePos(const LibMCDriver_ScanLab_uint32 nPosition) override;

	void SetDefocusFactor(const LibMCDriver_ScanLab_double dValue) override;

	LibMCDriver_ScanLab_double GetDefocusFactor() override;

	void SetDelays(const LibMCDriver_ScanLab_uint32 nMarkDelay, const LibMCDriver_ScanLab_uint32 nJumpDelay, const LibMCDriver_ScanLab_uint32 nPolygonDelay) override;

	void SetLaserDelaysInMicroseconds(const LibMCDriver_ScanLab_double dLaserOnDelay, const LibMCDriver_ScanLab_double dLaserOffDelay) override;

	void SetLaserDelaysInBits(const LibMCDriver_ScanLab_int32 nLaserOnDelay, const LibMCDriver_ScanLab_int32 nLaserOffDelay) override;

	void DrawPolyline(const LibMCDriver_ScanLab_uint64 nPointsBufferSize, const LibMCDriver_ScanLab::sPoint2D * pPointsBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue) override;

	void DrawPolylineOIE(const LibMCDriver_ScanLab_uint64 nPointsBufferSize, const LibMCDriver_ScanLab::sPoint2D* pPointsBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue, const uint32_t nOIEControlIndex) override;

	void DrawHatches(const LibMCDriver_ScanLab_uint64 nHatchesBufferSize, const LibMCDriver_ScanLab::sHatch2D * pHatchesBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue) override;
	
	void DrawHatchesOIE(const LibMCDriver_ScanLab_uint64 nHatchesBufferSize, const LibMCDriver_ScanLab::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue, const uint32_t nOIEControlIndex) override;

	void AddLayerToList(LibMCEnv::PToolpathLayer pLayer, bool bFailIfNonAssignedDataExists) override;

	void WaitForEncoderX(const LibMCDriver_ScanLab_double dPosition, const bool bInPositiveHalfPlane) override;

	void WaitForEncoderY(const LibMCDriver_ScanLab_double dPosition, const bool bInPositiveHalfPlane) override;

	void WaitForEncoderXSteps(const LibMCDriver_ScanLab_int32 nPositionInSteps, const bool bInPositiveHalfPlane) override;

	void WaitForEncoderYSteps(const LibMCDriver_ScanLab_int32 nPositionInSteps, const bool bInPositiveHalfPlane) override;

	void AddCustomDelay(const LibMCDriver_ScanLab_uint32 nDelay) override;

	LibMCDriver_ScanLab_double GetCorrectionFactor() override;

	void GetStatus(bool & bBusy, LibMCDriver_ScanLab_uint32 & nPosition) override;

	void GetHeadStatus(const LibMCDriver_ScanLab_uint32 nHeadNo, bool& bPositionXisOK, bool& bPositionYisOK, bool& bTemperatureisOK, bool& bPowerisOK) override;

	LibMCDriver_ScanLab_uint32 GetInputPointer() override;

	void GetRTCVersion(LibMCDriver_ScanLab_uint32& nRTCVersion, LibMCDriver_ScanLab_uint32& nRTCType, LibMCDriver_ScanLab_uint32& nDLLVersion, LibMCDriver_ScanLab_uint32& nHEXVersion, LibMCDriver_ScanLab_uint32& nBIOSVersion) override;

	void GetStateValues(bool& bLaserIsOn, LibMCDriver_ScanLab_int32& nPositionX, LibMCDriver_ScanLab_int32& nPositionY, LibMCDriver_ScanLab_int32& nPositionZ, LibMCDriver_ScanLab_int32& nCorrectedPositionX, LibMCDriver_ScanLab_int32& nCorrectedPositionY, LibMCDriver_ScanLab_int32& nCorrectedPositionZ, LibMCDriver_ScanLab_int32& nFocusShift, LibMCDriver_ScanLab_int32& nMarkSpeed) override;

	void SetCommunicationTimeouts(const LibMCDriver_ScanLab_double dInitialTimeout, const LibMCDriver_ScanLab_double dMaxTimeout, const LibMCDriver_ScanLab_double dMultiplier) override;

	void GetCommunicationTimeouts(LibMCDriver_ScanLab_double& dInitialTimeout, LibMCDriver_ScanLab_double& dMaxTimeout, LibMCDriver_ScanLab_double& dMultiplier) override;

	void InitializeForOIE(const LibMCDriver_ScanLab_uint64 nSignalChannelsBufferSize, const LibMCDriver_ScanLab_uint32* pSignalChannelsBuffer, const LibMCDriver_ScanLab::eOIEOperationMode eOperationMode) override;

	void DisableOnTheFlyForOIE();

	void SetLaserPinOut(const bool bLaserOut1, const bool bLaserOut2) override;

	void GetLaserPinIn(bool & bLaserOut1, bool & bLaserOut2) override;

	void AddLaserPinOutToList(const bool bLaserOut1, const bool bLaserOut2) override;

	void LaserSignalOff() override;

	void AddLaserSignalOffToList() override;

	void AddWriteDigitalIOList(const LibMCDriver_ScanLab_uint32 nDigitalOutput) override;

	void AddWriteMaskedDigitalIOList(const LibMCDriver_ScanLab_uint32 nDigitalOutput, const LibMCDriver_ScanLab_uint32 nOutputMask) override;

	LibMCDriver_ScanLab_uint32 ReadDigitalInputs() override;

	bool ReadDigitalInputBit(const LibMCDriver_ScanLab_uint32 nBitIndex) override;

	void EnableOIE() override;

	void DisableOIE() override;

	INLightAFXProfileSelector* CreateNLightAFXBeamProfileSelector() override;

	IGPIOSequence* AddGPIOSequence(const std::string& sIdentifier) override;

	IGPIOSequence* FindGPIOSequence(const std::string& sIdentifier, const bool bMustExist) override;

	void DeleteGPIOSequence(const std::string& sIdentifier) override;

	void WriteGPIOSequenceToList(const std::string& sIdentifier) override;

	void StartOIEMeasurement() override;

	void StartOIEMeasurementEx(bool bTriggerOnFlag);

	void StopOIEMeasurement() override;

	void SetOIEPIDMode(const LibMCDriver_ScanLab_uint32 nOIEPIDIndex) override;

	void ClearOIEMeasurementTags() override;

	IOIEMeasurementTagMap* RetrieveOIEMeasurementTags() override;

	LibMCDriver_ScanLab_uint32 GetOIEMaxMeasurementTag() override;

	void EnableOIEMeasurementTagging() override;

	void DisableOIEMeasurementTagging() override;

	void MapOIEMeasurementTag(const LibMCDriver_ScanLab_uint32 nMeasurementTag, LibMCDriver_ScanLab_uint32& nPartID, LibMCDriver_ScanLab_uint32& nProfileID, LibMCDriver_ScanLab_uint32& nSegmentID, LibMCDriver_ScanLab_uint32& nVectorID) override;

	void EnableOIEPIDControl() override;

	void DisableOIEPIDControl() override;

	void DisableSkyWriting() override;

	void EnableSkyWritingMode1(const LibMCDriver_ScanLab_double dTimelag, const LibMCDriver_ScanLab_int64 nLaserOnShift, const LibMCDriver_ScanLab_int64 nNPrev, const LibMCDriver_ScanLab_int64 nNPost) override;

	void EnableSkyWritingMode2(const LibMCDriver_ScanLab_double dTimelag, const LibMCDriver_ScanLab_int64 nLaserOnShift, const LibMCDriver_ScanLab_int64 nNPrev, const LibMCDriver_ScanLab_int64 nNPost) override;

	void EnableSkyWritingMode3(const LibMCDriver_ScanLab_double dTimelag, const LibMCDriver_ScanLab_int64 nLaserOnShift, const LibMCDriver_ScanLab_int64 nNPrev, const LibMCDriver_ScanLab_int64 nNPost, const LibMCDriver_ScanLab_double dLimit) override;

	void EnableSkyWritingMode4(const LibMCDriver_ScanLab_double dTimelag, const LibMCDriver_ScanLab_int64 nLaserOnShift, const LibMCDriver_ScanLab_int64 nNPrev, const LibMCDriver_ScanLab_int64 nNPost, const LibMCDriver_ScanLab_double dLimit) override;

	void SetTransformationAngle(const LibMCDriver_ScanLab_double dAngleInDegrees) override;

	void SetTransformationScale(const LibMCDriver_ScanLab_double dScaleFactor) override;

	void SetTransformationOffset(const LibMCDriver_ScanLab_int32 nOffsetX, const LibMCDriver_ScanLab_int32 nOffsetY) override;
	
	void SetTransformationMatrix(const LibMCDriver_ScanLab_double dM11, const LibMCDriver_ScanLab_double dM12, const LibMCDriver_ScanLab_double dM21, const LibMCDriver_ScanLab_double dM22) override;

	bool CheckScanheadConnection() override;

	IRTCRecording* PrepareRecording(const bool bKeepInMemory, const bool bEnableScanheadFeedback, const bool bEnableBacktransformation) override;

	bool HasRecording(const std::string& sUUID) override;

	IRTCRecording* FindRecording(const std::string& sUUID) override;

	bool ClearRecording(const std::string& sUUID) override;

	void ClearAllRecordings() override;

	void EnableTimelagCompensation(const LibMCDriver_ScanLab_uint32 nTimeLagXYInMicroseconds, const LibMCDriver_ScanLab_uint32 nTimeLagZInMicroseconds) override;

	void DisableTimelagCompensation() override;

	void EnableMarkOnTheFly2D(const LibMCDriver_ScanLab_double dScaleXInMMperEncoderSteps, const LibMCDriver_ScanLab_double dScaleYInMMperEncoderSteps) override;

	void DisableMarkOnTheFly2D() override;
	
	bool MarkOnTheFly2DIsEnabled() override; 	

	void Get2DMarkOnTheFlyPosition(LibMCDriver_ScanLab_int32& nPositionX, LibMCDriver_ScanLab_int32& nPositionY) override;

	LibMCDriver_ScanLab_uint32 CheckOnTheFlyError(const bool bFailIfError) override;

	void SetLaserOrigin(const LibMCDriver_ScanLab_double dOriginX, const LibMCDriver_ScanLab_double dOriginY) override;

	void GetLaserOrigin(LibMCDriver_ScanLab_double& dOriginX, LibMCDriver_ScanLab_double& dOriginY) override;

	void SetLaserField(const LibMCDriver_ScanLab_double dMinX, const LibMCDriver_ScanLab_double dMinY, const LibMCDriver_ScanLab_double dMaxX, const LibMCDriver_ScanLab_double dMaxY) override;

	bool GetLaserField(LibMCDriver_ScanLab_double& dMinX, LibMCDriver_ScanLab_double& dMinY, LibMCDriver_ScanLab_double& dMaxX, LibMCDriver_ScanLab_double& dMaxY) override;

	void ResetLaserField() override;

	void EnableRangeChecking() override;

	void DisableRangeChecking() override;

	void AddJumpMovement(const LibMCDriver_ScanLab_double dTargetX, const LibMCDriver_ScanLab_double dTargetY) override;

	void AddMarkMovement(const LibMCDriver_ScanLab_double dTargetX, const LibMCDriver_ScanLab_double dTargetY) override;

	void AddFreeVariable(const LibMCDriver_ScanLab_uint32 nVariableNo, const LibMCDriver_ScanLab_uint32 nValue) override;

	void AddSetPower(const LibMCDriver_ScanLab_single fPower) override;

	void AddSetAnalogOut(const LibMCDriver_ScanLab::eLaserPort eLaserPort, const LibMCDriver_ScanLab_single fOutputValue) override;

	void AddSetDigitalOut(const LibMCDriver_ScanLab::eLaserPort eLaserPort, const LibMCDriver_ScanLab_single fOutputValue) override;

	void AddSetPowerForPIDControl(const LibMCDriver_ScanLab_single fPowerInPercent) override;

	void AddSetJumpSpeed(const LibMCDriver_ScanLab_single fJumpSpeed) override;

	void AddSetMarkSpeed(const LibMCDriver_ScanLab_single fMarkSpeed) override;

	void AddTimedMarkMovement(const LibMCDriver_ScanLab_double dTargetX, const LibMCDriver_ScanLab_double dTargetY, const LibMCDriver_ScanLab_double dDuration) override;

	LibMCDriver_ScanLab_uint32 GetCurrentFreeVariable(const LibMCDriver_ScanLab_uint32 nVariableNo) override;

	LibMCDriver_ScanLab_uint32 GetTimeStamp() override;

	void StopExecution() override;

	bool LaserPowerCalibrationIsLinear() override;

	void GetLaserPowerCalibration(LibMCDriver_ScanLab_double& dLaserPowerAt0Percent, LibMCDriver_ScanLab_double& dLaserPowerAt100Percent, LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, LibMCDriver_ScanLab_uint64* pCalibrationPointsNeededCount, LibMCDriver_ScanLab::sLaserCalibrationPoint* pCalibrationPointsBuffer) override;

	void SetLinearLaserPowerCalibration(const LibMCDriver_ScanLab_double dLaserPowerAt0Percent, const LibMCDriver_ScanLab_double dLaserPowerAt100Percent) override;

	void SetPiecewiseLinearLaserPowerCalibration(const LibMCDriver_ScanLab_double dLaserPowerAt0Percent, const LibMCDriver_ScanLab_double dLaserPowerAt100Percent, const LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, const LibMCDriver_ScanLab::sLaserCalibrationPoint* pCalibrationPointsBuffer) override;

	LibMCDriver_ScanLab_double MapPowerPercentageToWatts(const LibMCDriver_ScanLab_double dLaserPowerInPercent) override;

	LibMCDriver_ScanLab_double MapPowerWattsToPercent(const LibMCDriver_ScanLab_double dLaserPowerInWatts) override;

	void SetLaserPowerPolicy(const LibMCDriver_ScanLab::eLaserPowerPolicy ePolicy) override;

	LibMCDriver_ScanLab::eLaserPowerPolicy GetLaserPowerPolicy() override;

	bool CheckBuildLaserPowerRange(LibMCEnv::PBuild pBuild, LibMCDriver_ScanLab_double & dMinPowerInWatts, LibMCDriver_ScanLab_double & dMaxPowerInWatts) override;

	void SetPiecewiseLinearDefocusCorrectionByPower(const LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, const LibMCDriver_ScanLab::sDefocusCorrectionPoint* pCalibrationPointsBuffer) override;

	void DisableDefocusCorrectionByPower() override;

	bool DefocusCorrectionByPowerIsEnabled() override;

	void GetDefocusCorrectionByPower(LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, LibMCDriver_ScanLab_uint64* pCalibrationPointsNeededCount, LibMCDriver_ScanLab::sDefocusCorrectionPoint* pCalibrationPointsBuffer) override;

	LibMCDriver_ScanLab_double MapDefocusCorrectionFromPower(const LibMCDriver_ScanLab_double dLaserPowerInWatts) override;

	void EnableSpatialLaserPowerModulation(const LibMCDriver_ScanLab::SpatialPowerModulationCallback pModulationCallback, const LibMCDriver_ScanLab_pvoid pUserData) override;

	void DisablePowerModulation() override;

	void EnableLineSubdivision(const LibMCDriver_ScanLab_double dLengthThreshold) override;

	void DisableLineSubdivision() override;

	void SetMinimumJumpDistance(const LibMCDriver_ScanLab_double dMinimumJumpDistanceInMM) override;

	LibMCDriver_ScanLab_double GetMinimumJumpDistance() override;

	void SetPowerRampStepLength(const LibMCDriver_ScanLab_double dStepLengthInMM) override;

	LibMCDriver_ScanLab_double GetPowerRampStepLength() override;

	void SetPowerRampSubdivision(const LibMCDriver_ScanLab::ePowerRampSubdivision eSubdivision, const LibMCDriver_ScanLab_double dToleranceInWatts) override;

	void GetPowerRampSubdivision(LibMCDriver_ScanLab::ePowerRampSubdivision& eSubdivision, LibMCDriver_ScanLab_double& dToleranceInWatts) override;

	LibMCDriver_ScanLab_int32 ReadMultiMCBSP(const LibMCDriver_ScanLab_uint32 nRegisterNo) override;

	IUARTConnection* CreateUARTConnection(const LibMCDriver_ScanLab_uint32 nDesiredBaudRate) override;

	void EnableScanAhead(const LibMCDriver_ScanLab_uint32 nHeadNo, const LibMCDriver_ScanLab_uint32 nTableNo) override;

	void DisableScanAhead() override;

	void ActivateScanAheadAutoDelays() override;

	void DeactivateScanAheadAutoDelays() override;

	bool ScanAheadAutoDelaysAreActivated() override;

	void SetScanAheadLaserShiftsInMicroseconds(const LibMCDriver_ScanLab_double dLaserOnShiftInMicroSeconds, const LibMCDriver_ScanLab_double dLaserOffShiftInMicroSeconds) override;

	void SetScanAheadLaserShiftsInUnits(const LibMCDriver_ScanLab_int32 nLaserOnShift, const LibMCDriver_ScanLab_int32 nLaserOffShift) override;

	void SetScanAheadLineParameters(const LibMCDriver_ScanLab_uint32 nCornerScale, const LibMCDriver_ScanLab_uint32 nEndScale, const LibMCDriver_ScanLab_uint32 nAccelerationScale) override;

	LibMCDriver_ScanLab_int32 GetRTCChannel(const LibMCDriver_ScanLab::eRTCChannelType eChannelType) override;

	LibMCDriver_ScanLab_int32 GetRTCInternalValue(const LibMCDriver_ScanLab_uint32 nInternalSignalID) override;

	void AddMicrovectorMovement(const LibMCDriver_ScanLab_uint64 nMicrovectorArrayBufferSize, const LibMCDriver_ScanLab::sMicroVector* pMicrovectorArrayBuffer) override;

	void SetMicrovectorStreamingEnabled(const bool bEnabled, const LibMCDriver_ScanLab_uint32 nMinLayerSize, const LibMCDriver_ScanLab_double dPrebufferFraction) override;

	void SetMicrovectorListSwitchingEnabled(const bool bEnabled, const LibMCDriver_ScanLab_uint32 nListCapacityLimit, const LibMCDriver_ScanLab_uint32 nTailReserve) override;

	void GetMicrovectorListSwitchingStatistics(LibMCDriver_ScanLab_uint32& nSegmentCount, LibMCDriver_ScanLab_uint32& nFallbackCount, LibMCDriver_ScanLab_uint64& nMinMargin, LibMCDriver_ScanLab_uint64& nMaxListWaitInMS) override;

	bool BeginMicrovectorStreaming(const LibMCDriver_ScanLab_uint64 nMicrovectorArrayBufferSize, const LibMCDriver_ScanLab::sMicroVector* pMicrovectorArrayBuffer) override;

	bool ContinueMicrovectorStreaming(const LibMCDriver_ScanLab_uint32 nTimeBudgetInMS) override;

	void AbortMicrovectorStreaming() override;

};


} // namespace Impl
} // namespace LibMCDriver_ScanLab

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCDRIVER_SCANLAB_RTCCONTEXT
