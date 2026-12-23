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

Abstract: This is the class declaration of the RTC4 command buffer, the RTC4 coordinate mapping and the RTC4 queue streamer.

*/


#ifndef __LIBMCDRIVER_SCANLAB_RTC4COMMANDBUFFER
#define __LIBMCDRIVER_SCANLAB_RTC4COMMANDBUFFER

#include <cstdint>
#include <cstddef>
#include <cmath>
#include <vector>
#include <atomic>

// Header only and without driver dependencies, so that amc_unittest can test it.

#define RTC4_COORDINATE_MIN -32768
#define RTC4_COORDINATE_MAX 32767

// Jump and mark speeds in bits per millisecond. The board clips other values silently.
#define RTC4_SPEED_MIN 1.0
#define RTC4_SPEED_MAX 50000.0

#define RTC4_LONGDELAY_MAXTICKS 65500
#define RTC4_TICKSPERMICROSECOND 0.1

#define RTC4_LASERONDELAY_MIN -8000
#define RTC4_LASERONDELAY_MAX 8000
#define RTC4_LASEROFFDELAY_MIN 2
#define RTC4_LASEROFFDELAY_MAX 8000

// Scanner delays in ticks of 10 microseconds.
#define RTC4_SCANNERDELAY_MAX 32767

#define RTC4_LISTQUEUE_CAPACITY 8000

// Free entries that are never used, so that a list command can never block the DLL on a full queue.
#define RTC4_LISTQUEUE_RESERVE 16

#define RTC4_ANALOGOUT_MAX 1023
#define RTC4_DIGITAL8BIT_MAX 255
#define RTC4_DIGITAL16BIT_MAX 65535

// Laser signal timing in ticks of the 8 MHz time base.
#define RTC4_LASERTIMING_TICKSPERMICROSECOND 8.0
#define RTC4_LASERTIMING_MIN 2
#define RTC4_LASERTIMING_MAX 65500
#define RTC4_LASERTIMING_TIMEBASE8MHZ 1

#define RTC4_RECORDING_SAMPLECOUNT 32768
#define RTC4_RECORDING_MAXPERIODTICKS 65535

// A list that finishes before the first status query never reports busy.
#define RTC4_COMPLETION_GRACEPERIODINMS 10

namespace LibMCDriver_ScanLab {
namespace Impl {

enum class eRTC4CommandType : uint8_t {
	JumpAbs = 0,
	MarkAbs = 1,
	JumpAbs3D = 2,
	MarkAbs3D = 3,
	SetJumpSpeed = 4,
	SetMarkSpeed = 5,
	SetLaserDelays = 6,
	SetScannerDelays = 7,
	SetLaserTiming = 8,
	WriteDA1 = 9,
	WriteDA2 = 10,
	Write8BitPort = 11,
	WriteIOPort = 12,
	LongDelay = 13,
	SetTrigger = 14
};

typedef struct _sRTC4Command {
	eRTC4CommandType m_Type;
	int32_t m_nParam1;
	int32_t m_nParam2;
	int32_t m_nParam3;
	int32_t m_nParam4;
	double m_dValue;
} sRTC4Command;

enum class eRTC4PowerChannel : uint8_t {
	AnalogOut1 = 1,
	AnalogOut2 = 2,
	Digital8Bit = 3,
	PulseWidth = 4
};

enum class eRTC4CoordinateResult : uint8_t {
	Success = 0,
	OutsideOfLaserField = 1,
	OutsideOfRange = 2,
	NoCalibration = 3
};

enum class eRTC4StreamResult : uint8_t {
	Success = 0,
	Aborted = 1,
	QueueTimeout = 2
};


/*************************************************************************************************************************
 Class declaration of CRTC4CoordinateMapping
**************************************************************************************************************************/

// Maps build plate coordinates in mm to board coordinates in bits:
// relative = point - origin, then scaling, then rotation, then the offset in mm, then bits = round (K * value).
class CRTC4CoordinateMapping
{
private:

	double m_dBitsPerMM;
	double m_dDefocusBitsPerMM;

	double m_dOriginX;
	double m_dOriginY;

	double m_dRotationInDegrees;
	double m_dScaleX;
	double m_dScaleY;
	double m_dOffsetX;
	double m_dOffsetY;

	double m_dCosRotation;
	double m_dSinRotation;

	bool m_bHasLaserField;
	double m_dFieldMinX;
	double m_dFieldMinY;
	double m_dFieldMaxX;
	double m_dFieldMaxY;

	static bool toCoordinate(double dValue, int32_t& nValue)
	{
		if (!std::isfinite(dValue))
			return false;

		double dRounded = std::round(dValue);
		if ((dRounded < (double)RTC4_COORDINATE_MIN) || (dRounded > (double)RTC4_COORDINATE_MAX))
			return false;

		nValue = (int32_t)dRounded;
		return true;
	}

public:

	CRTC4CoordinateMapping()
		: m_dBitsPerMM(0.0), m_dDefocusBitsPerMM(0.0),
		m_dOriginX(0.0), m_dOriginY(0.0),
		m_dRotationInDegrees(0.0), m_dScaleX(1.0), m_dScaleY(1.0), m_dOffsetX(0.0), m_dOffsetY(0.0),
		m_dCosRotation(1.0), m_dSinRotation(0.0),
		m_bHasLaserField(false), m_dFieldMinX(0.0), m_dFieldMinY(0.0), m_dFieldMaxX(0.0), m_dFieldMaxY(0.0)
	{
	}

	bool setBitsPerMM(double dBitsPerMM)
	{
		if (!std::isfinite(dBitsPerMM) || !(dBitsPerMM > 0.0))
			return false;
		m_dBitsPerMM = dBitsPerMM;
		return true;
	}

	double getBitsPerMM() const
	{
		return m_dBitsPerMM;
	}

	bool setDefocusBitsPerMM(double dBitsPerMM)
	{
		if (!std::isfinite(dBitsPerMM) || (dBitsPerMM == 0.0))
			return false;
		m_dDefocusBitsPerMM = dBitsPerMM;
		return true;
	}

	double getDefocusBitsPerMM() const
	{
		return m_dDefocusBitsPerMM;
	}

	void setOrigin(double dOriginX, double dOriginY)
	{
		m_dOriginX = dOriginX;
		m_dOriginY = dOriginY;
	}

	void getOrigin(double& dOriginX, double& dOriginY) const
	{
		dOriginX = m_dOriginX;
		dOriginY = m_dOriginY;
	}

	bool setTransformation(double dRotationInDegrees, double dScaleX, double dScaleY, double dOffsetX, double dOffsetY)
	{
		if (!std::isfinite(dRotationInDegrees) || !std::isfinite(dScaleX) || !std::isfinite(dScaleY) || !std::isfinite(dOffsetX) || !std::isfinite(dOffsetY))
			return false;
		if ((dScaleX == 0.0) || (dScaleY == 0.0))
			return false;

		double dRotationInRadians = dRotationInDegrees * 3.14159265358979323846 / 180.0;

		m_dRotationInDegrees = dRotationInDegrees;
		m_dScaleX = dScaleX;
		m_dScaleY = dScaleY;
		m_dOffsetX = dOffsetX;
		m_dOffsetY = dOffsetY;
		m_dCosRotation = std::cos(dRotationInRadians);
		m_dSinRotation = std::sin(dRotationInRadians);
		return true;
	}

	void getTransformation(double& dRotationInDegrees, double& dScaleX, double& dScaleY, double& dOffsetX, double& dOffsetY) const
	{
		dRotationInDegrees = m_dRotationInDegrees;
		dScaleX = m_dScaleX;
		dScaleY = m_dScaleY;
		dOffsetX = m_dOffsetX;
		dOffsetY = m_dOffsetY;
	}

	bool setLaserField(double dMinX, double dMinY, double dMaxX, double dMaxY)
	{
		if (!std::isfinite(dMinX) || !std::isfinite(dMinY) || !std::isfinite(dMaxX) || !std::isfinite(dMaxY))
			return false;
		if (!(dMaxX > dMinX) || !(dMaxY > dMinY))
			return false;

		m_bHasLaserField = true;
		m_dFieldMinX = dMinX;
		m_dFieldMinY = dMinY;
		m_dFieldMaxX = dMaxX;
		m_dFieldMaxY = dMaxY;
		return true;
	}

	void resetLaserField()
	{
		m_bHasLaserField = false;
		m_dFieldMinX = 0.0;
		m_dFieldMinY = 0.0;
		m_dFieldMaxX = 0.0;
		m_dFieldMaxY = 0.0;
	}

	bool getLaserField(double& dMinX, double& dMinY, double& dMaxX, double& dMaxY) const
	{
		dMinX = m_dFieldMinX;
		dMinY = m_dFieldMinY;
		dMaxX = m_dFieldMaxX;
		dMaxY = m_dFieldMaxY;
		return m_bHasLaserField;
	}

	eRTC4CoordinateResult mapPoint(double dX, double dY, int32_t& nX, int32_t& nY) const
	{
		if (!(m_dBitsPerMM > 0.0))
			return eRTC4CoordinateResult::NoCalibration;

		if (!std::isfinite(dX) || !std::isfinite(dY))
			return eRTC4CoordinateResult::OutsideOfRange;

		if (m_bHasLaserField) {
			if ((dX < m_dFieldMinX) || (dX > m_dFieldMaxX) || (dY < m_dFieldMinY) || (dY > m_dFieldMaxY))
				return eRTC4CoordinateResult::OutsideOfLaserField;
		}

		double dScaledX = (dX - m_dOriginX) * m_dScaleX;
		double dScaledY = (dY - m_dOriginY) * m_dScaleY;
		double dRotatedX = m_dCosRotation * dScaledX - m_dSinRotation * dScaledY;
		double dRotatedY = m_dSinRotation * dScaledX + m_dCosRotation * dScaledY;

		if (!toCoordinate((dRotatedX + m_dOffsetX) * m_dBitsPerMM, nX))
			return eRTC4CoordinateResult::OutsideOfRange;
		if (!toCoordinate((dRotatedY + m_dOffsetY) * m_dBitsPerMM, nY))
			return eRTC4CoordinateResult::OutsideOfRange;

		return eRTC4CoordinateResult::Success;
	}

	eRTC4CoordinateResult mapFocus(double dFocusInMM, int32_t& nZ) const
	{
		if (dFocusInMM == 0.0) {
			nZ = 0;
			return eRTC4CoordinateResult::Success;
		}

		if (m_dDefocusBitsPerMM == 0.0)
			return eRTC4CoordinateResult::NoCalibration;

		if (!toCoordinate(dFocusInMM * m_dDefocusBitsPerMM, nZ))
			return eRTC4CoordinateResult::OutsideOfRange;

		return eRTC4CoordinateResult::Success;
	}

	// Speeds are scaled with the mean scale of the field transformation, so that they stay correct on the build plate.
	eRTC4CoordinateResult mapSpeed(double dSpeedInMMPerSecond, double& dSpeedInBitsPerMS) const
	{
		if (!(m_dBitsPerMM > 0.0))
			return eRTC4CoordinateResult::NoCalibration;

		double dSpeed = std::abs(dSpeedInMMPerSecond) * m_dBitsPerMM * std::sqrt(std::abs(m_dScaleX * m_dScaleY)) / 1000.0;
		if (!std::isfinite(dSpeed) || (dSpeed < RTC4_SPEED_MIN) || (dSpeed > RTC4_SPEED_MAX))
			return eRTC4CoordinateResult::OutsideOfRange;

		dSpeedInBitsPerMS = dSpeed;
		return eRTC4CoordinateResult::Success;
	}

};


/*************************************************************************************************************************
 Class declaration of CRTC4CommandBuffer
**************************************************************************************************************************/

// A compiled list of RTC4 list commands. Commands that do not change the board state are suppressed.
class CRTC4CommandBuffer
{
private:

	std::vector<sRTC4Command> m_Commands;

	bool m_bUse3D;

	bool m_bHasPosition;
	int32_t m_nCurrentX;
	int32_t m_nCurrentY;
	int32_t m_nCurrentZ;
	bool m_bLastWasMark;

	bool m_bHasJumpSpeed;
	double m_dJumpSpeed;
	bool m_bHasMarkSpeed;
	double m_dMarkSpeed;

	bool m_bHasLaserTiming;
	int32_t m_nHalfPeriod;
	int32_t m_nPulse1;
	int32_t m_nPulse2;

	bool m_bHasDA1;
	int32_t m_nDA1;
	bool m_bHasDA2;
	int32_t m_nDA2;
	bool m_bHas8Bit;
	int32_t m_n8Bit;
	bool m_bHasIOPort;
	int32_t m_nIOPort;

	// Full power pulse width of the PulseWidth power channel.
	int32_t m_nFullPowerHalfPeriod;
	int32_t m_nFullPowerPulse1;
	int32_t m_nFullPowerPulse2;

	double m_dJumpDelayInMS;
	double m_dMarkDelayInMS;
	double m_dPolygonDelayInMS;
	double m_dEstimatedDurationInMS;

	void addCommand(eRTC4CommandType commandType, int32_t nParam1, int32_t nParam2 = 0, int32_t nParam3 = 0, int32_t nParam4 = 0, double dValue = 0.0)
	{
		m_Commands.push_back({ commandType, nParam1, nParam2, nParam3, nParam4, dValue });
	}

	double distanceTo(int32_t nX, int32_t nY) const
	{
		if (!m_bHasPosition)
			return 0.0;
		double dDeltaX = (double)nX - (double)m_nCurrentX;
		double dDeltaY = (double)nY - (double)m_nCurrentY;
		return std::sqrt(dDeltaX * dDeltaX + dDeltaY * dDeltaY);
	}

	static bool isValidPositionValue(int32_t nValue)
	{
		return (nValue >= RTC4_COORDINATE_MIN) && (nValue <= RTC4_COORDINATE_MAX);
	}

public:

	CRTC4CommandBuffer()
		: m_bUse3D(false), m_nFullPowerHalfPeriod(0), m_nFullPowerPulse1(0), m_nFullPowerPulse2(0),
		m_dJumpDelayInMS(0.0), m_dMarkDelayInMS(0.0), m_dPolygonDelayInMS(0.0)
	{
		clear();
	}

	// Removes all commands and forgets the board state, so that the next commands are always written.
	void clear()
	{
		m_Commands.clear();
		m_dEstimatedDurationInMS = 0.0;
		invalidateState();
	}

	void invalidateState()
	{
		m_bHasPosition = false;
		m_nCurrentX = 0;
		m_nCurrentY = 0;
		m_nCurrentZ = 0;
		m_bLastWasMark = false;
		m_bHasJumpSpeed = false;
		m_dJumpSpeed = 0.0;
		m_bHasMarkSpeed = false;
		m_dMarkSpeed = 0.0;
		m_bHasLaserTiming = false;
		m_nHalfPeriod = 0;
		m_nPulse1 = 0;
		m_nPulse2 = 0;
		m_bHasDA1 = false;
		m_nDA1 = 0;
		m_bHasDA2 = false;
		m_nDA2 = 0;
		m_bHas8Bit = false;
		m_n8Bit = 0;
		m_bHasIOPort = false;
		m_nIOPort = 0;
	}

	void setUse3D(bool bUse3D)
	{
		m_bUse3D = bUse3D;
	}

	bool getUse3D() const
	{
		return m_bUse3D;
	}

	// Returns false if a coordinate is outside of the 16 bit range or Z is non-zero without 3D.
	bool addJump(int32_t nX, int32_t nY, int32_t nZ = 0)
	{
		if (!isValidPositionValue(nX) || !isValidPositionValue(nY) || !isValidPositionValue(nZ))
			return false;
		if (!m_bUse3D && (nZ != 0))
			return false;

		if (m_bLastWasMark) {
			m_dEstimatedDurationInMS += m_dMarkDelayInMS;
			m_bLastWasMark = false;
		}

		if (m_bHasPosition && (nX == m_nCurrentX) && (nY == m_nCurrentY) && (nZ == m_nCurrentZ))
			return true;

		if (m_bHasJumpSpeed && (m_dJumpSpeed > 0.0))
			m_dEstimatedDurationInMS += distanceTo(nX, nY) / m_dJumpSpeed;
		m_dEstimatedDurationInMS += m_dJumpDelayInMS;

		if (m_bUse3D)
			addCommand(eRTC4CommandType::JumpAbs3D, nX, nY, nZ);
		else
			addCommand(eRTC4CommandType::JumpAbs, nX, nY);

		m_bHasPosition = true;
		m_nCurrentX = nX;
		m_nCurrentY = nY;
		m_nCurrentZ = nZ;
		return true;
	}

	// Returns false if a coordinate is outside of the 16 bit range or Z is non-zero without 3D.
	bool addMark(int32_t nX, int32_t nY, int32_t nZ = 0)
	{
		if (!isValidPositionValue(nX) || !isValidPositionValue(nY) || !isValidPositionValue(nZ))
			return false;
		if (!m_bUse3D && (nZ != 0))
			return false;

		if (m_bLastWasMark)
			m_dEstimatedDurationInMS += m_dPolygonDelayInMS;
		if (m_bHasMarkSpeed && (m_dMarkSpeed > 0.0))
			m_dEstimatedDurationInMS += distanceTo(nX, nY) / m_dMarkSpeed;

		if (m_bUse3D)
			addCommand(eRTC4CommandType::MarkAbs3D, nX, nY, nZ);
		else
			addCommand(eRTC4CommandType::MarkAbs, nX, nY);

		m_bHasPosition = true;
		m_nCurrentX = nX;
		m_nCurrentY = nY;
		m_nCurrentZ = nZ;
		m_bLastWasMark = true;
		return true;
	}

	bool setJumpSpeed(double dSpeedInBitsPerMS)
	{
		if (!std::isfinite(dSpeedInBitsPerMS) || (dSpeedInBitsPerMS < RTC4_SPEED_MIN) || (dSpeedInBitsPerMS > RTC4_SPEED_MAX))
			return false;
		if (m_bHasJumpSpeed && (m_dJumpSpeed == dSpeedInBitsPerMS))
			return true;

		addCommand(eRTC4CommandType::SetJumpSpeed, 0, 0, 0, 0, dSpeedInBitsPerMS);
		m_bHasJumpSpeed = true;
		m_dJumpSpeed = dSpeedInBitsPerMS;
		return true;
	}

	bool setMarkSpeed(double dSpeedInBitsPerMS)
	{
		if (!std::isfinite(dSpeedInBitsPerMS) || (dSpeedInBitsPerMS < RTC4_SPEED_MIN) || (dSpeedInBitsPerMS > RTC4_SPEED_MAX))
			return false;
		if (m_bHasMarkSpeed && (m_dMarkSpeed == dSpeedInBitsPerMS))
			return true;

		addCommand(eRTC4CommandType::SetMarkSpeed, 0, 0, 0, 0, dSpeedInBitsPerMS);
		m_bHasMarkSpeed = true;
		m_dMarkSpeed = dSpeedInBitsPerMS;
		return true;
	}

	static bool laserDelaysAreValid(int32_t nLaserOnDelay, int32_t nLaserOffDelay)
	{
		if ((nLaserOnDelay < RTC4_LASERONDELAY_MIN) || (nLaserOnDelay > RTC4_LASERONDELAY_MAX))
			return false;
		if ((nLaserOffDelay < RTC4_LASEROFFDELAY_MIN) || (nLaserOffDelay > RTC4_LASEROFFDELAY_MAX))
			return false;
		return nLaserOffDelay > nLaserOnDelay;
	}

	// Delays in microseconds.
	bool setLaserDelays(int32_t nLaserOnDelay, int32_t nLaserOffDelay)
	{
		if (!laserDelaysAreValid(nLaserOnDelay, nLaserOffDelay))
			return false;

		addCommand(eRTC4CommandType::SetLaserDelays, nLaserOnDelay, nLaserOffDelay);
		return true;
	}

	static bool scannerDelayIsValid(int32_t nDelayInTicks)
	{
		return (nDelayInTicks >= 0) && (nDelayInTicks <= RTC4_SCANNERDELAY_MAX);
	}

	// Delays in ticks of 10 microseconds.
	bool setScannerDelays(int32_t nJumpDelay, int32_t nMarkDelay, int32_t nPolygonDelay)
	{
		if (!scannerDelayIsValid(nJumpDelay) || !scannerDelayIsValid(nMarkDelay) || !scannerDelayIsValid(nPolygonDelay))
			return false;

		addCommand(eRTC4CommandType::SetScannerDelays, nJumpDelay, nMarkDelay, nPolygonDelay);
		m_dJumpDelayInMS = nJumpDelay * 0.01;
		m_dMarkDelayInMS = nMarkDelay * 0.01;
		m_dPolygonDelayInMS = nPolygonDelay * 0.01;
		return true;
	}

	static bool laserTimingIsValid(int32_t nHalfPeriod, int32_t nPulse1, int32_t nPulse2)
	{
		if ((nHalfPeriod < RTC4_LASERTIMING_MIN) || (nHalfPeriod > RTC4_LASERTIMING_MAX))
			return false;
		if ((nPulse1 < 0) || (nPulse1 > RTC4_LASERTIMING_MAX))
			return false;
		if ((nPulse2 < 0) || (nPulse2 > RTC4_LASERTIMING_MAX))
			return false;
		return true;
	}

	// Timing in ticks of the 8 MHz time base.
	bool setLaserTiming(int32_t nHalfPeriod, int32_t nPulse1, int32_t nPulse2)
	{
		if (!laserTimingIsValid(nHalfPeriod, nPulse1, nPulse2))
			return false;
		if (m_bHasLaserTiming && (m_nHalfPeriod == nHalfPeriod) && (m_nPulse1 == nPulse1) && (m_nPulse2 == nPulse2))
			return true;

		addCommand(eRTC4CommandType::SetLaserTiming, nHalfPeriod, nPulse1, nPulse2, RTC4_LASERTIMING_TIMEBASE8MHZ);
		m_bHasLaserTiming = true;
		m_nHalfPeriod = nHalfPeriod;
		m_nPulse1 = nPulse1;
		m_nPulse2 = nPulse2;
		return true;
	}

	// Sets the laser timing of 100 percent power for the PulseWidth channel.
	bool setFullPowerLaserTiming(int32_t nHalfPeriod, int32_t nPulse1, int32_t nPulse2)
	{
		if (!laserTimingIsValid(nHalfPeriod, nPulse1, nPulse2))
			return false;

		m_nFullPowerHalfPeriod = nHalfPeriod;
		m_nFullPowerPulse1 = nPulse1;
		m_nFullPowerPulse2 = nPulse2;
		return true;
	}

	bool writeAnalogOut(uint32_t nPort, int32_t nValue)
	{
		if ((nValue < 0) || (nValue > RTC4_ANALOGOUT_MAX))
			return false;

		if (nPort == 1) {
			if (m_bHasDA1 && (m_nDA1 == nValue))
				return true;
			addCommand(eRTC4CommandType::WriteDA1, nValue);
			m_bHasDA1 = true;
			m_nDA1 = nValue;
			return true;
		}

		if (nPort == 2) {
			if (m_bHasDA2 && (m_nDA2 == nValue))
				return true;
			addCommand(eRTC4CommandType::WriteDA2, nValue);
			m_bHasDA2 = true;
			m_nDA2 = nValue;
			return true;
		}

		return false;
	}

	bool write8BitPort(int32_t nValue)
	{
		if ((nValue < 0) || (nValue > RTC4_DIGITAL8BIT_MAX))
			return false;
		if (m_bHas8Bit && (m_n8Bit == nValue))
			return true;

		addCommand(eRTC4CommandType::Write8BitPort, nValue);
		m_bHas8Bit = true;
		m_n8Bit = nValue;
		return true;
	}

	bool writeIOPort(int32_t nValue)
	{
		if ((nValue < 0) || (nValue > RTC4_DIGITAL16BIT_MAX))
			return false;
		if (m_bHasIOPort && (m_nIOPort == nValue))
			return true;

		addCommand(eRTC4CommandType::WriteIOPort, nValue);
		m_bHasIOPort = true;
		m_nIOPort = nValue;
		return true;
	}

	// Power in percent, clamped to 0..100.
	bool setPower(eRTC4PowerChannel channel, double dPowerInPercent)
	{
		if (!std::isfinite(dPowerInPercent))
			return false;

		double dFactor = dPowerInPercent / 100.0;
		if (dFactor < 0.0)
			dFactor = 0.0;
		if (dFactor > 1.0)
			dFactor = 1.0;

		switch (channel) {
		case eRTC4PowerChannel::AnalogOut1:
			return writeAnalogOut(1, (int32_t)std::round(dFactor * RTC4_ANALOGOUT_MAX));
		case eRTC4PowerChannel::AnalogOut2:
			return writeAnalogOut(2, (int32_t)std::round(dFactor * RTC4_ANALOGOUT_MAX));
		case eRTC4PowerChannel::Digital8Bit:
			return write8BitPort((int32_t)std::round(dFactor * RTC4_DIGITAL8BIT_MAX));
		case eRTC4PowerChannel::PulseWidth:
			if (m_nFullPowerHalfPeriod == 0)
				return false;
			return setLaserTiming(m_nFullPowerHalfPeriod, (int32_t)std::round(dFactor * m_nFullPowerPulse1), m_nFullPowerPulse2);
		default:
			return false;
		}
	}

	// Splits delays longer than one long_delay command.
	void addLongDelay(uint64_t nDelayInTicks)
	{
		m_dEstimatedDurationInMS += (double)nDelayInTicks * 0.01;

		while (nDelayInTicks > 0) {
			uint64_t nTicks = (nDelayInTicks > RTC4_LONGDELAY_MAXTICKS) ? RTC4_LONGDELAY_MAXTICKS : nDelayInTicks;
			addCommand(eRTC4CommandType::LongDelay, (int32_t)nTicks);
			nDelayInTicks -= nTicks;
		}
	}

	static bool triggerIsValid(uint32_t nSamplePeriodInTicks, uint32_t nSignal1, uint32_t nSignal2)
	{
		if ((nSamplePeriodInTicks < 1) || (nSamplePeriodInTicks > RTC4_RECORDING_MAXPERIODTICKS))
			return false;
		return (nSignal1 <= 15) && (nSignal2 <= 15);
	}

	// The recording has to start with the first command of the list.
	bool insertTriggerAtFront(uint32_t nSamplePeriodInTicks, uint32_t nSignal1, uint32_t nSignal2)
	{
		if (!triggerIsValid(nSamplePeriodInTicks, nSignal1, nSignal2))
			return false;

		sRTC4Command command = { eRTC4CommandType::SetTrigger, (int32_t)nSamplePeriodInTicks, (int32_t)nSignal1, (int32_t)nSignal2, 0, 0.0 };
		m_Commands.insert(m_Commands.begin(), command);
		return true;
	}

	// Smallest sample period in ticks of 10 microseconds, so that 32768 samples cover the given duration.
	static uint32_t computeRecordingPeriod(double dDurationInMS)
	{
		if (!std::isfinite(dDurationInMS) || !(dDurationInMS > 0.0))
			return 1;

		double dTicks = std::ceil(dDurationInMS * 100.0 / (double)RTC4_RECORDING_SAMPLECOUNT);
		if (dTicks < 1.0)
			return 1;
		if (dTicks > (double)RTC4_RECORDING_MAXPERIODTICKS)
			return RTC4_RECORDING_MAXPERIODTICKS;
		return (uint32_t)dTicks;
	}

	static uint32_t getEntryCost(eRTC4CommandType commandType)
	{
		switch (commandType) {
		case eRTC4CommandType::SetLaserTiming:
		case eRTC4CommandType::SetTrigger:
		case eRTC4CommandType::SetLaserDelays:
		case eRTC4CommandType::SetScannerDelays:
			return 2;
		default:
			return 1;
		}
	}

	const std::vector<sRTC4Command>& getCommands() const
	{
		return m_Commands;
	}

	size_t getCommandCount() const
	{
		return m_Commands.size();
	}

	uint64_t getEntryCount() const
	{
		uint64_t nEntryCount = 0;
		for (auto& command : m_Commands)
			nEntryCount += getEntryCost(command.m_Type);
		return nEntryCount;
	}

	double getEstimatedDurationInMS() const
	{
		return m_dEstimatedDurationInMS;
	}

};


/*************************************************************************************************************************
 Class declaration of IRTC4ListSink
**************************************************************************************************************************/

// Target of the queue streamer. Implemented by the RTC4 context for the board and by CRTC4CountingSink for simulation.
class IRTC4ListSink
{
public:
	virtual ~IRTC4ListSink() {}

	virtual uint32_t getListSpace() = 0;
	virtual void writeCommand(const sRTC4Command& command) = 0;
	virtual void setEndOfList() = 0;
	virtual void getStatus(bool& bBusy, uint32_t& nPosition) = 0;
	virtual void sleepMilliseconds(uint32_t nMilliseconds) = 0;
	virtual uint64_t getTimeInMilliseconds() = 0;
};


/*************************************************************************************************************************
 Class declaration of CRTC4QueueStreamer
**************************************************************************************************************************/

// Streams commands into the circular list queue of the RTC4. A full queue blocks the DLL and no control command is
// processed while it blocks, so the free space is tracked locally and only re-read when the local budget is used up.
class CRTC4QueueStreamer
{
private:

	static eRTC4StreamResult waitForListSpace(IRTC4ListSink* pSink, uint32_t nRequiredEntries, uint32_t& nBudget, const std::atomic<bool>& bAbortFlag, uint32_t nTimeoutInMS)
	{
		uint64_t nLastProgressTime = pSink->getTimeInMilliseconds();
		uint32_t nLastSpace = 0;

		while (nBudget < nRequiredEntries + RTC4_LISTQUEUE_RESERVE) {
			if (bAbortFlag.load())
				return eRTC4StreamResult::Aborted;

			uint32_t nSpace = pSink->getListSpace();
			if (nSpace > RTC4_LISTQUEUE_CAPACITY)
				nSpace = RTC4_LISTQUEUE_CAPACITY;

			uint64_t nNow = pSink->getTimeInMilliseconds();
			if (nSpace > nLastSpace) {
				nLastProgressTime = nNow;
				nLastSpace = nSpace;
			}

			nBudget = nSpace;
			if (nBudget >= nRequiredEntries + RTC4_LISTQUEUE_RESERVE)
				break;

			if (nNow - nLastProgressTime > nTimeoutInMS)
				return eRTC4StreamResult::QueueTimeout;

			pSink->sleepMilliseconds(1);
		}

		return eRTC4StreamResult::Success;
	}

public:

	// Writes all commands and the end of list. Execution starts by itself once the queue holds enough commands, or at the end of list.
	static eRTC4StreamResult streamCommands(IRTC4ListSink* pSink, const sRTC4Command* pCommands, size_t nCommandCount, const std::atomic<bool>& bAbortFlag, uint32_t nTimeoutInMS, size_t& nWrittenCount)
	{
		nWrittenCount = 0;
		if (pSink == nullptr)
			return eRTC4StreamResult::Aborted;
		if ((pCommands == nullptr) && (nCommandCount > 0))
			return eRTC4StreamResult::Aborted;

		uint32_t nBudget = 0;

		for (size_t nIndex = 0; nIndex < nCommandCount; nIndex++) {
			auto& command = pCommands[nIndex];
			uint32_t nCost = CRTC4CommandBuffer::getEntryCost(command.m_Type);

			if (nBudget < nCost + RTC4_LISTQUEUE_RESERVE) {
				eRTC4StreamResult result = waitForListSpace(pSink, nCost, nBudget, bAbortFlag, nTimeoutInMS);
				if (result != eRTC4StreamResult::Success)
					return result;
			}
			else {
				if (bAbortFlag.load())
					return eRTC4StreamResult::Aborted;
			}

			pSink->writeCommand(command);
			nBudget -= nCost;
			nWrittenCount++;
		}

		if (nBudget < 1 + RTC4_LISTQUEUE_RESERVE) {
			eRTC4StreamResult result = waitForListSpace(pSink, 1, nBudget, bAbortFlag, nTimeoutInMS);
			if (result != eRTC4StreamResult::Success)
				return result;
		}

		pSink->setEndOfList();
		return eRTC4StreamResult::Success;
	}

	// Waits until the board has executed the list. The timeout counts from the last change of the list position.
	static eRTC4StreamResult waitForCompletion(IRTC4ListSink* pSink, const std::atomic<bool>& bAbortFlag, uint32_t nTimeoutInMS)
	{
		if (pSink == nullptr)
			return eRTC4StreamResult::Aborted;

		uint64_t nStartTime = pSink->getTimeInMilliseconds();
		uint64_t nLastProgressTime = nStartTime;
		bool bHasPosition = false;
		uint32_t nLastPosition = 0;
		bool bHasBeenBusy = false;

		while (true) {
			if (bAbortFlag.load())
				return eRTC4StreamResult::Aborted;

			bool bBusy = false;
			uint32_t nPosition = 0;
			pSink->getStatus(bBusy, nPosition);

			uint64_t nNow = pSink->getTimeInMilliseconds();
			if (!bBusy) {
				if (bHasBeenBusy || (nNow - nStartTime >= RTC4_COMPLETION_GRACEPERIODINMS))
					return eRTC4StreamResult::Success;
			}
			else {
				bHasBeenBusy = true;
			}

			if (!bHasPosition || (nPosition != nLastPosition)) {
				bHasPosition = true;
				nLastPosition = nPosition;
				nLastProgressTime = nNow;
			}

			if (nNow - nLastProgressTime > nTimeoutInMS)
				return eRTC4StreamResult::QueueTimeout;

			pSink->sleepMilliseconds(1);
		}
	}

};


/*************************************************************************************************************************
 Class declaration of CRTC4CountingSink
**************************************************************************************************************************/

// Sink of a simulated board, which executes every command instantly.
class CRTC4CountingSink : public IRTC4ListSink
{
private:
	uint64_t m_nCommandCount;
	uint64_t m_nEntryCount;
	uint64_t m_nEndOfListCount;
	uint64_t m_nTimeInMS;

public:

	CRTC4CountingSink()
		: m_nCommandCount(0), m_nEntryCount(0), m_nEndOfListCount(0), m_nTimeInMS(0)
	{
	}

	virtual ~CRTC4CountingSink()
	{
	}

	uint32_t getListSpace() override
	{
		return RTC4_LISTQUEUE_CAPACITY;
	}

	void writeCommand(const sRTC4Command& command) override
	{
		m_nCommandCount++;
		m_nEntryCount += CRTC4CommandBuffer::getEntryCost(command.m_Type);
	}

	void setEndOfList() override
	{
		m_nEndOfListCount++;
	}

	void getStatus(bool& bBusy, uint32_t& nPosition) override
	{
		bBusy = false;
		nPosition = 0;
	}

	void sleepMilliseconds(uint32_t nMilliseconds) override
	{
		m_nTimeInMS += nMilliseconds;
	}

	uint64_t getTimeInMilliseconds() override
	{
		return m_nTimeInMS;
	}

	uint64_t getCommandCount() const
	{
		return m_nCommandCount;
	}

	uint64_t getEntryCount() const
	{
		return m_nEntryCount;
	}

	uint64_t getEndOfListCount() const
	{
		return m_nEndOfListCount;
	}

};

} // namespace Impl
} // namespace LibMCDriver_ScanLab

#endif // __LIBMCDRIVER_SCANLAB_RTC4COMMANDBUFFER
