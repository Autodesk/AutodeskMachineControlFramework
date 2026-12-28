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


#ifndef __AMCTEST_UNITTEST_SCANLAB_RTC4COMMANDBUFFER
#define __AMCTEST_UNITTEST_SCANLAB_RTC4COMMANDBUFFER


#include "amc_unittests.hpp"
#include "Drivers/ScanLab/Implementation/libmcdriver_scanlab_rtc4commandbuffer.hpp"

#include <cmath>
#include <atomic>


namespace AMCUnitTest {

	// Simulates the circular list queue of an RTC4 board, which executes a fixed number of entries per millisecond.
	class CUnitTestRTC4QueueSink : public LibMCDriver_ScanLab::Impl::IRTC4ListSink {
	public:
		uint32_t m_nUsedEntries = 0;
		uint32_t m_nEntriesPerMillisecond = 0;
		uint32_t m_nBusyPolls = 0;
		bool m_bAdvancePosition = true;
		uint32_t m_nPosition = 0;
		uint64_t m_nTimeInMS = 0;
		uint64_t m_nSpaceQueries = 0;
		uint64_t m_nWrittenCommands = 0;
		uint64_t m_nEndOfListCount = 0;
		bool m_bQueueOverflow = false;

		uint32_t getListSpace() override
		{
			m_nSpaceQueries++;
			return RTC4_LISTQUEUE_CAPACITY - m_nUsedEntries;
		}

		void writeCommand(const LibMCDriver_ScanLab::Impl::sRTC4Command& command) override
		{
			uint32_t nCost = LibMCDriver_ScanLab::Impl::CRTC4CommandBuffer::getEntryCost(command.m_Type);
			if (RTC4_LISTQUEUE_CAPACITY - m_nUsedEntries < nCost + RTC4_LISTQUEUE_RESERVE)
				m_bQueueOverflow = true;
			m_nUsedEntries += nCost;
			m_nWrittenCommands++;
		}

		void setEndOfList() override
		{
			if (m_nUsedEntries >= RTC4_LISTQUEUE_CAPACITY)
				m_bQueueOverflow = true;
			m_nUsedEntries++;
			m_nEndOfListCount++;
		}

		void getStatus(bool& bBusy, uint32_t& nPosition) override
		{
			bBusy = (m_nBusyPolls > 0);
			if (bBusy) {
				m_nBusyPolls--;
				if (m_bAdvancePosition)
					m_nPosition++;
			}
			nPosition = m_nPosition;
		}

		void sleepMilliseconds(uint32_t nMilliseconds) override
		{
			m_nTimeInMS += nMilliseconds;
			uint64_t nExecuted = (uint64_t)m_nEntriesPerMillisecond * nMilliseconds;
			m_nUsedEntries = (nExecuted >= m_nUsedEntries) ? 0 : (m_nUsedEntries - (uint32_t)nExecuted);
		}

		uint64_t getTimeInMilliseconds() override
		{
			return m_nTimeInMS;
		}
	};

	// Unlike the capacity model above, keep the exact order accepted by the transport.
	class CRecordingRTC4Sink : public LibMCDriver_ScanLab::Impl::IRTC4ListSink {
	public:
		struct Disconnected : std::runtime_error {
			Disconnected() : std::runtime_error("Simulated RTC4 disconnect") {}
		};
		std::vector<LibMCDriver_ScanLab::Impl::sRTC4Command> commands;
		size_t disconnectAt = SIZE_MAX;
		uint32_t listSpace = RTC4_LISTQUEUE_CAPACITY;
		uint32_t ends = 0;
		uint64_t now = 0;

		uint32_t getListSpace() override { return listSpace; }
		void writeCommand(const LibMCDriver_ScanLab::Impl::sRTC4Command& command) override
		{
			if (commands.size() == disconnectAt)
				throw Disconnected();
			commands.push_back(command);
		}
		void setEndOfList() override { ++ends; }
		void getStatus(bool& busy, uint32_t& position) override { busy = false; position = 0; }
		uint64_t getTimeInMilliseconds() override { return now; }
		void sleepMilliseconds(uint32_t ms) override { now += ms; }
	};

	class CUnitTestGroup_ScanLab_RTC4CommandBuffer : public CUnitTestGroup {
	public:

		std::string getTestGroupName() override {
			return "ScanLab_RTC4CommandBuffer";
		}

		void registerTests() override {
			registerTest("CoordinateMapping", "Build plate coordinates are mapped through origin, scaling, rotation, offset and calibration", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testCoordinateMapping, this));
			registerTest("CoordinateLimits", "Coordinates outside of the laser field or the 16 bit range are rejected", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testCoordinateLimits, this));
			registerTest("FocusAndSpeedMapping", "Focus and speeds are mapped and range checked", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testFocusAndSpeedMapping, this));
			registerTest("CommandSuppression", "Commands that do not change the board state are suppressed", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testCommandSuppression, this));
			registerTest("PowerChannels", "Laser power is written to the configured output", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testPowerChannels, this));
			registerTest("ThreeDimensional", "Focus needs 3D commands", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testThreeDimensional, this));
			registerTest("LongDelay", "Long delays are split into long_delay commands", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testLongDelay, this));
			registerTest("Validation", "Delays and laser timing outside of the RTC4 ranges are rejected", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testValidation, this));
			registerTest("Recording", "The trigger is the first command and the sample period covers the layer", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testRecording, this));
			registerTest("EstimatedDuration", "The duration estimate includes travel and delays", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testEstimatedDuration, this));
			registerTest("StreamLargeList", "A list larger than the queue is streamed without overflowing it", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testStreamLargeList, this));
			registerTest("StreamTimeout", "A queue without progress times out", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testStreamTimeout, this));
			registerTest("StreamAbort", "The abort flag stops streaming and waiting", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testStreamAbort, this));
			registerTest("WaitForCompletion", "Waiting ends when the board is idle and times out without progress", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testWaitForCompletion, this));
			registerTest("CountingSink", "The simulation sink consumes every command", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_ScanLab_RTC4CommandBuffer::testCountingSink, this));
			registerTest("RecordedSequence", "Verify ordering and suppression at the transport boundary", eUnitTestCategory::utMandatoryPass, [this]() { testRecordedSequence(); });
			registerTest("InterruptedSequence", "Timeout and disconnect must not commit a partial list", eUnitTestCategory::utMandatoryPass, [this]() { testInterruptedSequence(); });
		}

		void initializeTests() override {
		}

	private:

		typedef LibMCDriver_ScanLab::Impl::CRTC4CoordinateMapping CMapping;
		typedef LibMCDriver_ScanLab::Impl::CRTC4CommandBuffer CBuffer;
		typedef LibMCDriver_ScanLab::Impl::CRTC4QueueStreamer CStreamer;
		typedef LibMCDriver_ScanLab::Impl::CRTC4CountingSink CCountingSink;
		typedef LibMCDriver_ScanLab::Impl::eRTC4CoordinateResult eResult;
		typedef LibMCDriver_ScanLab::Impl::eRTC4CommandType eCommand;
		typedef LibMCDriver_ScanLab::Impl::eRTC4PowerChannel eChannel;
		typedef LibMCDriver_ScanLab::Impl::eRTC4StreamResult eStream;

		eStream sendSequence(CRecordingRTC4Sink& sink, size_t& written)
		{
			CBuffer buffer;
			assertTrue(buffer.setMarkSpeed(500.0));
			assertTrue(buffer.setMarkSpeed(500.0));
			assertTrue(buffer.addJump(10, 20));
			assertTrue(buffer.addJump(10, 20));
			assertTrue(buffer.addMark(30, 40));
			assertTrue(buffer.addMark(30, 40)); // A stationary mark is still significant.
			const auto& commands = buffer.getCommands();
			const std::atomic<bool> abort{false};
			return CStreamer::streamCommands(&sink, commands.data(), commands.size(), abort, 5, written);
		}

		void testRecordedSequence()
		{
			CRecordingRTC4Sink sink;
			size_t written = 0;
			assertTrue(sendSequence(sink, written) == eStream::Success);
			assertTrue(written == 4 && sink.commands.size() == 4 && sink.ends == 1);
			assertTrue(sink.commands.at(0).m_Type == eCommand::SetMarkSpeed);
			assertTrue(sink.commands.at(1).m_Type == eCommand::JumpAbs && sink.commands.at(1).m_nParam1 == 10);
			for (size_t i : {2, 3})
				assertTrue(sink.commands.at(i).m_Type == eCommand::MarkAbs && sink.commands.at(i).m_nParam2 == 40);
		}

		void testInterruptedSequence()
		{
			CRecordingRTC4Sink blocked;
			blocked.listSpace = 0;
			size_t written = 0;
			assertTrue(sendSequence(blocked, written) == eStream::QueueTimeout);
			assertTrue(blocked.now == 6 && written == 0 && blocked.commands.empty() && blocked.ends == 0);

			CRecordingRTC4Sink lost;
			lost.disconnectAt = 2;
			try {
				sendSequence(lost, written);
				assertTrue(false, "Disconnect was swallowed");
			}
			catch (const CRecordingRTC4Sink::Disconnected&) {
				assertTrue(written == 2 && lost.commands.size() == 2 && lost.ends == 0);
				assertTrue(lost.commands.at(1).m_Type == eCommand::JumpAbs);
			}
		}

		bool nearlyEqual(const double a, const double b, const double epsilon = 1.0e-9)
		{
			return std::abs(a - b) < epsilon;
		}

		void assertCommand(const CBuffer& buffer, size_t nIndex, eCommand commandType, int32_t nParam1, const std::string& sContext)
		{
			auto& commands = buffer.getCommands();
			assertTrue(nIndex < commands.size(), sContext + ": command exists");
			assertTrue(commands[nIndex].m_Type == commandType, sContext + ": command type");
			assertIntegerRange(commands[nIndex].m_nParam1, nParam1, nParam1, sContext + ": first parameter");
		}

		void fillBuffer(CBuffer& buffer, uint32_t nMarkCount)
		{
			assertTrue(buffer.setJumpSpeed(1000.0));
			assertTrue(buffer.setMarkSpeed(500.0));
			for (uint32_t nIndex = 0; nIndex < nMarkCount; nIndex++) {
				int32_t nX = (int32_t)(nIndex % 2000);
				assertTrue(buffer.addMark(nX, (int32_t)(nIndex % 7)));
			}
		}

		void testCoordinateMapping()
		{
			CMapping mapping;
			int32_t nX = 0;
			int32_t nY = 0;
			assertTrue(mapping.mapPoint(0.0, 0.0, nX, nY) == eResult::NoCalibration, "no calibration factor");

			assertTrue(mapping.setBitsPerMM(1000.0));
			assertTrue(mapping.mapPoint(1.0, -2.0, nX, nY) == eResult::Success);
			assertIntegerRange(nX, 1000, 1000, "x without transformation");
			assertIntegerRange(nY, -2000, -2000, "y without transformation");

			mapping.setOrigin(10.0, 20.0);
			assertTrue(mapping.mapPoint(11.0, 20.0, nX, nY) == eResult::Success);
			assertIntegerRange(nX, 1000, 1000, "x relative to origin");
			assertIntegerRange(nY, 0, 0, "y relative to origin");

			assertTrue(mapping.setTransformation(90.0, 1.0, 1.0, 0.0, 0.0));
			assertTrue(mapping.mapPoint(11.0, 20.0, nX, nY) == eResult::Success);
			assertIntegerRange(nX, 0, 0, "x after rotation");
			assertIntegerRange(nY, 1000, 1000, "y after rotation");

			// Scaling first, then rotation, then the offset in mm.
			assertTrue(mapping.setTransformation(90.0, 2.0, 1.0, 0.5, 0.0));
			assertTrue(mapping.mapPoint(11.0, 20.0, nX, nY) == eResult::Success);
			assertIntegerRange(nX, 500, 500, "x after scaling, rotation and offset");
			assertIntegerRange(nY, 2000, 2000, "y after scaling, rotation and offset");

			assertTrue(mapping.setTransformation(0.0, 1.0, 1.0, 0.0, 0.0));
			assertTrue(mapping.mapPoint(10.0004, 19.9996, nX, nY) == eResult::Success);
			assertIntegerRange(nX, 0, 0, "x is rounded");
			assertIntegerRange(nY, 0, 0, "y is rounded");
			assertTrue(mapping.mapPoint(10.0006, 19.9994, nX, nY) == eResult::Success);
			assertIntegerRange(nX, 1, 1, "x is rounded up");
			assertIntegerRange(nY, -1, -1, "y is rounded down");

			assertFalse(mapping.setBitsPerMM(0.0), "zero calibration");
			assertFalse(mapping.setBitsPerMM(-5.0), "negative calibration");
			assertFalse(mapping.setBitsPerMM(NAN), "NaN calibration");
			assertFalse(mapping.setTransformation(0.0, 0.0, 1.0, 0.0, 0.0), "zero scale");
			assertTrue(nearlyEqual(mapping.getBitsPerMM(), 1000.0), "failed setters keep the calibration");
		}

		void testCoordinateLimits()
		{
			CMapping mapping;
			int32_t nX = 0;
			int32_t nY = 0;
			assertTrue(mapping.setBitsPerMM(1000.0));

			assertTrue(mapping.mapPoint(32.767, -32.768, nX, nY) == eResult::Success, "range boundary");
			assertIntegerRange(nX, 32767, 32767);
			assertIntegerRange(nY, -32768, -32768);
			assertTrue(mapping.mapPoint(32.768, 0.0, nX, nY) == eResult::OutsideOfRange, "above range");
			assertTrue(mapping.mapPoint(0.0, -32.769, nX, nY) == eResult::OutsideOfRange, "below range");
			assertTrue(mapping.mapPoint(INFINITY, 0.0, nX, nY) == eResult::OutsideOfRange, "infinite coordinate");

			assertFalse(mapping.setLaserField(10.0, 0.0, 5.0, 10.0), "inverted laser field");
			assertTrue(mapping.setLaserField(-10.0, -10.0, 10.0, 10.0));
			assertTrue(mapping.mapPoint(10.0, -10.0, nX, nY) == eResult::Success, "laser field boundary");
			assertTrue(mapping.mapPoint(10.001, 0.0, nX, nY) == eResult::OutsideOfLaserField, "outside of laser field");

			// The laser field is checked in build plate coordinates, before the origin is subtracted.
			mapping.setOrigin(5.0, 0.0);
			assertTrue(mapping.mapPoint(10.0, 0.0, nX, nY) == eResult::Success, "inside of the field, relative to the origin");
			assertIntegerRange(nX, 5000, 5000);
			assertTrue(mapping.mapPoint(-10.5, 0.0, nX, nY) == eResult::OutsideOfLaserField, "outside of the field, although in range relative to the origin");

			mapping.resetLaserField();
			assertTrue(mapping.mapPoint(-10.5, 0.0, nX, nY) == eResult::Success, "laser field reset");
		}

		void testFocusAndSpeedMapping()
		{
			CMapping mapping;
			int32_t nZ = 7;
			assertTrue(mapping.mapFocus(0.0, nZ) == eResult::Success, "zero focus without defocus factor");
			assertIntegerRange(nZ, 0, 0);
			assertTrue(mapping.mapFocus(1.0, nZ) == eResult::NoCalibration, "focus without defocus factor");

			assertTrue(mapping.setDefocusBitsPerMM(-100.0), "negative defocus factor flips the axis");
			assertTrue(mapping.mapFocus(2.5, nZ) == eResult::Success);
			assertIntegerRange(nZ, -250, -250);
			assertTrue(mapping.mapFocus(400.0, nZ) == eResult::OutsideOfRange, "focus outside of the 16 bit range");
			assertFalse(mapping.setDefocusBitsPerMM(0.0), "zero defocus factor");

			double dSpeed = 0.0;
			assertTrue(mapping.mapSpeed(1000.0, dSpeed) == eResult::NoCalibration, "speed without calibration");
			assertTrue(mapping.setBitsPerMM(2000.0));
			assertTrue(mapping.mapSpeed(1000.0, dSpeed) == eResult::Success);
			assertTrue(nearlyEqual(dSpeed, 2000.0), "1000 mm/s at 2000 bits/mm is 2000 bits/ms");
			assertTrue(mapping.mapSpeed(25000.0, dSpeed) == eResult::Success, "maximum speed");
			assertTrue(mapping.mapSpeed(25001.0, dSpeed) == eResult::OutsideOfRange, "above maximum speed");
			assertTrue(mapping.mapSpeed(0.1, dSpeed) == eResult::OutsideOfRange, "below minimum speed");

			assertTrue(mapping.setTransformation(0.0, 0.5, 0.5, 0.0, 0.0));
			assertTrue(mapping.mapSpeed(1000.0, dSpeed) == eResult::Success);
			assertTrue(nearlyEqual(dSpeed, 1000.0), "speed follows the field scaling");
		}

		void testCommandSuppression()
		{
			CBuffer buffer;
			assertTrue(buffer.setJumpSpeed(1000.0));
			assertTrue(buffer.setJumpSpeed(1000.0));
			assertTrue(buffer.setMarkSpeed(500.0));
			assertTrue(buffer.setMarkSpeed(500.0));
			assertIntegerRange((int64_t)buffer.getCommandCount(), 2, 2, "repeated speeds");

			assertTrue(buffer.addJump(10, 20));
			assertTrue(buffer.addJump(10, 20));
			assertIntegerRange((int64_t)buffer.getCommandCount(), 3, 3, "null jump");

			assertTrue(buffer.addMark(10, 20));
			assertIntegerRange((int64_t)buffer.getCommandCount(), 4, 4, "zero length marks are kept");

			assertTrue(buffer.setPower(eChannel::AnalogOut1, 50.0));
			assertTrue(buffer.setPower(eChannel::AnalogOut1, 50.0));
			assertIntegerRange((int64_t)buffer.getCommandCount(), 5, 5, "repeated power");

			buffer.invalidateState();
			assertTrue(buffer.setJumpSpeed(1000.0));
			assertTrue(buffer.addJump(10, 20));
			assertTrue(buffer.setPower(eChannel::AnalogOut1, 50.0));
			assertIntegerRange((int64_t)buffer.getCommandCount(), 8, 8, "invalidated state is written again");

			assertFalse(buffer.setJumpSpeed(0.5), "speed below range");
			assertFalse(buffer.setMarkSpeed(50001.0), "speed above range");
			assertFalse(buffer.addJump(32768, 0), "coordinate above range");
			assertFalse(buffer.addMark(0, -32769), "coordinate below range");
			assertIntegerRange((int64_t)buffer.getCommandCount(), 8, 8, "rejected commands are not written");

			buffer.clear();
			assertIntegerRange((int64_t)buffer.getCommandCount(), 0, 0, "cleared");
		}

		void testPowerChannels()
		{
			CBuffer buffer;
			assertTrue(buffer.setPower(eChannel::AnalogOut1, 50.0));
			assertCommand(buffer, 0, eCommand::WriteDA1, 512, "analog out 1 at 50 percent");
			assertTrue(buffer.setPower(eChannel::AnalogOut2, 100.0));
			assertCommand(buffer, 1, eCommand::WriteDA2, 1023, "analog out 2 at 100 percent");
			assertTrue(buffer.setPower(eChannel::Digital8Bit, 100.0));
			assertCommand(buffer, 2, eCommand::Write8BitPort, 255, "8 bit port at 100 percent");
			assertTrue(buffer.setPower(eChannel::Digital8Bit, 150.0));
			assertIntegerRange((int64_t)buffer.getCommandCount(), 3, 3, "power above 100 percent is clamped");
			assertTrue(buffer.setPower(eChannel::AnalogOut1, -10.0));
			assertCommand(buffer, 3, eCommand::WriteDA1, 0, "power below 0 percent is clamped");
			assertFalse(buffer.setPower(eChannel::AnalogOut1, NAN), "NaN power");

			assertFalse(buffer.setPower(eChannel::PulseWidth, 50.0), "pulse width without full power timing");
			assertTrue(buffer.setFullPowerLaserTiming(80, 40, 20));
			assertTrue(buffer.setPower(eChannel::PulseWidth, 50.0));
			auto& command = buffer.getCommands().back();
			assertTrue(command.m_Type == eCommand::SetLaserTiming, "pulse width power sets the laser timing");
			assertIntegerRange(command.m_nParam1, 80, 80, "half period");
			assertIntegerRange(command.m_nParam2, 20, 20, "pulse width 1 is scaled");
			assertIntegerRange(command.m_nParam3, 20, 20, "pulse width 2 is kept");
			assertIntegerRange(command.m_nParam4, RTC4_LASERTIMING_TIMEBASE8MHZ, RTC4_LASERTIMING_TIMEBASE8MHZ, "8 MHz time base");

			assertFalse(buffer.writeAnalogOut(3, 0), "invalid analog port");
			assertFalse(buffer.writeAnalogOut(1, 1024), "analog value above range");
			assertFalse(buffer.write8BitPort(256), "8 bit value above range");
			assertFalse(buffer.writeIOPort(65536), "16 bit value above range");
		}

		void testThreeDimensional()
		{
			CBuffer buffer;
			assertFalse(buffer.addJump(0, 0, 10), "focus without 3D");
			assertTrue(buffer.addJump(0, 0, 0));
			assertCommand(buffer, 0, eCommand::JumpAbs, 0, "2D jump");

			buffer.clear();
			buffer.setUse3D(true);
			assertTrue(buffer.addJump(5, 6, 10));
			assertTrue(buffer.addMark(7, 8, 10));
			assertTrue(buffer.addJump(7, 8, -10));
			assertCommand(buffer, 0, eCommand::JumpAbs3D, 5, "3D jump");
			assertCommand(buffer, 1, eCommand::MarkAbs3D, 7, "3D mark");
			assertIntegerRange((int64_t)buffer.getCommandCount(), 3, 3, "a focus change is not a null jump");
			assertIntegerRange(buffer.getCommands()[2].m_nParam3, -10, -10, "z coordinate");
		}

		void testLongDelay()
		{
			CBuffer buffer;
			buffer.addLongDelay(0);
			assertIntegerRange((int64_t)buffer.getCommandCount(), 0, 0, "zero delay");

			buffer.addLongDelay(140000);
			assertIntegerRange((int64_t)buffer.getCommandCount(), 3, 3, "split delay");
			assertCommand(buffer, 0, eCommand::LongDelay, 65500, "first part");
			assertCommand(buffer, 1, eCommand::LongDelay, 65500, "second part");
			assertCommand(buffer, 2, eCommand::LongDelay, 9000, "remainder");
			assertTrue(nearlyEqual(buffer.getEstimatedDurationInMS(), 1400.0), "140000 ticks are 1400 ms");
		}

		void testValidation()
		{
			CBuffer buffer;
			assertTrue(buffer.setLaserDelays(-8000, 8000), "laser delay range");
			assertFalse(buffer.setLaserDelays(-8001, 100), "laser on delay below range");
			assertFalse(buffer.setLaserDelays(100, 8001), "laser off delay above range");
			assertFalse(buffer.setLaserDelays(0, 1), "laser off delay below range");
			assertFalse(buffer.setLaserDelays(200, 100), "laser off delay must be larger than laser on delay");

			assertTrue(buffer.setScannerDelays(0, 32767, 5), "scanner delay range");
			assertFalse(buffer.setScannerDelays(-1, 0, 0), "negative scanner delay");
			assertFalse(buffer.setScannerDelays(0, 32768, 0), "scanner delay above range");

			assertTrue(buffer.setLaserTiming(2, 0, 65500), "laser timing range");
			assertFalse(buffer.setLaserTiming(1, 0, 0), "half period below range");
			assertFalse(buffer.setLaserTiming(65501, 0, 0), "half period above range");
			assertFalse(buffer.setLaserTiming(100, 65501, 0), "pulse width above range");
			assertFalse(buffer.setFullPowerLaserTiming(100, -1, 0), "negative pulse width");

			assertIntegerRange(CBuffer::getEntryCost(eCommand::SetLaserTiming), 2, 2, "laser timing entry cost");
			assertIntegerRange(CBuffer::getEntryCost(eCommand::MarkAbs), 1, 1, "mark entry cost");
			assertIntegerRange((int64_t)buffer.getEntryCount(), 6, 6, "entry count of delays and timing");
		}

		void testRecording()
		{
			CBuffer buffer;
			fillBuffer(buffer, 10);
			size_t nCommandCount = buffer.getCommandCount();

			assertFalse(buffer.insertTriggerAtFront(0, 7, 8), "zero sample period");
			assertFalse(buffer.insertTriggerAtFront(1, 16, 8), "invalid signal");
			assertTrue(buffer.insertTriggerAtFront(5, 7, 8));
			assertIntegerRange((int64_t)buffer.getCommandCount(), (int64_t)nCommandCount + 1, (int64_t)nCommandCount + 1);
			assertCommand(buffer, 0, eCommand::SetTrigger, 5, "trigger is the first command");

			assertIntegerRange(CBuffer::computeRecordingPeriod(0.0), 1, 1, "no duration");
			assertIntegerRange(CBuffer::computeRecordingPeriod(300.0), 1, 1, "fits into 32768 samples of 10 microseconds");
			assertIntegerRange(CBuffer::computeRecordingPeriod(400.0), 2, 2, "needs 20 microseconds per sample");
			assertIntegerRange(CBuffer::computeRecordingPeriod(10000.0), 31, 31, "10 seconds");
			assertIntegerRange(CBuffer::computeRecordingPeriod(1.0e12), RTC4_RECORDING_MAXPERIODTICKS, RTC4_RECORDING_MAXPERIODTICKS, "clamped period");
		}

		void testEstimatedDuration()
		{
			CBuffer buffer;
			assertTrue(buffer.setScannerDelays(10, 20, 5));
			assertTrue(buffer.setJumpSpeed(1000.0));
			assertTrue(buffer.setMarkSpeed(100.0));

			// The first jump has no known start position, so only its delay counts.
			assertTrue(buffer.addJump(0, 0));
			assertTrue(nearlyEqual(buffer.getEstimatedDurationInMS(), 0.1), "jump delay");

			assertTrue(buffer.addMark(1000, 0));
			assertTrue(nearlyEqual(buffer.getEstimatedDurationInMS(), 10.1), "mark of 1000 bits at 100 bits/ms");

			assertTrue(buffer.addMark(1000, 1000));
			assertTrue(nearlyEqual(buffer.getEstimatedDurationInMS(), 20.15), "second mark with polygon delay");

			assertTrue(buffer.addJump(0, 1000));
			assertTrue(nearlyEqual(buffer.getEstimatedDurationInMS(), 20.15 + 0.2 + 1.0 + 0.1), "mark delay, jump and jump delay");
		}

		void testStreamLargeList()
		{
			CBuffer buffer;
			assertTrue(buffer.setLaserTiming(40, 40, 40));
			fillBuffer(buffer, 30000);

			CUnitTestRTC4QueueSink sink;
			sink.m_nEntriesPerMillisecond = 50;

			std::atomic<bool> bAbort(false);
			size_t nWrittenCount = 0;
			auto& commands = buffer.getCommands();
			auto result = CStreamer::streamCommands(&sink, commands.data(), commands.size(), bAbort, 1000, nWrittenCount);

			assertTrue(result == eStream::Success, "streaming succeeds");
			assertIntegerRange((int64_t)nWrittenCount, (int64_t)commands.size(), (int64_t)commands.size(), "all commands written");
			assertIntegerRange((int64_t)sink.m_nWrittenCommands, (int64_t)commands.size(), (int64_t)commands.size(), "sink received all commands");
			assertIntegerRange((int64_t)sink.m_nEndOfListCount, 1, 1, "one end of list");
			assertFalse(sink.m_bQueueOverflow, "the reserve of the queue is never used");
			assertTrue(sink.m_nSpaceQueries < commands.size() / 10, "list space is only queried when the local budget is used up");
		}

		void testStreamTimeout()
		{
			CBuffer buffer;
			fillBuffer(buffer, 10000);

			CUnitTestRTC4QueueSink sink;
			sink.m_nEntriesPerMillisecond = 0;

			std::atomic<bool> bAbort(false);
			size_t nWrittenCount = 0;
			auto& commands = buffer.getCommands();
			auto result = CStreamer::streamCommands(&sink, commands.data(), commands.size(), bAbort, 100, nWrittenCount);

			assertTrue(result == eStream::QueueTimeout, "streaming times out");
			assertFalse(sink.m_bQueueOverflow, "the queue never overflows");
			assertIntegerRange((int64_t)sink.m_nEndOfListCount, 0, 0, "no end of list after a timeout");
			assertIntegerRange((int64_t)sink.m_nTimeInMS, 100, 110, "timeout counts from the last progress");
			assertTrue(nWrittenCount < commands.size(), "not all commands written");
		}

		void testStreamAbort()
		{
			CBuffer buffer;
			fillBuffer(buffer, 100);

			CUnitTestRTC4QueueSink sink;
			std::atomic<bool> bAbort(true);
			size_t nWrittenCount = 0;
			auto& commands = buffer.getCommands();
			auto result = CStreamer::streamCommands(&sink, commands.data(), commands.size(), bAbort, 1000, nWrittenCount);
			assertTrue(result == eStream::Aborted, "streaming is aborted");
			assertIntegerRange((int64_t)nWrittenCount, 0, 0, "nothing written");

			sink.m_nBusyPolls = 1000;
			assertTrue(CStreamer::waitForCompletion(&sink, bAbort, 1000) == eStream::Aborted, "waiting is aborted");

			assertTrue(CStreamer::streamCommands(nullptr, commands.data(), commands.size(), bAbort, 1000, nWrittenCount) == eStream::Aborted, "missing sink");
		}

		void testWaitForCompletion()
		{
			std::atomic<bool> bAbort(false);

			CUnitTestRTC4QueueSink busySink;
			busySink.m_nBusyPolls = 50;
			assertTrue(CStreamer::waitForCompletion(&busySink, bAbort, 1000) == eStream::Success, "board finishes");
			assertIntegerRange(busySink.m_nBusyPolls, 0, 0, "waited until idle");

			CUnitTestRTC4QueueSink idleSink;
			assertTrue(CStreamer::waitForCompletion(&idleSink, bAbort, 1000) == eStream::Success, "board is idle");
			assertIntegerRange((int64_t)idleSink.m_nTimeInMS, RTC4_COMPLETION_GRACEPERIODINMS, RTC4_COMPLETION_GRACEPERIODINMS, "grace period before idle is accepted");

			CUnitTestRTC4QueueSink stuckSink;
			stuckSink.m_nBusyPolls = 100000;
			stuckSink.m_bAdvancePosition = false;
			assertTrue(CStreamer::waitForCompletion(&stuckSink, bAbort, 50) == eStream::QueueTimeout, "board makes no progress");
		}

		void testCountingSink()
		{
			CBuffer buffer;
			assertTrue(buffer.setLaserTiming(40, 40, 40));
			fillBuffer(buffer, 20000);

			CCountingSink sink;
			std::atomic<bool> bAbort(false);
			size_t nWrittenCount = 0;
			auto& commands = buffer.getCommands();
			assertTrue(CStreamer::streamCommands(&sink, commands.data(), commands.size(), bAbort, 1000, nWrittenCount) == eStream::Success);
			assertTrue(CStreamer::waitForCompletion(&sink, bAbort, 1000) == eStream::Success);

			assertIntegerRange((int64_t)sink.getCommandCount(), (int64_t)commands.size(), (int64_t)commands.size(), "command count");
			assertIntegerRange((int64_t)sink.getEntryCount(), (int64_t)buffer.getEntryCount(), (int64_t)buffer.getEntryCount(), "entry count");
			assertIntegerRange((int64_t)sink.getEndOfListCount(), 1, 1, "end of list");
		}

	};

}

#endif // __AMCTEST_UNITTEST_SCANLAB_RTC4COMMANDBUFFER
