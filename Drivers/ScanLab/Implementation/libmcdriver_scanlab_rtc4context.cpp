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

Abstract: This is the class definition of CRTC4Context

*/

#include "libmcdriver_scanlab_rtc4context.hpp"
#include "libmcdriver_scanlab_interfaceexception.hpp"

// Include custom headers here.
#include <cmath>
#include <chrono>
#include <thread>
#include <set>
#include <map>

using namespace LibMCDriver_ScanLab::Impl;

#define RTC4CONTEXT_LASERPOWERPOLICY_TOLERANCEINWATTS 0.001
#define RTC4CONTEXT_MAXSEGMENTDELAYINTICKS (3600ULL * 100000ULL)

#define RTC4CONTEXT_HEXVERSION_3D_MIN 3400
#define RTC4CONTEXT_HEXVERSION_3D_MAX 3499

#define RTC4CONTEXT_HEADSTATUS_POSITIONXOK 0x0800
#define RTC4CONTEXT_HEADSTATUS_POSITIONYOK 0x1000
#define RTC4CONTEXT_HEADSTATUS_TEMPERATUREOK 0x4000
#define RTC4CONTEXT_HEADSTATUS_POWEROK 0x8000

#define RTC4CONTEXT_CORRECTION_MINSCALE 0.8
#define RTC4CONTEXT_CORRECTION_MAXSCALE 1.2
#define RTC4CONTEXT_CORRECTION_MAXROTATIONDEVIATION 10.0
#define RTC4CONTEXT_CORRECTION_MAXOFFSET 30000.0

#define RTC4CONTEXT_STANDBY_MAXTICKS 65500
#define RTC4CONTEXT_FIRSTPULSEKILLER_MAXTICKS 65500

// Disables the edge level feature of set_delay_mode.
#define RTC4CONTEXT_DELAYMODE_DEFAULTEDGELEVEL 65500

#define RTC4CONTEXT_DEFAULT_LASERONDELAY 100
#define RTC4CONTEXT_DEFAULT_LASEROFFDELAY 150
#define RTC4CONTEXT_DEFAULT_MARKDELAYINTICKS 10
#define RTC4CONTEXT_DEFAULT_JUMPDELAYINTICKS 25
#define RTC4CONTEXT_DEFAULT_POLYGONDELAYINTICKS 5


/*************************************************************************************************************************
 Class definition of CRTC4BoardSink
**************************************************************************************************************************/

namespace LibMCDriver_ScanLab {
namespace Impl {

class CRTC4BoardSink : public IRTC4ListSink
{
private:
	CScanLabRTC4SDK* m_pSDK;
	uint32_t m_nBoardNo;
	std::atomic<uint32_t>& m_nListPosition;
	std::chrono::steady_clock::time_point m_StartTime;

public:

	CRTC4BoardSink(CScanLabRTC4SDK* pSDK, uint32_t nBoardNo, std::atomic<uint32_t>& nListPosition)
		: m_pSDK(pSDK), m_nBoardNo(nBoardNo), m_nListPosition(nListPosition), m_StartTime(std::chrono::steady_clock::now())
	{
		if (pSDK == nullptr)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
	}

	virtual ~CRTC4BoardSink()
	{
	}

	uint32_t getListSpace() override
	{
		return m_pSDK->n_get_list_space(m_nBoardNo);
	}

	void writeCommand(const sRTC4Command& command) override
	{
		switch (command.m_Type) {
		case eRTC4CommandType::JumpAbs:
			m_pSDK->n_jump_abs(m_nBoardNo, command.m_nParam1, command.m_nParam2);
			break;
		case eRTC4CommandType::MarkAbs:
			m_pSDK->n_mark_abs(m_nBoardNo, command.m_nParam1, command.m_nParam2);
			break;
		case eRTC4CommandType::JumpAbs3D:
			m_pSDK->n_jump_abs_3d(m_nBoardNo, command.m_nParam1, command.m_nParam2, command.m_nParam3);
			break;
		case eRTC4CommandType::MarkAbs3D:
			m_pSDK->n_mark_abs_3d(m_nBoardNo, command.m_nParam1, command.m_nParam2, command.m_nParam3);
			break;
		case eRTC4CommandType::SetJumpSpeed:
			m_pSDK->n_set_jump_speed(m_nBoardNo, command.m_dValue);
			break;
		case eRTC4CommandType::SetMarkSpeed:
			m_pSDK->n_set_mark_speed(m_nBoardNo, command.m_dValue);
			break;
		case eRTC4CommandType::SetLaserDelays:
			m_pSDK->n_set_laser_delays(m_nBoardNo, command.m_nParam1, (uint32_t)command.m_nParam2);
			break;
		case eRTC4CommandType::SetScannerDelays:
			m_pSDK->n_set_scanner_delays(m_nBoardNo, (uint32_t)command.m_nParam1, (uint32_t)command.m_nParam2, (uint32_t)command.m_nParam3);
			break;
		case eRTC4CommandType::SetLaserTiming:
			m_pSDK->n_set_laser_timing(m_nBoardNo, (uint32_t)command.m_nParam1, (uint32_t)command.m_nParam2, (uint32_t)command.m_nParam3, (uint32_t)command.m_nParam4);
			break;
		case eRTC4CommandType::WriteDA1:
			m_pSDK->n_write_da_1_list(m_nBoardNo, (uint32_t)command.m_nParam1);
			break;
		case eRTC4CommandType::WriteDA2:
			m_pSDK->n_write_da_2_list(m_nBoardNo, (uint32_t)command.m_nParam1);
			break;
		case eRTC4CommandType::Write8BitPort:
			m_pSDK->n_write_8bit_port_list(m_nBoardNo, (uint32_t)command.m_nParam1);
			break;
		case eRTC4CommandType::WriteIOPort:
			m_pSDK->n_write_io_port_list(m_nBoardNo, (uint32_t)command.m_nParam1);
			break;
		case eRTC4CommandType::LongDelay:
			m_pSDK->n_long_delay(m_nBoardNo, (uint32_t)command.m_nParam1);
			break;
		case eRTC4CommandType::SetTrigger:
			m_pSDK->n_set_trigger(m_nBoardNo, (uint32_t)command.m_nParam1, (uint32_t)command.m_nParam2, (uint32_t)command.m_nParam3);
			break;
		default:
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM, "invalid RTC4 command type: " + std::to_string((int)command.m_Type));
		}
	}

	void setEndOfList() override
	{
		m_pSDK->n_set_end_of_list(m_nBoardNo);
	}

	void getStatus(bool& bBusy, uint32_t& nPosition) override
	{
		uint32_t nBusy = 0;
		m_pSDK->n_get_status(m_nBoardNo, nBusy, nPosition);
		bBusy = (nBusy != 0);
		m_nListPosition = nPosition;
	}

	void sleepMilliseconds(uint32_t nMilliseconds) override
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(nMilliseconds));
	}

	uint64_t getTimeInMilliseconds() override
	{
		return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - m_StartTime).count();
	}

};

}
}


/*************************************************************************************************************************
 Class definition of CRTC4Context 
**************************************************************************************************************************/

CRTC4Context::CRTC4Context(PScanLabRTC4SDK pSDK, uint32_t nBoardNo, uint32_t nLaserIndex, LibMCEnv::PDriverEnvironment pDriverEnvironment)
	: m_pSDK(pSDK), m_pDriverEnvironment(pDriverEnvironment), m_nBoardNo(nBoardNo), m_nSerialNumber(0), m_nLaserIndex(nLaserIndex),
	m_nDLLVersion(0), m_nHexVersion(0), m_nRTCVersion(0), m_bHas3DOption(false),
	m_LaserMode(eLaserMode::CO2), m_PowerOutput(eRTC4PowerOutput::AnalogOut1),
	m_nHalfPeriodInTicks(0), m_nPulseWidth1InTicks(0), m_nPulseWidth2InTicks(0),
	m_nLaserOnDelay(RTC4CONTEXT_DEFAULT_LASERONDELAY), m_nLaserOffDelay(RTC4CONTEXT_DEFAULT_LASEROFFDELAY),
	m_nMarkDelayInTicks(RTC4CONTEXT_DEFAULT_MARKDELAYINTICKS), m_nJumpDelayInTicks(RTC4CONTEXT_DEFAULT_JUMPDELAYINTICKS), m_nPolygonDelayInTicks(RTC4CONTEXT_DEFAULT_POLYGONDELAYINTICKS),
	m_bVariablePolygonDelay(false),
	m_LaserPowerPolicy(eLaserPowerPolicy::Clamp), m_dPowerRampStepLengthInMM(RTCPOWERRAMP_DEFAULT_STEPLENGTH),
	m_PowerRampSubdivision(ePowerRampSubdivision::OnPowerChange), m_dPowerRampToleranceInWatts(RTCPOWERRAMP_DEFAULT_TOLERANCEINWATTS),
	m_nQueueTimeoutInMS(RTC4CONTEXT_DEFAULT_QUEUETIMEOUTINMS),
	m_bAbortFlag(false), m_bIsExecuting(false), m_nExecutingListPosition(0),
	m_bListIsOpen(false), m_nListFocusZ(0),
	m_bRecordingEnabled(false), m_RecordingSignal1(eRTC4RecordingSignal::LaserOn), m_RecordingSignal2(eRTC4RecordingSignal::LaserOn), m_nRecordingPeriodInMicroseconds(0),
	m_bHasRecording(false), m_nRecordedPeriodInMicroseconds(0),
	m_nLastCommandCount(0), m_dLastEstimatedDurationInMS(0.0), m_dLastDurationInMS(0.0)
{
	if (pDriverEnvironment.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
	if (nBoardNo == 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4BOARDNOTFOUND, "invalid RTC4 board number: 0");

	m_pPowerMapping = std::make_shared<CRTCPowerMapping>();

	m_nHalfPeriodInTicks = (int32_t)std::round(RTC_TIMINGDEFAULT_LASERPULSEHALFPERIOD * RTC4_LASERTIMING_TICKSPERMICROSECOND);
	m_nPulseWidth1InTicks = (int32_t)std::round(RTC_TIMINGDEFAULT_LASERPULSELENGTH * RTC4_LASERTIMING_TICKSPERMICROSECOND);
	m_nPulseWidth2InTicks = m_nPulseWidth1InTicks;

	if (m_pSDK.get() != nullptr) {
		m_nDLLVersion = m_pSDK->get_dll_version();
		m_nSerialNumber = m_pSDK->n_get_serial_number_32(m_nBoardNo);
	}
	else {
		// A simulated board accepts focus values.
		m_bHas3DOption = true;
	}
}

CRTC4Context::~CRTC4Context()
{
	if (!isSimulated()) {
		try {
			m_pSDK->n_disable_laser(m_nBoardNo);
			m_pSDK->n_stop_execution(m_nBoardNo);
		}
		catch (...) {
		}
	}
}

bool CRTC4Context::isSimulated()
{
	return (m_pSDK.get() == nullptr);
}

void CRTC4Context::checkNotExecuting()
{
	if (m_bIsExecuting.load())
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4LISTALREADYOPEN, "RTC4 board is executing a list");
}

void CRTC4Context::checkListIsOpen()
{
	if (!m_bListIsOpen)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4LISTNOTOPEN);
}

std::unique_lock<std::recursive_mutex> CRTC4Context::lockIdleBoard()
{
	std::unique_lock<std::recursive_mutex> boardLock(m_BoardMutex);
	checkNotExecuting();
	return boardLock;
}

void CRTC4Context::setExecuting(bool bIsExecuting)
{
	std::lock_guard<std::recursive_mutex> boardLock(m_BoardMutex);
	if (bIsExecuting) {
		checkNotExecuting();
		m_bAbortFlag = false;
		m_nExecutingListPosition = 0;
	}
	m_bIsExecuting = bIsExecuting;
}

int32_t CRTC4Context::microsecondsToTicks(double dMicroseconds, double dTicksPerMicrosecond, int32_t nMinTicks, int32_t nMaxTicks, uint32_t nErrorCode, const std::string& sName)
{
	if (!std::isfinite(dMicroseconds))
		throw ELibMCDriver_ScanLabInterfaceException(nErrorCode, "invalid " + sName + ": " + std::to_string(dMicroseconds));

	double dTicks = std::round(dMicroseconds * dTicksPerMicrosecond);
	if ((dTicks < (double)nMinTicks) || (dTicks > (double)nMaxTicks))
		throw ELibMCDriver_ScanLabInterfaceException(nErrorCode, sName + " is out of range: " + std::to_string(dMicroseconds) + " microseconds");

	return (int32_t)dTicks;
}

void CRTC4Context::loadProgramFile(const std::string& sAbsoluteFileName)
{
	auto boardLock = lockIdleBoard();

	if (!isSimulated()) {
		int32_t nErrorCode = m_pSDK->n_load_program_file(m_nBoardNo, sAbsoluteFileName);
		if (nErrorCode != 0)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4PROGRAMFILELOADFAILED, "could not load RTC4 program file: error " + std::to_string(nErrorCode) + " (" + CScanLabRTC4SDK::getProgramFileErrorDescription(nErrorCode) + ")");

		// The circular queue has to be enabled directly after loading the program file.
		m_pSDK->n_set_list_mode(m_nBoardNo, 1);

		m_nHexVersion = m_pSDK->n_get_hex_version(m_nBoardNo);
		m_nRTCVersion = m_pSDK->n_get_rtc_version(m_nBoardNo);
		m_bHas3DOption = (m_nHexVersion >= RTC4CONTEXT_HEXVERSION_3D_MIN) && (m_nHexVersion <= RTC4CONTEXT_HEXVERSION_3D_MAX);

		m_pSDK->n_set_laser_mode(m_nBoardNo, (uint32_t)m_LaserMode);
		if (m_bVariablePolygonDelay)
			m_pSDK->n_set_delay_mode(m_nBoardNo, 1, 0, RTC4CONTEXT_DELAYMODE_DEFAULTEDGELEVEL, 0, 0);
	}
}

void CRTC4Context::mapPointOrThrow(double dX, double dY, int32_t& nX, int32_t& nY)
{
	auto result = m_CoordinateMapping.mapPoint(dX, dY, nX, nY);
	switch (result) {
	case eRTC4CoordinateResult::Success:
		return;
	case eRTC4CoordinateResult::OutsideOfLaserField:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4OUTSIDEOFLASERFIELD, "point is outside of the laser field: " + std::to_string(dX) + "/" + std::to_string(dY));
	case eRTC4CoordinateResult::NoCalibration:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCALIBRATIONFACTOR, "no RTC4 calibration factor has been set");
	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4COORDINATEOUTOFRANGE, "point is outside of the RTC4 range: " + std::to_string(dX) + "/" + std::to_string(dY));
	}
}

int32_t CRTC4Context::mapFocusOrThrow(double dFocusInMM)
{
	int32_t nZ = 0;
	auto result = m_CoordinateMapping.mapFocus(dFocusInMM, nZ);
	switch (result) {
	case eRTC4CoordinateResult::Success:
		break;
	case eRTC4CoordinateResult::NoCalibration:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDDEFOCUSFACTOR, "focus " + std::to_string(dFocusInMM) + " mm needs a defocus factor");
	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4FOCUSOUTOFRANGE, "focus is outside of the RTC4 range: " + std::to_string(dFocusInMM) + " mm");
	}

	if ((nZ != 0) && !m_bHas3DOption)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4NO3DOPTION, "focus " + std::to_string(dFocusInMM) + " mm needs the 3D program file");

	return nZ;
}

double CRTC4Context::mapSpeedOrThrow(double dSpeedInMMPerSecond)
{
	double dSpeedInBitsPerMS = 0.0;
	auto result = m_CoordinateMapping.mapSpeed(dSpeedInMMPerSecond, dSpeedInBitsPerMS);
	switch (result) {
	case eRTC4CoordinateResult::Success:
		return dSpeedInBitsPerMS;
	case eRTC4CoordinateResult::NoCalibration:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCALIBRATIONFACTOR, "no RTC4 calibration factor has been set");
	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4SPEEDOUTOFRANGE, "speed is outside of the RTC4 range: " + std::to_string(dSpeedInMMPerSecond) + " mm/s");
	}
}

double CRTC4Context::mapPowerToPercent(double dLaserPowerInWatts, const std::string& sProfileUUID)
{
	double dPowerInPercent = 0.0;
	if (!m_pPowerMapping->mapLaserPowerFromWattsToPercent(dLaserPowerInWatts, dPowerInPercent)) {
		if (m_LaserPowerPolicy == eLaserPowerPolicy::Strict) {
			double d0PercentLaserPowerInWatts = m_pPowerMapping->get0PercentLaserPowerInWatts();
			double d100PercentLaserPowerInWatts = m_pPowerMapping->get100PercentLaserPowerInWatts();
			bool bIsInRange = (dLaserPowerInWatts >= d0PercentLaserPowerInWatts - RTC4CONTEXT_LASERPOWERPOLICY_TOLERANCEINWATTS) && (dLaserPowerInWatts <= d100PercentLaserPowerInWatts + RTC4CONTEXT_LASERPOWERPOLICY_TOLERANCEINWATTS);
			if (!bIsInRange)
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_LASERPOWEROUTOFRANGE, "profile " + sProfileUUID + " has a laser power of " + std::to_string(dLaserPowerInWatts) + " W, outside of the calibrated range " + std::to_string(d0PercentLaserPowerInWatts) + " W - " + std::to_string(d100PercentLaserPowerInWatts) + " W");
		}
	}

	if (dPowerInPercent < 0.0)
		dPowerInPercent = 0.0;
	if (dPowerInPercent > 100.0)
		dPowerInPercent = 100.0;

	return dPowerInPercent;
}

eRTC4PowerChannel CRTC4Context::getPowerChannel()
{
	switch (m_PowerOutput) {
	case eRTC4PowerOutput::AnalogOut1: return eRTC4PowerChannel::AnalogOut1;
	case eRTC4PowerOutput::AnalogOut2: return eRTC4PowerChannel::AnalogOut2;
	case eRTC4PowerOutput::Digital8Bit: return eRTC4PowerChannel::Digital8Bit;
	case eRTC4PowerOutput::PulseWidth: return eRTC4PowerChannel::PulseWidth;
	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDPOWEROUTPUT, "invalid RTC4 power output: " + std::to_string((int)m_PowerOutput));
	}
}

void CRTC4Context::setPowerOrThrow(CRTC4CommandBuffer& buffer, double dPowerInPercent)
{
	if (!buffer.setPower(getPowerChannel(), dPowerInPercent))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDPOWEROUTPUT, "could not set RTC4 laser power: " + std::to_string(dPowerInPercent) + "%");
}

void CRTC4Context::beginBuffer(CRTC4CommandBuffer& buffer)
{
	buffer.clear();
	buffer.setUse3D(m_bHas3DOption);

	// Laser timing, laser delays and scanner delays are list commands on the RTC4, so every list starts with them.
	if (!buffer.setFullPowerLaserTiming(m_nHalfPeriodInTicks, m_nPulseWidth1InTicks, m_nPulseWidth2InTicks))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDLASERTIMING);
	if (!buffer.setLaserTiming(m_nHalfPeriodInTicks, m_nPulseWidth1InTicks, m_nPulseWidth2InTicks))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDLASERTIMING);
	if (!buffer.setLaserDelays(m_nLaserOnDelay, m_nLaserOffDelay))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDDELAY);
	if (!buffer.setScannerDelays(m_nJumpDelayInTicks, m_nMarkDelayInTicks, m_nPolygonDelayInTicks))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDDELAY);
}

void CRTC4Context::executeBuffer(CRTC4CommandBuffer& buffer)
{
	checkNotExecuting();

	m_bHasRecording = false;
	m_RecordedSamplesChannel1.clear();
	m_RecordedSamplesChannel2.clear();

	uint32_t nRecordingPeriodInTicks = 0;
	if (m_bRecordingEnabled) {
		if (m_nRecordingPeriodInMicroseconds > 0)
			nRecordingPeriodInTicks = m_nRecordingPeriodInMicroseconds / 10;
		else
			nRecordingPeriodInTicks = CRTC4CommandBuffer::computeRecordingPeriod(buffer.getEstimatedDurationInMS());

		if (!buffer.insertTriggerAtFront(nRecordingPeriodInTicks, (uint32_t)m_RecordingSignal1, (uint32_t)m_RecordingSignal2))
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDRECORDINGPERIOD);
	}

	m_nLastCommandCount = (uint32_t)buffer.getCommandCount();
	m_dLastEstimatedDurationInMS = buffer.getEstimatedDurationInMS();
	m_dLastDurationInMS = 0.0;

	auto startTime = std::chrono::steady_clock::now();

	setExecuting(true);

	eRTC4StreamResult result = eRTC4StreamResult::Success;
	try {
		auto& commands = buffer.getCommands();
		size_t nWrittenCount = 0;

		if (isSimulated()) {
			CRTC4CountingSink sink;
			result = CRTC4QueueStreamer::streamCommands(&sink, commands.data(), commands.size(), m_bAbortFlag, m_nQueueTimeoutInMS, nWrittenCount);
			if (result == eRTC4StreamResult::Success)
				result = CRTC4QueueStreamer::waitForCompletion(&sink, m_bAbortFlag, m_nQueueTimeoutInMS);
		}
		else {
			CRTC4BoardSink sink(m_pSDK.get(), m_nBoardNo, m_nExecutingListPosition);
			m_pSDK->n_enable_laser(m_nBoardNo);
			result = CRTC4QueueStreamer::streamCommands(&sink, commands.data(), commands.size(), m_bAbortFlag, m_nQueueTimeoutInMS, nWrittenCount);
			if (result == eRTC4StreamResult::Success)
				result = CRTC4QueueStreamer::waitForCompletion(&sink, m_bAbortFlag, m_nQueueTimeoutInMS);

			if (result != eRTC4StreamResult::Success) {
				m_pSDK->n_disable_laser(m_nBoardNo);
				m_pSDK->n_stop_execution(m_nBoardNo);
			}
		}

		m_dLastDurationInMS = (double)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - startTime).count() / 1000.0;

		if ((result == eRTC4StreamResult::Success) && m_bRecordingEnabled && !isSimulated()) {
			m_nRecordedPeriodInMicroseconds = nRecordingPeriodInTicks * 10;
			readRecording();
		}
	}
	catch (...) {
		try {
			if (!isSimulated()) {
				m_pSDK->n_disable_laser(m_nBoardNo);
				m_pSDK->n_stop_execution(m_nBoardNo);
			}
		}
		catch (...) {
		}
		setExecuting(false);
		throw;
	}

	setExecuting(false);

	switch (result) {
	case eRTC4StreamResult::Success:
		break;
	case eRTC4StreamResult::Aborted:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4EXECUTIONSTOPPED);
	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4QUEUETIMEOUT, "RTC4 list queue made no progress within " + std::to_string(m_nQueueTimeoutInMS) + " ms");
	}
}

void CRTC4Context::readRecording()
{
	uint32_t nBusy = 0;
	uint32_t nPosition = 0;
	m_pSDK->n_measurement_status(m_nBoardNo, nBusy, nPosition);

	uint32_t nSampleCount = (nBusy != 0) ? nPosition : RTC4_RECORDING_SAMPLECOUNT;
	if (nSampleCount > RTC4_RECORDING_SAMPLECOUNT)
		nSampleCount = RTC4_RECORDING_SAMPLECOUNT;

	m_RecordedSamplesChannel1.clear();
	m_RecordedSamplesChannel2.clear();

	if (nSampleCount > 0) {
		std::vector<int16_t> buffer;
		buffer.resize(nSampleCount);

		m_pSDK->n_get_waveform(m_nBoardNo, 1, nSampleCount, buffer.data());
		m_RecordedSamplesChannel1.assign(buffer.begin(), buffer.end());

		m_pSDK->n_get_waveform(m_nBoardNo, 2, nSampleCount, buffer.data());
		m_RecordedSamplesChannel2.assign(buffer.begin(), buffer.end());
	}

	m_bHasRecording = true;
}

void CRTC4Context::validateProfileModifiersOfLayer(LibMCEnv::CToolpathLayer* pLayer)
{
	if (pLayer == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	std::set<std::string> checkedProfiles;
	uint32_t nSegmentCount = pLayer->GetSegmentCount();
	for (uint32_t nSegmentIndex = 0; nSegmentIndex < nSegmentCount; nSegmentIndex++) {
		std::string sProfileUUID = pLayer->GetSegmentProfileUUID(nSegmentIndex);
		if (!checkedProfiles.insert(sProfileUUID).second)
			continue;

		int64_t nLaserIndexOfProfile = (int64_t)std::round(pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "", "laserindex", 0));
		if (nLaserIndexOfProfile != (int64_t)m_nLaserIndex)
			continue;

		resolvePowerRampSettingsOfSegment(pLayer, nSegmentIndex);

		uint32_t nModifierCount = pLayer->GetSegmentProfileModifierCount(nSegmentIndex);
		for (uint32_t nModifierIndex = 0; nModifierIndex < nModifierCount; nModifierIndex++) {
			std::string sNamespace;
			std::string sValueName;
			LibMCEnv::eToolpathProfileModificationType modificationType = LibMCEnv::eToolpathProfileModificationType::NoModification;
			LibMCEnv::eToolpathProfileModificationFactor modificationFactor = LibMCEnv::eToolpathProfileModificationFactor::Unknown;
			double dMinValue = 0.0;
			double dMaxValue = 0.0;
			pLayer->GetSegmentProfileModifierInfo(nSegmentIndex, nModifierIndex, sNamespace, sValueName, modificationType, modificationFactor, dMinValue, dMaxValue);

			if (modificationType == LibMCEnv::eToolpathProfileModificationType::NoModification)
				continue;

			std::string sAttribute = sNamespace.empty() ? sValueName : (sNamespace + ":" + sValueName);
			if (!(sNamespace.empty() && (sValueName == "laserpower")))
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_UNSUPPORTEDPROFILEMODIFIER, "profile " + sProfileUUID + " modifies " + sAttribute);

			if (modificationFactor == LibMCEnv::eToolpathProfileModificationFactor::Unknown)
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_UNSUPPORTEDPROFILEMODIFIER, "profile " + sProfileUUID + " has an unknown modification factor for " + sAttribute);

			// Every modulated value lies between the min and max value of the modifier.
			if (m_LaserPowerPolicy == eLaserPowerPolicy::Strict) {
				mapPowerToPercent(dMinValue, sProfileUUID);
				mapPowerToPercent(dMaxValue, sProfileUUID);
			}
		}
	}
}

void CRTC4Context::compileSegmentDelay(CRTC4CommandBuffer& buffer, double dWaitTimeInMicroseconds, int32_t nCustomDelayAttributeID, LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex)
{
	uint64_t nDelayInTicks = 0;
	double dTicks = std::round(dWaitTimeInMicroseconds * RTC4_TICKSPERMICROSECOND);
	if (dTicks > 0.0) {
		if (dTicks > (double)RTC4CONTEXT_MAXSEGMENTDELAYINTICKS)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SEGMENTDELAYEXCEEDSONEHOUR);
		nDelayInTicks = (uint64_t)dTicks;
	}

	if (nCustomDelayAttributeID >= 0) {
		int64_t nCustomDelayInMicroseconds = pLayer->GetSegmentIntegerAttribute(nSegmentIndex, (uint32_t)nCustomDelayAttributeID);
		if (nCustomDelayInMicroseconds >= 0)
			nDelayInTicks = (uint64_t)(nCustomDelayInMicroseconds / 10);
	}

	if (nDelayInTicks > RTC4CONTEXT_MAXSEGMENTDELAYINTICKS)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SEGMENTDELAYEXCEEDSONEHOUR);

	if (nDelayInTicks > 0)
		buffer.addLongDelay(nDelayInTicks);
}

void CRTC4Context::compilePolyline(CRTC4CommandBuffer& buffer, LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex, uint32_t nPointCount, double dUnits, double dPowerInPercent, int32_t nZ)
{
	std::vector<LibMCEnv::sPosition2D> points;
	pLayer->GetSegmentPolylineData(nSegmentIndex, points);
	if (points.size() != nPointCount)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT);

	std::vector<double> linePowersInPercent;
	if (pLayer->GetSegmentProfileTypedModificationType(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower) != LibMCEnv::eToolpathProfileModificationType::NoModification) {
		std::vector<double> linePowersInWatts;
		pLayer->EvaluateTypedPolylineProfileModifier(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower, linePowersInWatts);
		if (linePowersInWatts.size() + 1 != points.size())
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT, "polyline power count does not match line count");

		std::string sProfileUUID = pLayer->GetSegmentProfileUUID(nSegmentIndex);
		linePowersInPercent.resize(linePowersInWatts.size());
		for (size_t nLineIndex = 0; nLineIndex < linePowersInWatts.size(); nLineIndex++)
			linePowersInPercent[nLineIndex] = mapPowerToPercent(linePowersInWatts[nLineIndex], sProfileUUID);
	}

	int32_t nX = 0;
	int32_t nY = 0;
	mapPointOrThrow(points[0].m_Coordinates[0] * dUnits, points[0].m_Coordinates[1] * dUnits, nX, nY);
	if (!buffer.addJump(nX, nY, nZ))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4COORDINATEOUTOFRANGE);

	if (linePowersInPercent.empty())
		setPowerOrThrow(buffer, dPowerInPercent);

	for (size_t nPointIndex = 1; nPointIndex < points.size(); nPointIndex++) {
		if (!linePowersInPercent.empty())
			setPowerOrThrow(buffer, linePowersInPercent[nPointIndex - 1]);

		mapPointOrThrow(points[nPointIndex].m_Coordinates[0] * dUnits, points[nPointIndex].m_Coordinates[1] * dUnits, nX, nY);
		if (!buffer.addMark(nX, nY, nZ))
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4COORDINATEOUTOFRANGE);
	}
}

sRTCPowerRampSettings CRTC4Context::getPowerRampSettings()
{
	return { m_dPowerRampStepLengthInMM, (m_PowerRampSubdivision == ePowerRampSubdivision::Always), m_dPowerRampToleranceInWatts };
}

sRTCPowerRampSettings CRTC4Context::resolvePowerRampSettingsOfSegment(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex)
{
	auto profileValues = CRTCPowerRamp::readProfileValues(pLayer, nSegmentIndex);

	sRTCPowerRampSettings resolvedSettings = { 0.0, false, 0.0 };
	auto result = CRTCPowerRamp::resolveSegmentSettings(profileValues, getPowerRampSettings(), resolvedSettings);
	if (result != eRTCPowerRampOverride::Valid)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOWERRAMPINPROFILE, "profile " + pLayer->GetSegmentProfileUUID(nSegmentIndex) + " has an invalid power ramp " + CRTCPowerRamp::getOverrideErrorMessage(result, profileValues));

	return resolvedSettings;
}

void CRTC4Context::compileHatches(CRTC4CommandBuffer& buffer, LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex, uint32_t nPointCount, double dUnits, double dPowerInPercent, int32_t nZ)
{
	if (nPointCount % 2 == 1)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT);

	std::vector<LibMCEnv::sHatch2D> hatches;
	pLayer->GetSegmentHatchData(nSegmentIndex, hatches);
	if (hatches.size() != nPointCount / 2)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT);

	auto modificationType = pLayer->GetSegmentProfileTypedModificationType(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower);
	bool bHasRamps = (modificationType != LibMCEnv::eToolpathProfileModificationType::NoModification);

	std::vector<double> startPowersInWatts;
	std::vector<double> endPowersInWatts;
	std::vector<uint32_t> subInterpolationCounts;
	std::vector<LibMCEnv::sHatch2DSubInterpolationData> subInterpolationData;
	std::string sProfileUUID;
	sRTCPowerRampSettings powerRampSettings = getPowerRampSettings();

	if (bHasRamps) {
		sProfileUUID = pLayer->GetSegmentProfileUUID(nSegmentIndex);
		powerRampSettings = resolvePowerRampSettingsOfSegment(pLayer, nSegmentIndex);

		pLayer->EvaluateTypedHatchProfileModifier(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower, startPowersInWatts, endPowersInWatts);
		if ((startPowersInWatts.size() != hatches.size()) || (endPowersInWatts.size() != hatches.size()))
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT, "hatch power count does not match hatch count");

		if (modificationType == LibMCEnv::eToolpathProfileModificationType::NonlinearModification) {
			pLayer->EvaluateTypedHatchProfileInterpolation(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower, subInterpolationCounts, subInterpolationData);
			if (!subInterpolationCounts.empty() && (subInterpolationCounts.size() != hatches.size()))
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT, "hatch interpolation count does not match hatch count");
		}
	}
	else {
		setPowerOrThrow(buffer, dPowerInPercent);
	}

	std::vector<sRTCPowerRampSupportPoint> supportPoints;
	std::vector<sRTCPowerRampStep> steps;
	size_t nSubInterpolationOffset = 0;

	for (size_t nHatchIndex = 0; nHatchIndex < hatches.size(); nHatchIndex++) {
		auto& hatch = hatches[nHatchIndex];
		double dX1 = hatch.m_X1 * dUnits;
		double dY1 = hatch.m_Y1 * dUnits;
		double dX2 = hatch.m_X2 * dUnits;
		double dY2 = hatch.m_Y2 * dUnits;

		int32_t nX = 0;
		int32_t nY = 0;
		mapPointOrThrow(dX1, dY1, nX, nY);
		if (!buffer.addJump(nX, nY, nZ))
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4COORDINATEOUTOFRANGE);

		if (!bHasRamps) {
			mapPointOrThrow(dX2, dY2, nX, nY);
			if (!buffer.addMark(nX, nY, nZ))
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4COORDINATEOUTOFRANGE);
			continue;
		}

		supportPoints.clear();
		if (!subInterpolationCounts.empty()) {
			size_t nSubInterpolationCount = subInterpolationCounts[nHatchIndex];
			if (nSubInterpolationOffset + nSubInterpolationCount > subInterpolationData.size())
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT, "hatch interpolation data overflow");

			for (size_t nSubIndex = 0; nSubIndex < nSubInterpolationCount; nSubIndex++) {
				auto& subData = subInterpolationData[nSubInterpolationOffset + nSubIndex];
				supportPoints.push_back({ subData.m_Parameter, subData.m_Value });
			}
			nSubInterpolationOffset += nSubInterpolationCount;
		}

		double dDeltaX = dX2 - dX1;
		double dDeltaY = dY2 - dY1;
		double dLengthInMM = std::sqrt(dDeltaX * dDeltaX + dDeltaY * dDeltaY);

		CRTCPowerRamp::computeSteps(dLengthInMM, startPowersInWatts[nHatchIndex], endPowersInWatts[nHatchIndex], supportPoints.data(), supportPoints.size(), powerRampSettings, steps);

		for (auto& step : steps) {
			setPowerOrThrow(buffer, mapPowerToPercent(step.m_dValue, sProfileUUID));

			mapPointOrThrow(dX1 + dDeltaX * step.m_dEndParameter, dY1 + dDeltaY * step.m_dEndParameter, nX, nY);
			if (!buffer.addMark(nX, nY, nZ))
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4COORDINATEOUTOFRANGE);
		}
	}
}

void CRTC4Context::drawLayer(LibMCEnv::PToolpathLayer pLayer, const std::string& sAttributeFilterNameSpace, const std::string& sAttributeFilterName, int64_t nAttributeFilterValue)
{
	if (pLayer.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
	if (m_bListIsOpen)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4LISTALREADYOPEN);
	checkNotExecuting();

	// Before the first list command, so that a rejected layer never reaches the board.
	validateProfileModifiersOfLayer(pLayer.get());

	uint32_t nAttributeFilterID = 0;
	if ((!sAttributeFilterNameSpace.empty()) && (!sAttributeFilterName.empty()))
		nAttributeFilterID = pLayer->FindCustomSegmentAttributeID(sAttributeFilterNameSpace, sAttributeFilterName);

	int32_t nCustomPreDelayAttributeID = -1;
	int32_t nCustomPostDelayAttributeID = -1;
	if (pLayer->HasCustomSegmentAttribute("http://schemas.scanlab.com/delay/2023/01", "predelay"))
		nCustomPreDelayAttributeID = (int32_t)pLayer->FindCustomSegmentAttributeID("http://schemas.scanlab.com/delay/2023/01", "predelay");
	if (pLayer->HasCustomSegmentAttribute("http://schemas.scanlab.com/delay/2023/01", "postdelay"))
		nCustomPostDelayAttributeID = (int32_t)pLayer->FindCustomSegmentAttributeID("http://schemas.scanlab.com/delay/2023/01", "postdelay");

	double dUnits = pLayer->GetUnits();

	CRTC4CommandBuffer buffer;
	beginBuffer(buffer);

	uint32_t nSegmentCount = pLayer->GetSegmentCount();
	for (uint32_t nSegmentIndex = 0; nSegmentIndex < nSegmentCount; nSegmentIndex++) {

		LibMCEnv::eToolpathSegmentType eSegmentType;
		uint32_t nPointCount = 0;
		pLayer->GetSegmentInfo(nSegmentIndex, eSegmentType, nPointCount);

		if (nAttributeFilterID != 0) {
			if (pLayer->GetSegmentIntegerAttribute(nSegmentIndex, nAttributeFilterID) != nAttributeFilterValue)
				continue;
		}

		if (nPointCount < 2)
			continue;

		// Legacy fix: There might be 3MFs with double values as laser index (like 1.0000)
		double dLaserIndexOfSegment = pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "", "laserindex", 0);
		int64_t nLaserIndexOfSegment = (int64_t)std::round(dLaserIndexOfSegment);
		if (std::abs(dLaserIndexOfSegment - (double)nLaserIndexOfSegment) > 0.001)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SEGMENTHASINVALIDLASERINDEX, "Segment has invalid laser index: " + std::to_string(dLaserIndexOfSegment));

		if (nLaserIndexOfSegment != (int64_t)m_nLaserIndex)
			continue;

		std::string sProfileUUID = pLayer->GetSegmentProfileUUID(nSegmentIndex);

		if (pLayer->GetSegmentProfileIntegerValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "mode", 0) != 0)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4UNSUPPORTEDTOOLPATHFEATURE, "profile " + sProfileUUID + " uses sky writing");
		if (!pLayer->GetSegmentProfileValueDef(nSegmentIndex, "http://schemas.scanlab.com/gpiosequence/2025/01", "presequence", "").empty())
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4UNSUPPORTEDTOOLPATHFEATURE, "profile " + sProfileUUID + " uses a GPIO sequence");
		if (!pLayer->GetSegmentProfileValueDef(nSegmentIndex, "http://schemas.scanlab.com/gpiosequence/2025/01", "postsequence", "").empty())
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4UNSUPPORTEDTOOLPATHFEATURE, "profile " + sProfileUUID + " uses a GPIO sequence");

		double dJumpSpeedInMMPerSecond = pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::JumpSpeed);
		double dMarkSpeedInMMPerSecond = pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::Speed);
		double dPowerInWatts = pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower);
		double dFocusInMM = pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserFocus);

		double dPowerInPercent = mapPowerToPercent(dPowerInWatts, sProfileUUID);
		int32_t nZ = mapFocusOrThrow(dFocusInMM);

		if (!buffer.setJumpSpeed(mapSpeedOrThrow(dJumpSpeedInMMPerSecond)))
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4SPEEDOUTOFRANGE);
		if (!buffer.setMarkSpeed(mapSpeedOrThrow(dMarkSpeedInMMPerSecond)))
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4SPEEDOUTOFRANGE);

		double dPreWaitTimeInMicroseconds = 0.0;
		double dPostWaitTimeInMicroseconds = 0.0;
		pLayer->GetSegmentWaitTimes(nSegmentIndex, dPreWaitTimeInMicroseconds, dPostWaitTimeInMicroseconds);

		compileSegmentDelay(buffer, dPreWaitTimeInMicroseconds, nCustomPreDelayAttributeID, pLayer.get(), nSegmentIndex);

		switch (eSegmentType) {
		case LibMCEnv::eToolpathSegmentType::Polyline:
			compilePolyline(buffer, pLayer.get(), nSegmentIndex, nPointCount, dUnits, dPowerInPercent, nZ);
			break;
		case LibMCEnv::eToolpathSegmentType::Hatch:
			compileHatches(buffer, pLayer.get(), nSegmentIndex, nPointCount, dUnits, dPowerInPercent, nZ);
			break;
		default:
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4UNSUPPORTEDTOOLPATHFEATURE, "unsupported segment type: " + std::to_string((int)eSegmentType));
		}

		compileSegmentDelay(buffer, dPostWaitTimeInMicroseconds, nCustomPostDelayAttributeID, pLayer.get(), nSegmentIndex);
	}

	executeBuffer(buffer);
}

LibMCDriver_ScanLab_uint32 CRTC4Context::GetSerialNumber()
{
	return m_nSerialNumber;
}

LibMCDriver_ScanLab_uint32 CRTC4Context::GetBoardNumber()
{
	return m_nBoardNo;
}

LibMCDriver_ScanLab_uint32 CRTC4Context::GetLaserIndex()
{
	return m_nLaserIndex;
}

void CRTC4Context::GetVersions(LibMCDriver_ScanLab_uint32& nDLLVersion, LibMCDriver_ScanLab_uint32& nHexVersion, LibMCDriver_ScanLab_uint32& nRTCVersion)
{
	nDLLVersion = m_nDLLVersion;
	nHexVersion = m_nHexVersion;
	nRTCVersion = m_nRTCVersion;
}

bool CRTC4Context::Has3DOption()
{
	return m_bHas3DOption;
}

bool CRTC4Context::IsSimulated()
{
	return isSimulated();
}

void CRTC4Context::LoadCorrectionFile(const LibMCDriver_ScanLab_uint64 nCorrectionFileBufferSize, const LibMCDriver_ScanLab_uint8* pCorrectionFileBuffer, const LibMCDriver_ScanLab_uint32 nTableNumber, const LibMCDriver_ScanLab_double dScaleX, const LibMCDriver_ScanLab_double dScaleY, const LibMCDriver_ScanLab_double dRotationInDegrees, const LibMCDriver_ScanLab_double dOffsetX, const LibMCDriver_ScanLab_double dOffsetY)
{
	auto boardLock = lockIdleBoard();

	if ((nCorrectionFileBufferSize == 0) || (pCorrectionFileBuffer == nullptr))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	if ((nTableNumber < 1) || (nTableNumber > 2))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCORRECTIONTABLE, "invalid RTC4 correction table: " + std::to_string(nTableNumber));
	if ((nTableNumber == 2) && m_bHas3DOption && !isSimulated())
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCORRECTIONTABLE, "the 3D program file has only one correction table");

	if (!std::isfinite(dScaleX) || (std::abs(dScaleX) < RTC4CONTEXT_CORRECTION_MINSCALE) || (std::abs(dScaleX) > RTC4CONTEXT_CORRECTION_MAXSCALE))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCORRECTIONPARAMETERS, "invalid X scale: " + std::to_string(dScaleX));
	if (!std::isfinite(dScaleY) || (std::abs(dScaleY) < RTC4CONTEXT_CORRECTION_MINSCALE) || (std::abs(dScaleY) > RTC4CONTEXT_CORRECTION_MAXSCALE))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCORRECTIONPARAMETERS, "invalid Y scale: " + std::to_string(dScaleY));
	if (!std::isfinite(dRotationInDegrees))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCORRECTIONPARAMETERS, "invalid rotation");
	double dRotationDeviation = dRotationInDegrees - 90.0 * std::round(dRotationInDegrees / 90.0);
	if (std::abs(dRotationDeviation) > RTC4CONTEXT_CORRECTION_MAXROTATIONDEVIATION)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCORRECTIONPARAMETERS, "invalid rotation: " + std::to_string(dRotationInDegrees));
	if (!std::isfinite(dOffsetX) || (std::abs(dOffsetX) > RTC4CONTEXT_CORRECTION_MAXOFFSET))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCORRECTIONPARAMETERS, "invalid X offset: " + std::to_string(dOffsetX));
	if (!std::isfinite(dOffsetY) || (std::abs(dOffsetY) > RTC4CONTEXT_CORRECTION_MAXOFFSET))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCORRECTIONPARAMETERS, "invalid Y offset: " + std::to_string(dOffsetY));

	if (isSimulated())
		return;

	auto pWorkingDirectory = m_pDriverEnvironment->CreateWorkingDirectory();
	auto pCorrectionFile = pWorkingDirectory->StoreCustomData("cor.ctb", LibMCEnv::CInputVector<uint8_t>(pCorrectionFileBuffer, nCorrectionFileBufferSize));

	int32_t nErrorCode = m_pSDK->n_load_correction_file(m_nBoardNo, pCorrectionFile->GetAbsoluteFileName(), nTableNumber, dScaleX, dScaleY, dRotationInDegrees, dOffsetX, dOffsetY);

	pCorrectionFile = nullptr;
	pWorkingDirectory->CleanUp();

	if (nErrorCode != 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4CORRECTIONFILELOADFAILED, "could not load RTC4 correction file: error " + std::to_string(nErrorCode) + " (" + CScanLabRTC4SDK::getCorrectionFileErrorDescription(nErrorCode) + ")");

	m_pSDK->n_select_cor_table(m_nBoardNo, nTableNumber, 0);
}

void CRTC4Context::SelectCorrectionTable(const LibMCDriver_ScanLab_uint32 nTableHeadA, const LibMCDriver_ScanLab_uint32 nTableHeadB)
{
	auto boardLock = lockIdleBoard();

	if ((nTableHeadA > 2) || (nTableHeadB > 2))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCORRECTIONTABLE, "invalid RTC4 correction tables: " + std::to_string(nTableHeadA) + "/" + std::to_string(nTableHeadB));

	if (!isSimulated())
		m_pSDK->n_select_cor_table(m_nBoardNo, nTableHeadA, nTableHeadB);
}

void CRTC4Context::SetCalibrationFactor(const LibMCDriver_ScanLab_double dBitsPerMM)
{
	if (!m_CoordinateMapping.setBitsPerMM(dBitsPerMM))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDCALIBRATIONFACTOR, "invalid RTC4 calibration factor: " + std::to_string(dBitsPerMM));
}

LibMCDriver_ScanLab_double CRTC4Context::GetCalibrationFactor()
{
	return m_CoordinateMapping.getBitsPerMM();
}

void CRTC4Context::SetDefocusFactor(const LibMCDriver_ScanLab_double dBitsPerMM)
{
	if (!m_CoordinateMapping.setDefocusBitsPerMM(dBitsPerMM))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDDEFOCUSFACTOR, "invalid RTC4 defocus factor: " + std::to_string(dBitsPerMM));
}

LibMCDriver_ScanLab_double CRTC4Context::GetDefocusFactor()
{
	return m_CoordinateMapping.getDefocusBitsPerMM();
}

void CRTC4Context::SetLaserOrigin(const LibMCDriver_ScanLab_double dOriginX, const LibMCDriver_ScanLab_double dOriginY)
{
	if (!std::isfinite(dOriginX) || !std::isfinite(dOriginY))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDFIELDTRANSFORMATION, "invalid laser origin");

	m_CoordinateMapping.setOrigin(dOriginX, dOriginY);
}

void CRTC4Context::GetLaserOrigin(LibMCDriver_ScanLab_double& dOriginX, LibMCDriver_ScanLab_double& dOriginY)
{
	m_CoordinateMapping.getOrigin(dOriginX, dOriginY);
}

void CRTC4Context::SetFieldTransformation(const LibMCDriver_ScanLab_double dRotationInDegrees, const LibMCDriver_ScanLab_double dScaleX, const LibMCDriver_ScanLab_double dScaleY, const LibMCDriver_ScanLab_double dOffsetX, const LibMCDriver_ScanLab_double dOffsetY)
{
	if (!m_CoordinateMapping.setTransformation(dRotationInDegrees, dScaleX, dScaleY, dOffsetX, dOffsetY))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDFIELDTRANSFORMATION);
}

void CRTC4Context::GetFieldTransformation(LibMCDriver_ScanLab_double& dRotationInDegrees, LibMCDriver_ScanLab_double& dScaleX, LibMCDriver_ScanLab_double& dScaleY, LibMCDriver_ScanLab_double& dOffsetX, LibMCDriver_ScanLab_double& dOffsetY)
{
	m_CoordinateMapping.getTransformation(dRotationInDegrees, dScaleX, dScaleY, dOffsetX, dOffsetY);
}

void CRTC4Context::SetLaserField(const LibMCDriver_ScanLab_double dMinX, const LibMCDriver_ScanLab_double dMinY, const LibMCDriver_ScanLab_double dMaxX, const LibMCDriver_ScanLab_double dMaxY)
{
	if (!m_CoordinateMapping.setLaserField(dMinX, dMinY, dMaxX, dMaxY))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDLASERFIELD);
}

void CRTC4Context::ResetLaserField()
{
	m_CoordinateMapping.resetLaserField();
}

bool CRTC4Context::GetLaserField(LibMCDriver_ScanLab_double& dMinX, LibMCDriver_ScanLab_double& dMinY, LibMCDriver_ScanLab_double& dMaxX, LibMCDriver_ScanLab_double& dMaxY)
{
	return m_CoordinateMapping.getLaserField(dMinX, dMinY, dMaxX, dMaxY);
}

void CRTC4Context::SetLaserMode(const LibMCDriver_ScanLab::eLaserMode eLaserMode)
{
	auto boardLock = lockIdleBoard();

	switch (eLaserMode) {
	case eLaserMode::CO2:
	case eLaserMode::YAG1:
	case eLaserMode::YAG2:
	case eLaserMode::YAG3:
		break;
	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4UNSUPPORTEDLASERMODE, "laser mode is not supported by the RTC4: " + std::to_string((int)eLaserMode));
	}

	if (!isSimulated())
		m_pSDK->n_set_laser_mode(m_nBoardNo, (uint32_t)eLaserMode);

	m_LaserMode = eLaserMode;
}

LibMCDriver_ScanLab::eLaserMode CRTC4Context::GetLaserMode()
{
	return m_LaserMode;
}

void CRTC4Context::SetPowerOutput(const LibMCDriver_ScanLab::eRTC4PowerOutput ePowerOutput)
{
	switch (ePowerOutput) {
	case eRTC4PowerOutput::AnalogOut1:
	case eRTC4PowerOutput::AnalogOut2:
	case eRTC4PowerOutput::Digital8Bit:
	case eRTC4PowerOutput::PulseWidth:
		break;
	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDPOWEROUTPUT, "invalid RTC4 power output: " + std::to_string((int)ePowerOutput));
	}

	m_PowerOutput = ePowerOutput;
}

LibMCDriver_ScanLab::eRTC4PowerOutput CRTC4Context::GetPowerOutput()
{
	return m_PowerOutput;
}

void CRTC4Context::SetLaserSignalTiming(const LibMCDriver_ScanLab_double dHalfPeriodInMicroseconds, const LibMCDriver_ScanLab_double dPulseWidth1InMicroseconds, const LibMCDriver_ScanLab_double dPulseWidth2InMicroseconds)
{
	int32_t nHalfPeriod = microsecondsToTicks(dHalfPeriodInMicroseconds, RTC4_LASERTIMING_TICKSPERMICROSECOND, RTC4_LASERTIMING_MIN, RTC4_LASERTIMING_MAX, LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDLASERTIMING, "laser half period");
	int32_t nPulse1 = microsecondsToTicks(dPulseWidth1InMicroseconds, RTC4_LASERTIMING_TICKSPERMICROSECOND, 0, RTC4_LASERTIMING_MAX, LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDLASERTIMING, "laser pulse width 1");
	int32_t nPulse2 = microsecondsToTicks(dPulseWidth2InMicroseconds, RTC4_LASERTIMING_TICKSPERMICROSECOND, 0, RTC4_LASERTIMING_MAX, LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDLASERTIMING, "laser pulse width 2");

	m_nHalfPeriodInTicks = nHalfPeriod;
	m_nPulseWidth1InTicks = nPulse1;
	m_nPulseWidth2InTicks = nPulse2;
}

void CRTC4Context::GetLaserSignalTiming(LibMCDriver_ScanLab_double& dHalfPeriodInMicroseconds, LibMCDriver_ScanLab_double& dPulseWidth1InMicroseconds, LibMCDriver_ScanLab_double& dPulseWidth2InMicroseconds)
{
	dHalfPeriodInMicroseconds = m_nHalfPeriodInTicks / RTC4_LASERTIMING_TICKSPERMICROSECOND;
	dPulseWidth1InMicroseconds = m_nPulseWidth1InTicks / RTC4_LASERTIMING_TICKSPERMICROSECOND;
	dPulseWidth2InMicroseconds = m_nPulseWidth2InTicks / RTC4_LASERTIMING_TICKSPERMICROSECOND;
}

void CRTC4Context::SetStandby(const LibMCDriver_ScanLab_double dHalfPeriodInMicroseconds, const LibMCDriver_ScanLab_double dPulseWidthInMicroseconds)
{
	auto boardLock = lockIdleBoard();

	int32_t nHalfPeriod = microsecondsToTicks(dHalfPeriodInMicroseconds, RTC4_LASERTIMING_TICKSPERMICROSECOND, 0, RTC4CONTEXT_STANDBY_MAXTICKS, LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDLASERTIMING, "standby half period");
	int32_t nPulse = microsecondsToTicks(dPulseWidthInMicroseconds, RTC4_LASERTIMING_TICKSPERMICROSECOND, 0, RTC4CONTEXT_STANDBY_MAXTICKS, LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDLASERTIMING, "standby pulse width");

	if (!isSimulated())
		m_pSDK->n_set_standby(m_nBoardNo, (uint32_t)nHalfPeriod, (uint32_t)nPulse);
}

void CRTC4Context::SetFirstPulseKiller(const LibMCDriver_ScanLab_double dLengthInMicroseconds)
{
	auto boardLock = lockIdleBoard();

	int32_t nLength = microsecondsToTicks(dLengthInMicroseconds, RTC4_LASERTIMING_TICKSPERMICROSECOND, 0, RTC4CONTEXT_FIRSTPULSEKILLER_MAXTICKS, LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDLASERTIMING, "first pulse killer length");

	if (!isSimulated())
		m_pSDK->n_set_firstpulse_killer(m_nBoardNo, (uint32_t)nLength);
}

void CRTC4Context::SetDelays(const LibMCDriver_ScanLab_double dLaserOnDelayInMicroseconds, const LibMCDriver_ScanLab_double dLaserOffDelayInMicroseconds, const LibMCDriver_ScanLab_double dMarkDelayInMicroseconds, const LibMCDriver_ScanLab_double dJumpDelayInMicroseconds, const LibMCDriver_ScanLab_double dPolygonDelayInMicroseconds)
{
	int32_t nLaserOnDelay = microsecondsToTicks(dLaserOnDelayInMicroseconds, 1.0, RTC4_LASERONDELAY_MIN, RTC4_LASERONDELAY_MAX, LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDDELAY, "laser on delay");
	int32_t nLaserOffDelay = microsecondsToTicks(dLaserOffDelayInMicroseconds, 1.0, RTC4_LASEROFFDELAY_MIN, RTC4_LASEROFFDELAY_MAX, LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDDELAY, "laser off delay");
	if (!CRTC4CommandBuffer::laserDelaysAreValid(nLaserOnDelay, nLaserOffDelay))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDDELAY, "laser off delay must be larger than laser on delay");

	int32_t nMarkDelay = microsecondsToTicks(dMarkDelayInMicroseconds, RTC4_TICKSPERMICROSECOND, 0, RTC4_SCANNERDELAY_MAX, LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDDELAY, "mark delay");
	int32_t nJumpDelay = microsecondsToTicks(dJumpDelayInMicroseconds, RTC4_TICKSPERMICROSECOND, 0, RTC4_SCANNERDELAY_MAX, LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDDELAY, "jump delay");
	int32_t nPolygonDelay = microsecondsToTicks(dPolygonDelayInMicroseconds, RTC4_TICKSPERMICROSECOND, 0, RTC4_SCANNERDELAY_MAX, LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDDELAY, "polygon delay");

	m_nLaserOnDelay = nLaserOnDelay;
	m_nLaserOffDelay = nLaserOffDelay;
	m_nMarkDelayInTicks = nMarkDelay;
	m_nJumpDelayInTicks = nJumpDelay;
	m_nPolygonDelayInTicks = nPolygonDelay;
}

void CRTC4Context::GetDelays(LibMCDriver_ScanLab_double& dLaserOnDelayInMicroseconds, LibMCDriver_ScanLab_double& dLaserOffDelayInMicroseconds, LibMCDriver_ScanLab_double& dMarkDelayInMicroseconds, LibMCDriver_ScanLab_double& dJumpDelayInMicroseconds, LibMCDriver_ScanLab_double& dPolygonDelayInMicroseconds)
{
	dLaserOnDelayInMicroseconds = m_nLaserOnDelay;
	dLaserOffDelayInMicroseconds = m_nLaserOffDelay;
	dMarkDelayInMicroseconds = m_nMarkDelayInTicks / RTC4_TICKSPERMICROSECOND;
	dJumpDelayInMicroseconds = m_nJumpDelayInTicks / RTC4_TICKSPERMICROSECOND;
	dPolygonDelayInMicroseconds = m_nPolygonDelayInTicks / RTC4_TICKSPERMICROSECOND;
}

void CRTC4Context::SetVariablePolygonDelay(const bool bEnable)
{
	auto boardLock = lockIdleBoard();

	if (!isSimulated())
		m_pSDK->n_set_delay_mode(m_nBoardNo, bEnable ? 1 : 0, 0, RTC4CONTEXT_DELAYMODE_DEFAULTEDGELEVEL, 0, 0);

	m_bVariablePolygonDelay = bEnable;
}

void CRTC4Context::EnableLaser()
{
	auto boardLock = lockIdleBoard();

	if (!isSimulated())
		m_pSDK->n_enable_laser(m_nBoardNo);
}

void CRTC4Context::DisableLaser()
{
	auto boardLock = lockIdleBoard();

	if (!isSimulated())
		m_pSDK->n_disable_laser(m_nBoardNo);
}

bool CRTC4Context::LaserPowerCalibrationIsLinear()
{
	return m_pPowerMapping->getLaserPowerCalibrationIsLinear();
}

void CRTC4Context::GetLaserPowerCalibration(LibMCDriver_ScanLab_double& dLaserPowerAt0Percent, LibMCDriver_ScanLab_double& dLaserPowerAt100Percent, LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, LibMCDriver_ScanLab_uint64* pCalibrationPointsNeededCount, LibMCDriver_ScanLab::sLaserCalibrationPoint* pCalibrationPointsBuffer)
{
	dLaserPowerAt0Percent = m_pPowerMapping->get0PercentLaserPowerInWatts();
	dLaserPowerAt100Percent = m_pPowerMapping->get100PercentLaserPowerInWatts();

	auto& percentToWattTable = m_pPowerMapping->getPercentToWattTable();
	size_t nPointCount = (percentToWattTable.size() < 2) ? 0 : (percentToWattTable.size() - 2);

	if (pCalibrationPointsNeededCount != nullptr)
		*pCalibrationPointsNeededCount = nPointCount;

	if ((pCalibrationPointsBuffer != nullptr) && (nPointCount > 0)) {
		if (nCalibrationPointsBufferSize < nPointCount)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_BUFFERTOOSMALL);

		for (size_t nIndex = 0; nIndex < nPointCount; nIndex++) {
			auto& knot = percentToWattTable.at(nIndex + 1);
			pCalibrationPointsBuffer[nIndex].m_PowerSetPointInPercent = knot.x;
			pCalibrationPointsBuffer[nIndex].m_PowerOutputInWatts = knot.y;
		}
	}
}

void CRTC4Context::SetLinearLaserPowerCalibration(const LibMCDriver_ScanLab_double dLaserPowerAt0Percent, const LibMCDriver_ScanLab_double dLaserPowerAt100Percent)
{
	m_pPowerMapping->setMaxLaserPowerLinearPowerCorrection(dLaserPowerAt0Percent, dLaserPowerAt100Percent);
}

void CRTC4Context::SetPiecewiseLinearLaserPowerCalibration(const LibMCDriver_ScanLab_double dLaserPowerAt0Percent, const LibMCDriver_ScanLab_double dLaserPowerAt100Percent, const LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, const LibMCDriver_ScanLab::sLaserCalibrationPoint* pCalibrationPointsBuffer)
{
	if (nCalibrationPointsBufferSize == 0) {
		m_pPowerMapping->setMaxLaserPowerLinearPowerCorrection(dLaserPowerAt0Percent, dLaserPowerAt100Percent);
		return;
	}

	if (pCalibrationPointsBuffer == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	std::map<double, double> nonLinearPoints;
	for (uint64_t nIndex = 0; nIndex < nCalibrationPointsBufferSize; nIndex++) {
		auto pPoint = &pCalibrationPointsBuffer[nIndex];
		nonLinearPoints.insert(std::make_pair(pPoint->m_PowerSetPointInPercent, pPoint->m_PowerOutputInWatts));
	}

	m_pPowerMapping->setMaxLaserPowerNonlinearPowerCorrection(dLaserPowerAt0Percent, dLaserPowerAt100Percent, nonLinearPoints);
}

LibMCDriver_ScanLab_double CRTC4Context::MapPowerPercentageToWatts(const LibMCDriver_ScanLab_double dLaserPowerInPercent)
{
	double dLaserPowerInWatts = 0.0;
	if (!m_pPowerMapping->mapLaserPowerFromPercentToWatts(dLaserPowerInPercent, dLaserPowerInWatts))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTCONVERTLASERPOWERTOWATTS, "could not convert laser power to watts: " + std::to_string(dLaserPowerInPercent) + "%");

	return dLaserPowerInWatts;
}

void CRTC4Context::SetLaserPowerPolicy(const LibMCDriver_ScanLab::eLaserPowerPolicy ePolicy)
{
	switch (ePolicy) {
	case eLaserPowerPolicy::Strict:
	case eLaserPowerPolicy::Clamp:
		break;
	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERPOWERPOLICY, "invalid laser power policy: " + std::to_string((int)ePolicy));
	}

	m_LaserPowerPolicy = ePolicy;
}

LibMCDriver_ScanLab::eLaserPowerPolicy CRTC4Context::GetLaserPowerPolicy()
{
	return m_LaserPowerPolicy;
}

LibMCDriver_ScanLab_double CRTC4Context::MapLaserPowerToPercent(const LibMCDriver_ScanLab_double dLaserPowerInWatts)
{
	double dLaserPowerInPercent = 0.0;
	if (!m_pPowerMapping->mapLaserPowerFromWattsToPercent(dLaserPowerInWatts, dLaserPowerInPercent))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTCONVERTLASERPOWERTOPERCENT, "could not convert laser power to percent: " + std::to_string(dLaserPowerInWatts) + "W");

	return dLaserPowerInPercent;
}

void CRTC4Context::SetPowerRampStepLength(const LibMCDriver_ScanLab_double dStepLengthInMM)
{
	if (!std::isfinite(dStepLengthInMM) || !(dStepLengthInMM > 0.0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDPOWERRAMPSTEPLENGTH, "invalid power ramp step length: " + std::to_string(dStepLengthInMM));

	m_dPowerRampStepLengthInMM = dStepLengthInMM;
}

LibMCDriver_ScanLab_double CRTC4Context::GetPowerRampStepLength()
{
	return m_dPowerRampStepLengthInMM;
}

void CRTC4Context::SetPowerRampSubdivision(const LibMCDriver_ScanLab::ePowerRampSubdivision eSubdivision, const LibMCDriver_ScanLab_double dToleranceInWatts)
{
	if ((eSubdivision != ePowerRampSubdivision::OnPowerChange) && (eSubdivision != ePowerRampSubdivision::Always))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOWERRAMPSUBDIVISION, "invalid power ramp subdivision mode: " + std::to_string((int)eSubdivision));
	if (!std::isfinite(dToleranceInWatts) || (dToleranceInWatts < 0.0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOWERRAMPSUBDIVISION, "invalid power ramp tolerance: " + std::to_string(dToleranceInWatts));

	m_PowerRampSubdivision = eSubdivision;
	m_dPowerRampToleranceInWatts = dToleranceInWatts;
}

void CRTC4Context::GetPowerRampSubdivision(LibMCDriver_ScanLab::ePowerRampSubdivision& eSubdivision, LibMCDriver_ScanLab_double& dToleranceInWatts)
{
	eSubdivision = m_PowerRampSubdivision;
	dToleranceInWatts = m_dPowerRampToleranceInWatts;
}

void CRTC4Context::SetQueueTimeout(const LibMCDriver_ScanLab_uint32 nTimeoutInMilliseconds)
{
	if ((nTimeoutInMilliseconds == 0) || (nTimeoutInMilliseconds > RTC4CONTEXT_MAX_QUEUETIMEOUTINMS))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDQUEUETIMEOUT, "invalid RTC4 queue timeout: " + std::to_string(nTimeoutInMilliseconds));

	m_nQueueTimeoutInMS = nTimeoutInMilliseconds;
}

LibMCDriver_ScanLab_uint32 CRTC4Context::GetQueueTimeout()
{
	return m_nQueueTimeoutInMS;
}

void CRTC4Context::GotoXY(const LibMCDriver_ScanLab_double dX, const LibMCDriver_ScanLab_double dY)
{
	auto boardLock = lockIdleBoard();

	int32_t nX = 0;
	int32_t nY = 0;
	mapPointOrThrow(dX, dY, nX, nY);

	if (!isSimulated())
		m_pSDK->n_goto_xy(m_nBoardNo, nX, nY);
}

void CRTC4Context::WriteAnalogOut(const LibMCDriver_ScanLab_uint32 nPort, const LibMCDriver_ScanLab_double dValue)
{
	if ((nPort < 1) || (nPort > 2))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDANALOGPORT, "invalid RTC4 analog port: " + std::to_string(nPort));
	if (!std::isfinite(dValue) || (dValue < 0.0) || (dValue > 1.0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM, "invalid analog value: " + std::to_string(dValue));

	uint32_t nValue = (uint32_t)std::round(dValue * RTC4_ANALOGOUT_MAX);

	auto boardLock = lockIdleBoard();
	if (!isSimulated()) {
		if (nPort == 1)
			m_pSDK->n_write_da_1(m_nBoardNo, nValue);
		else
			m_pSDK->n_write_da_2(m_nBoardNo, nValue);
	}
}

void CRTC4Context::WriteDigitalOut(const LibMCDriver_ScanLab_uint32 nValue)
{
	if (nValue > RTC4_DIGITAL16BIT_MAX)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM, "invalid digital output value: " + std::to_string(nValue));

	auto boardLock = lockIdleBoard();
	if (!isSimulated())
		m_pSDK->n_write_io_port(m_nBoardNo, nValue);
}

LibMCDriver_ScanLab_uint32 CRTC4Context::ReadDigitalIn()
{
	auto boardLock = lockIdleBoard();
	if (isSimulated())
		return 0;

	return m_pSDK->n_read_io_port(m_nBoardNo);
}

void CRTC4Context::GetStatus(bool& bBusy, LibMCDriver_ScanLab_uint32& nPosition)
{
	std::lock_guard<std::recursive_mutex> boardLock(m_BoardMutex);

	// While a list executes, only the streaming thread calls the DLL and caches the list position.
	if (m_bIsExecuting.load()) {
		bBusy = true;
		nPosition = m_nExecutingListPosition.load();
		return;
	}

	bBusy = false;
	nPosition = 0;

	if (!isSimulated()) {
		uint32_t nBusy = 0;
		m_pSDK->n_get_status(m_nBoardNo, nBusy, nPosition);
		bBusy = (nBusy != 0);
	}
}

LibMCDriver_ScanLab_uint32 CRTC4Context::GetListSpace()
{
	auto boardLock = lockIdleBoard();
	if (isSimulated())
		return RTC4_LISTQUEUE_CAPACITY;

	return m_pSDK->n_get_list_space(m_nBoardNo);
}

sRTC4BoardStatus CRTC4Context::queryBoardStatus()
{
	sRTC4BoardStatus status = {};

	std::lock_guard<std::recursive_mutex> boardLock(m_BoardMutex);
	GetStatus(status.m_bBusy, status.m_nListPosition);
	if (m_bIsExecuting.load())
		return status;

	GetHeadStatus(1, status.m_bPositionXOK, status.m_bPositionYOK, status.m_bTemperatureOK, status.m_bPowerOK);
	GetXYPosition(status.m_nPositionX, status.m_nPositionY);
	status.m_nListSpace = GetListSpace();
	status.m_bHasIdleStatus = true;

	return status;
}

void CRTC4Context::GetHeadStatus(const LibMCDriver_ScanLab_uint32 nHead, bool& bPositionXOK, bool& bPositionYOK, bool& bTemperatureOK, bool& bPowerOK)
{
	if ((nHead < 1) || (nHead > 2))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDHEAD, "invalid RTC4 scan head: " + std::to_string(nHead));

	auto boardLock = lockIdleBoard();
	if (isSimulated()) {
		bPositionXOK = true;
		bPositionYOK = true;
		bTemperatureOK = true;
		bPowerOK = true;
		return;
	}

	uint32_t nStatus = m_pSDK->n_get_head_status(m_nBoardNo, nHead);
	bPositionXOK = (nStatus & RTC4CONTEXT_HEADSTATUS_POSITIONXOK) != 0;
	bPositionYOK = (nStatus & RTC4CONTEXT_HEADSTATUS_POSITIONYOK) != 0;
	bTemperatureOK = (nStatus & RTC4CONTEXT_HEADSTATUS_TEMPERATUREOK) != 0;
	bPowerOK = (nStatus & RTC4CONTEXT_HEADSTATUS_POWEROK) != 0;
}

void CRTC4Context::GetXYPosition(LibMCDriver_ScanLab_int32& nX, LibMCDriver_ScanLab_int32& nY)
{
	nX = 0;
	nY = 0;

	auto boardLock = lockIdleBoard();
	if (!isSimulated())
		m_pSDK->n_get_xy_pos(m_nBoardNo, nX, nY);
}

LibMCDriver_ScanLab_uint32 CRTC4Context::GetStartStopInfo()
{
	auto boardLock = lockIdleBoard();
	if (isSimulated())
		return 0;

	return m_pSDK->n_get_startstop_info(m_nBoardNo);
}

void CRTC4Context::BeginList()
{
	if (m_bListIsOpen)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4LISTALREADYOPEN);
	checkNotExecuting();

	beginBuffer(m_ListBuffer);
	m_nListFocusZ = 0;
	m_bListIsOpen = true;
}

void CRTC4Context::AddJump(const LibMCDriver_ScanLab_double dX, const LibMCDriver_ScanLab_double dY)
{
	checkListIsOpen();

	int32_t nX = 0;
	int32_t nY = 0;
	mapPointOrThrow(dX, dY, nX, nY);
	if (!m_ListBuffer.addJump(nX, nY, m_nListFocusZ))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4COORDINATEOUTOFRANGE);
}

void CRTC4Context::AddMark(const LibMCDriver_ScanLab_double dX, const LibMCDriver_ScanLab_double dY)
{
	checkListIsOpen();

	int32_t nX = 0;
	int32_t nY = 0;
	mapPointOrThrow(dX, dY, nX, nY);
	if (!m_ListBuffer.addMark(nX, nY, m_nListFocusZ))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4COORDINATEOUTOFRANGE);
}

void CRTC4Context::AddSetPower(const LibMCDriver_ScanLab_double dLaserPowerInWatts)
{
	checkListIsOpen();

	setPowerOrThrow(m_ListBuffer, mapPowerToPercent(dLaserPowerInWatts, "list"));
}

void CRTC4Context::AddSetJumpSpeed(const LibMCDriver_ScanLab_double dJumpSpeedInMMPerSecond)
{
	checkListIsOpen();

	if (!m_ListBuffer.setJumpSpeed(mapSpeedOrThrow(dJumpSpeedInMMPerSecond)))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4SPEEDOUTOFRANGE);
}

void CRTC4Context::AddSetMarkSpeed(const LibMCDriver_ScanLab_double dMarkSpeedInMMPerSecond)
{
	checkListIsOpen();

	if (!m_ListBuffer.setMarkSpeed(mapSpeedOrThrow(dMarkSpeedInMMPerSecond)))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4SPEEDOUTOFRANGE);
}

void CRTC4Context::AddSetFocus(const LibMCDriver_ScanLab_double dFocusInMM)
{
	checkListIsOpen();

	m_nListFocusZ = mapFocusOrThrow(dFocusInMM);
}

void CRTC4Context::AddDelay(const LibMCDriver_ScanLab_double dDelayInMicroseconds)
{
	checkListIsOpen();

	if (!std::isfinite(dDelayInMicroseconds) || (dDelayInMicroseconds < 0.0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDDELAY, "invalid delay: " + std::to_string(dDelayInMicroseconds));

	double dTicks = std::round(dDelayInMicroseconds * RTC4_TICKSPERMICROSECOND);
	if (dTicks > (double)RTC4CONTEXT_MAXSEGMENTDELAYINTICKS)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SEGMENTDELAYEXCEEDSONEHOUR);

	m_ListBuffer.addLongDelay((uint64_t)dTicks);
}

void CRTC4Context::AddSetDigitalOut(const LibMCDriver_ScanLab_uint32 nValue)
{
	checkListIsOpen();

	if ((nValue > RTC4_DIGITAL16BIT_MAX) || !m_ListBuffer.writeIOPort((int32_t)nValue))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM, "invalid digital output value: " + std::to_string(nValue));
}

void CRTC4Context::AddSetAnalogOut(const LibMCDriver_ScanLab_uint32 nPort, const LibMCDriver_ScanLab_double dValue)
{
	checkListIsOpen();

	if ((nPort < 1) || (nPort > 2))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDANALOGPORT, "invalid RTC4 analog port: " + std::to_string(nPort));
	if (!std::isfinite(dValue) || (dValue < 0.0) || (dValue > 1.0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM, "invalid analog value: " + std::to_string(dValue));

	if (!m_ListBuffer.writeAnalogOut(nPort, (int32_t)std::round(dValue * RTC4_ANALOGOUT_MAX)))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
}

LibMCDriver_ScanLab_uint32 CRTC4Context::GetListCommandCount()
{
	checkListIsOpen();

	return (uint32_t)m_ListBuffer.getCommandCount();
}

void CRTC4Context::ExecuteListAndWait()
{
	checkListIsOpen();

	m_bListIsOpen = false;
	try {
		executeBuffer(m_ListBuffer);
	}
	catch (...) {
		m_ListBuffer.clear();
		throw;
	}

	m_ListBuffer.clear();
}

void CRTC4Context::Stop()
{
	std::lock_guard<std::recursive_mutex> boardLock(m_BoardMutex);
	m_bAbortFlag = true;

	// A running list is stopped by the streaming thread, so that the DLL is not called from two threads at once.
	if (!m_bIsExecuting.load() && !isSimulated()) {
		m_pSDK->n_disable_laser(m_nBoardNo);
		m_pSDK->n_stop_execution(m_nBoardNo);
	}
}

void CRTC4Context::EnableLayerRecording(const LibMCDriver_ScanLab::eRTC4RecordingSignal eSignal1, const LibMCDriver_ScanLab::eRTC4RecordingSignal eSignal2, const LibMCDriver_ScanLab_uint32 nSamplePeriodInMicroseconds)
{
	if (((uint32_t)eSignal1 > 15) || ((uint32_t)eSignal2 > 15))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM, "invalid RTC4 recording signal");

	if (nSamplePeriodInMicroseconds != 0) {
		if ((nSamplePeriodInMicroseconds % 10 != 0) || (nSamplePeriodInMicroseconds / 10 > RTC4_RECORDING_MAXPERIODTICKS))
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDRECORDINGPERIOD, "invalid RTC4 recording period: " + std::to_string(nSamplePeriodInMicroseconds) + " microseconds");
	}

	m_RecordingSignal1 = eSignal1;
	m_RecordingSignal2 = eSignal2;
	m_nRecordingPeriodInMicroseconds = nSamplePeriodInMicroseconds;
	m_bRecordingEnabled = true;
}

void CRTC4Context::DisableLayerRecording()
{
	m_bRecordingEnabled = false;
}

bool CRTC4Context::HasRecording()
{
	return m_bHasRecording;
}

LibMCDriver_ScanLab_uint32 CRTC4Context::GetRecordingSamplePeriod()
{
	if (!m_bHasRecording)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4NORECORDINGAVAILABLE);

	return m_nRecordedPeriodInMicroseconds;
}

void CRTC4Context::GetRecordedSamples(const LibMCDriver_ScanLab_uint32 nChannel, LibMCDriver_ScanLab_uint64 nSamplesBufferSize, LibMCDriver_ScanLab_uint64* pSamplesNeededCount, LibMCDriver_ScanLab_int32* pSamplesBuffer)
{
	if (!m_bHasRecording)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4NORECORDINGAVAILABLE);
	if ((nChannel < 1) || (nChannel > 2))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDRECORDINGCHANNEL, "invalid RTC4 recording channel: " + std::to_string(nChannel));

	auto& samples = (nChannel == 1) ? m_RecordedSamplesChannel1 : m_RecordedSamplesChannel2;

	if (pSamplesNeededCount != nullptr)
		*pSamplesNeededCount = samples.size();

	if (pSamplesBuffer != nullptr) {
		if (nSamplesBufferSize < samples.size())
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_BUFFERTOOSMALL);

		for (size_t nIndex = 0; nIndex < samples.size(); nIndex++)
			pSamplesBuffer[nIndex] = samples[nIndex];
	}
}

void CRTC4Context::AddRecordingToDataTable(const LibMCDriver_ScanLab_uint32 nChannel, LibMCEnv::PDataTable pDataTable, const std::string& sColumnIdentifier, const std::string& sColumnDescription)
{
	if (pDataTable.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
	if (!m_bHasRecording)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4NORECORDINGAVAILABLE);
	if ((nChannel < 1) || (nChannel > 2))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4INVALIDRECORDINGCHANNEL, "invalid RTC4 recording channel: " + std::to_string(nChannel));

	auto& samples = (nChannel == 1) ? m_RecordedSamplesChannel1 : m_RecordedSamplesChannel2;

	pDataTable->AddColumn(sColumnIdentifier, sColumnDescription, LibMCEnv::eDataTableColumnType::Int32Column);
	if (!samples.empty())
		pDataTable->SetInt32ColumnValues(sColumnIdentifier, samples);
}

void CRTC4Context::GetLastLayerStatistics(LibMCDriver_ScanLab_uint32& nCommandCount, LibMCDriver_ScanLab_double& dEstimatedDurationInMilliseconds, LibMCDriver_ScanLab_double& dDurationInMilliseconds)
{
	nCommandCount = m_nLastCommandCount;
	dEstimatedDurationInMilliseconds = m_dLastEstimatedDurationInMS;
	dDurationInMilliseconds = m_dLastDurationInMS;
}
