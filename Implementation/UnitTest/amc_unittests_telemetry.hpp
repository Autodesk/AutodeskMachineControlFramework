/*++

Copyright (C) 2025 Autodesk Inc.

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

#ifndef __AMCTEST_UNITTEST_TELEMETRY
#define __AMCTEST_UNITTEST_TELEMETRY

#include "amc_unittests.hpp"
#include "amc_unittests_manualclock.hpp"
#include "amc_telemetry.hpp"
#include "amc_unittests_libmcdata.hpp"
#include "common_utils.hpp"
#include "common_chrono.hpp"
#include "libmcdata_dynamic.hpp"

#include <cstdint>
#include <string>
#include <filesystem>

namespace AMCUnitTest {

	class CUnitTestGroup_Telemetry : public CUnitTestGroup {
	public:
		std::string getTestGroupName() override {
			return "Telemetry";
		}

		void registerTests() override {
			registerTest("ChannelBasics", "Create channel and validate properties", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testChannelBasics, this));
			registerTest("ChannelFind", "Find channel by identifier/UUID", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testChannelFind, this));
			registerTest("DuplicateChannelThrows", "Duplicate channel identifier fails", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testDuplicateChannelThrows, this));
			registerTest("InvalidIdentifierThrows", "Invalid channel identifier fails", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testInvalidIdentifierThrows, this));
			registerTest("InstantMarkerBasics", "Instant marker creation updates stats", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testInstantMarkerBasics, this));
			registerTest("IntervalMarkerFinish", "Interval marker finish updates duration", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testIntervalMarkerFinish, this));
			registerTest("IntervalMarkerFinishTwiceThrows", "Finishing marker twice fails", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testIntervalMarkerFinishTwiceThrows, this));
			registerTest("MarkerDurationBeforeFinishThrows", "Duration on unfinished marker fails", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testMarkerDurationBeforeFinishThrows, this));
			registerTest("ScopeAutoFinish", "Telemetry scope finishes marker on destruction", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testScopeAutoFinish, this));
			registerTest("ScopeMoveConstructor", "Telemetry scope move constructor works correctly", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testScopeMoveConstructor, this));
			registerTest("ScopeMoveAssignment", "Telemetry scope move assignment operator works correctly", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testScopeMoveAssignment, this));
			registerTest("TypeMappingRoundTrip", "Telemetry channel type mapping round-trip", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testTypeMappingRoundTrip, this));
			registerTest("TypeMappingInvalidThrows", "Telemetry channel type mapping rejects invalid strings", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testTypeMappingInvalidThrows, this));
			registerTest("ChunkArchivePath", "Chunk read-only and archive path works", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testChunkArchivePath, this));
			registerTest("TelemetryOnCreatesDataFile", "Telemetry enabled creates a telemetry data file", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testTelemetryOnCreatesDataFile, this));
			registerTest("TelemetryOffCreatesNoDataFile", "Telemetry disabled creates no telemetry data file", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testTelemetryOffCreatesNoDataFile, this));
			registerTest("TelemetryOffKeepsMarkerStatistics", "Telemetry disabled still updates marker statistics", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testTelemetryOffKeepsMarkerStatistics, this));
			registerTest("TelemetryOffScopeDoesNotThrow", "Telemetry disabled scopes complete without throwing", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testTelemetryOffScopeDoesNotThrow, this));
			registerTest("TelemetryOffReaderIsEmpty", "Telemetry reader on a disabled session reports channels but no data", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testTelemetryOffReaderIsEmpty, this));
			registerTest("TelemetrySettingAfterInitThrows", "Changing the telemetry setting after initialisation fails", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testTelemetrySettingAfterInitThrows, this));
			registerTest("TelemetryEnabledDefaultsToOn", "Telemetry defaults to enabled when never set", eUnitTestCategory::utMandatoryPass, std::bind(&CUnitTestGroup_Telemetry::testTelemetryEnabledDefaultsToOn, this));
		}

		void initializeTests() override {
		}

	private:

		typedef struct _sTelemetryFixture {
			LibMCData::PWrapper m_pDataWrapper;
			LibMCData::PDataModel m_pDataModel;
			LibMCData::PTelemetrySession m_pTelemetrySession;
			std::shared_ptr<CManualClock> m_pChrono;
			AMC::PTelemetryWriter m_pWriter;
			AMC::PTelemetryHandler m_pHandler;
			std::string m_sBasePath;
			std::string m_sJournalUUID;
		} sTelemetryFixture;

		sTelemetryFixture createFixture(const std::string& sSuffix, bool bTelemetryEnabled = true)
		{
			sTelemetryFixture fixture;

			std::string sRootPath = "temp";
			if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(sRootPath))
				AMCCommon::CUtils::createDirectoryOnDisk(sRootPath);

			std::string sBasePath = sRootPath + "/telemetry_" + sSuffix;
			if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(sBasePath))
				AMCCommon::CUtils::createDirectoryOnDisk(sBasePath);

			std::string sDatabaseFile = sBasePath + "/telemetry.db";

			fixture.m_sBasePath = sBasePath;
			fixture.m_pDataWrapper = AMCUnitTest::loadLibMCDataInProcess();
			fixture.m_pDataModel = fixture.m_pDataWrapper->CreateDataModelInstance();

			// MUST happen before InitialiseDatabase, which is where the telemetry file is created.
			fixture.m_pDataModel->SetTelemetryEnabled(bTelemetryEnabled);

			fixture.m_pDataModel->InitialiseDatabase(sBasePath, LibMCData::eDataBaseType::SqLite, sDatabaseFile);
			fixture.m_pTelemetrySession = fixture.m_pDataModel->CreateTelemetrySession();
			fixture.m_sJournalUUID = fixture.m_pDataModel->CreateJournalSession()->GetSessionUUID();

			fixture.m_pChrono = std::make_shared<CManualClock>();
			fixture.m_pWriter = std::make_shared<AMC::CTelemetryWriter>(fixture.m_pTelemetrySession, fixture.m_pChrono, bTelemetryEnabled);
			fixture.m_pHandler = std::make_shared<AMC::CTelemetryHandler>(fixture.m_pWriter);

			return fixture;
		}

		// Each telemetry-mode test needs a directory of its own, so that a data file left behind by
		// an earlier run cannot be mistaken for one created by this one.
		sTelemetryFixture createUniqueFixture(const std::string& sSuffix, bool bTelemetryEnabled)
		{
			return createFixture(sSuffix + "_" + AMCCommon::CUtils::createUUID(), bTelemetryEnabled);
		}

		uint32_t countTelemetryDataFiles(const std::string& sBasePath)
		{
			uint32_t nCount = 0;
			for (const auto& entry : std::filesystem::directory_iterator(sBasePath)) {
				if (!entry.is_regular_file())
					continue;

				std::string sFileName = entry.path().filename().string();
				if ((sFileName.rfind("telemetry_", 0) == 0) && (sFileName.size() >= 5)
					&& (sFileName.compare(sFileName.size() - 5, 5, ".data") == 0))
					nCount++;
			}

			return nCount;
		}

		AMC::PTelemetryChannel createChannel(sTelemetryFixture& fixture, const std::string& sIdentifier)
		{
			return fixture.m_pHandler->registerChannel(sIdentifier, "channel description", LibMCData::eTelemetryChannelType::CustomMarker);
		}

		void testChannelBasics()
		{
			auto fixture = createFixture("basics");
			auto pChannel = createChannel(fixture, "channel1");

			assertFalse(pChannel->getChannelUUID().empty());
			assertTrue(pChannel->getChannelIndex() == 1);
			assertTrue(pChannel->getChannelIdentifier() == "channel1");
			assertTrue(pChannel->getChannelDescription() == "channel description");
			assertTrue(pChannel->getChannelType() == LibMCData::eTelemetryChannelType::CustomMarker);
		}

		void testChannelFind()
		{
			auto fixture = createFixture("find");
			auto pChannel = createChannel(fixture, "channel2");

			auto pFoundByIdentifier = fixture.m_pHandler->findChannelByIdentifier("channel2", true);
			assertTrue(pFoundByIdentifier.get() == pChannel.get());

			auto pFoundByUUID = fixture.m_pHandler->findChannelByUUID(pChannel->getChannelUUID());
			assertTrue(pFoundByUUID.get() == pChannel.get());

			auto pMissing = fixture.m_pHandler->findChannelByIdentifier("missing", false);
			assertTrue(pMissing.get() == nullptr);
		}

		void testDuplicateChannelThrows()
		{
			auto fixture = createFixture("duplicate");
			createChannel(fixture, "channel3");

			bool thrown = false;
			try {
				createChannel(fixture, "channel3");
			}
			catch (...) {
				thrown = true;
			}
			assertTrue(thrown, "Expected duplicate channel identifier to throw");
		}

		void testInvalidIdentifierThrows()
		{
			auto fixture = createFixture("invalid");

			bool thrown = false;
			try {
				createChannel(fixture, "invalid id");
			}
			catch (...) {
				thrown = true;
			}
			assertTrue(thrown, "Expected invalid channel identifier to throw");
		}

		void testInstantMarkerBasics()
		{
			auto fixture = createFixture("instant");
			auto pChannel = createChannel(fixture, "channel4");

			uint64_t markerID = pChannel->createInstantMarker(123);
			assertTrue(markerID > 0);

			uint64_t totalMarkers = 0;
			uint64_t maxDuration = 0;
			pChannel->getStatistics(totalMarkers, maxDuration);
			assertTrue(totalMarkers == 1);
			assertTrue(maxDuration == 0);
		}

		void testIntervalMarkerFinish()
		{
			auto fixture = createFixture("interval");
			auto pChannel = createChannel(fixture, "channel5");

			auto pMarker = pChannel->startIntervalMarker(17);
			fixture.m_pChrono->advanceMicroseconds(500);
			pMarker->finishMarker();

			assertTrue(pMarker->isFinished());
			assertTrue(pMarker->getDuration() == 500);
			assertTrue(pChannel->getMaxDurationInMicroseconds() == pMarker->getDuration());
		}

		void testIntervalMarkerFinishTwiceThrows()
		{
			auto fixture = createFixture("finish_twice");
			auto pChannel = createChannel(fixture, "channel6");

			auto pMarker = pChannel->startIntervalMarker(22);
			pMarker->finishMarker();

			bool thrown = false;
			try {
				pMarker->finishMarker();
			}
			catch (...) {
				thrown = true;
			}
			assertTrue(thrown, "Expected second finish to throw");
		}

		void testMarkerDurationBeforeFinishThrows()
		{
			auto fixture = createFixture("duration_unfinished");
			auto pChannel = createChannel(fixture, "channel7");

			auto pMarker = pChannel->startIntervalMarker(0);
			bool thrown = false;
			try {
				pMarker->getDuration();
			}
			catch (...) {
				thrown = true;
			}
			assertTrue(thrown, "Expected duration query before finish to throw");
		}

		void testScopeAutoFinish()
		{
			auto fixture = createFixture("scope");
			auto pChannel = createChannel(fixture, "channel8");

			uint64_t markerID = 0;
			{
				auto scope = pChannel->startIntervalScope(99);
				markerID = scope.getMarkerID();
				fixture.m_pChrono->advanceMicroseconds(100);
				assertTrue(markerID > 0);
			}

			assertTrue(pChannel->getTotalMarkersCreated() == 1);
			assertTrue(pChannel->getMaxDurationInMicroseconds() == 100);
		}

		void testScopeMoveConstructor()
		{
			auto fixture = createFixture("scope_move_ctor");
			auto pChannel = createChannel(fixture, "channel_move_ctor");

			// Create an initial scope using startIntervalScope
			AMC::CTelemetryScope originalScope = pChannel->startIntervalScope(12345);
			uint64_t originalMarkerID = originalScope.getMarkerID();
			uint64_t originalStartTimestamp = originalScope.getStartTimeStamp();

			// Verify the original scope has valid data
			assertTrue(originalMarkerID > 0, "Original scope should have a valid marker ID");
			assertTrue(originalStartTimestamp > 0, "Original scope should have a valid start timestamp");

			// Move construct a new scope from the original
			AMC::CTelemetryScope movedScope(std::move(originalScope));

			// Verify the moved scope has the same marker ID and timestamp
			uint64_t movedMarkerID = movedScope.getMarkerID();
			uint64_t movedStartTimestamp = movedScope.getStartTimeStamp();

			assertTrue(movedMarkerID == originalMarkerID, "Moved scope should have the same marker ID");
			assertTrue(movedStartTimestamp == originalStartTimestamp, "Moved scope should have the same start timestamp");

			// Verify the moved scope is still functional (can get marker ID again)
			uint64_t movedMarkerID2 = movedScope.getMarkerID();
			assertTrue(movedMarkerID2 == originalMarkerID, "Moved scope should still be functional");

			// Verify that when the moved scope is destroyed, it finishes the marker
			// The moved-from originalScope should have nullptr marker and won't finish anything
			uint64_t maxDurationBefore = pChannel->getMaxDurationInMicroseconds();
			{
				AMC::CTelemetryScope tempScope(std::move(movedScope));
				// movedScope is now moved-from and should not finish anything
				fixture.m_pChrono->advanceMicroseconds(100);
			}
			// tempScope should have finished the marker, updating max duration
			uint64_t maxDurationAfter = pChannel->getMaxDurationInMicroseconds();
			assertTrue(maxDurationAfter == 100 && maxDurationBefore == 0, "Max duration should be updated when moved scope is destroyed");
		}

		void testScopeMoveAssignment()
		{
			auto fixture = createFixture("scope_move_assign");
			auto pChannel = createChannel(fixture, "channel_move_assign");

			// Create two scopes
			AMC::CTelemetryScope scope1 = pChannel->startIntervalScope(11111);
			AMC::CTelemetryScope scope2 = pChannel->startIntervalScope(22222);

			uint64_t scope1MarkerID = scope1.getMarkerID();
			uint64_t scope2MarkerID = scope2.getMarkerID();
			uint64_t scope1StartTimestamp = scope1.getStartTimeStamp();
			uint64_t scope2StartTimestamp = scope2.getStartTimeStamp();

			// Verify both scopes have valid data
			assertTrue(scope1MarkerID > 0, "Scope1 should have a valid marker ID");
			assertTrue(scope2MarkerID > 0, "Scope2 should have a valid marker ID");
			assertTrue(scope1MarkerID != scope2MarkerID, "Scopes should have different marker IDs");

			// Move assign scope1 to scope2
			// scope2's original marker (22222) will be finished when scope2 is destroyed
			// scope2 will now own scope1's marker (11111)
			scope2 = std::move(scope1);

			// Verify scope2 now has scope1's marker ID and timestamp
			uint64_t scope2AfterMoveMarkerID = scope2.getMarkerID();
			uint64_t scope2AfterMoveStartTimestamp = scope2.getStartTimeStamp();

			assertTrue(scope2AfterMoveMarkerID == scope1MarkerID, "After move assignment, scope2 should have scope1's marker ID");
			assertTrue(scope2AfterMoveStartTimestamp == scope1StartTimestamp, "After move assignment, scope2 should have scope1's start timestamp");

			// Verify scope2 is still functional
			uint64_t scope2MarkerID2 = scope2.getMarkerID();
			assertTrue(scope2MarkerID2 == scope1MarkerID, "After move assignment, scope2 should still be functional");

			// Verify that when scope2 is destroyed, it finishes the marker
			// (scope1 is moved-from and should have nullptr marker, so it won't finish anything)
			uint64_t maxDurationBefore = pChannel->getMaxDurationInMicroseconds();
			{
				AMC::CTelemetryScope tempScope = pChannel->startIntervalScope(33333);
				tempScope = std::move(scope2);
				// scope2 is now moved-from and should not finish anything
				fixture.m_pChrono->advanceMicroseconds(100);
			}
			// tempScope should have finished the marker, updating max duration
			uint64_t maxDurationAfter = pChannel->getMaxDurationInMicroseconds();
			assertTrue(maxDurationAfter == 100 && maxDurationBefore == 0, "Max duration should be updated when moved scope is destroyed");
		}

		void testTypeMappingRoundTrip()
		{
			assertTrue(AMC::CTelemetryChannel::mapChannelTypeStringToDataChannelType(
				AMC::CTelemetryChannel::mapDataChannelTypeToTypeString(LibMCData::eTelemetryChannelType::CustomMarker))
				== LibMCData::eTelemetryChannelType::CustomMarker);

			assertTrue(AMC::CTelemetryChannel::mapChannelTypeStringToDataChannelType(
				AMC::CTelemetryChannel::mapDataChannelTypeToTypeString(LibMCData::eTelemetryChannelType::RemoteQuery))
				== LibMCData::eTelemetryChannelType::RemoteQuery);
		}

		void testTypeMappingInvalidThrows()
		{
			bool thrown = false;
			try {
				AMC::CTelemetryChannel::mapChannelTypeStringToDataChannelType("invalid");
			}
			catch (...) {
				thrown = true;
			}
			assertTrue(thrown, "Expected invalid type string to throw");
		}

		void testChunkArchivePath()
		{
			auto fixture = createFixture("archive");
			auto pChannel = createChannel(fixture, "channel9");
			pChannel->createInstantMarker(1);

			const uint64_t nChunkInterval = 60000000ULL;
			auto pChunk1 = fixture.m_pWriter->getOrCreateChunkByTimestamp(1);
			auto pChunk3 = fixture.m_pWriter->getOrCreateChunkByTimestamp(nChunkInterval * 2);
			static_cast<void>(pChunk3);
			assertTrue(pChunk1->isReadOnly());

			fixture.m_pHandler->archiveOldChunksToDB();
		}

		void testTelemetryOnCreatesDataFile()
		{
			auto fixture = createUniqueFixture("mode_on", true);
			assertTrue(fixture.m_pDataModel->GetTelemetryEnabled(), "Telemetry should report as enabled");
			assertTrue(countTelemetryDataFiles(fixture.m_sBasePath) == 1, "Expected exactly one telemetry data file");
		}

		void testTelemetryOffCreatesNoDataFile()
		{
			auto fixture = createUniqueFixture("mode_off", false);
			assertFalse(fixture.m_pDataModel->GetTelemetryEnabled(), "Telemetry should report as disabled");
			assertTrue(countTelemetryDataFiles(fixture.m_sBasePath) == 0, "Expected no telemetry data file at session start");

			// Recording activity must not create one later either.
			auto pChannel = createChannel(fixture, "off_channel");
			for (uint32_t nIndex = 0; nIndex < 32; nIndex++) {
				auto scope = pChannel->startIntervalScope(nIndex);
				fixture.m_pChrono->advanceMicroseconds(10);
			}
			pChannel->createInstantMarker(7);
			fixture.m_pHandler->archiveOldChunksToDB();

			assertTrue(countTelemetryDataFiles(fixture.m_sBasePath) == 0, "Expected no telemetry data file after recording activity");
		}

		void testTelemetryOffKeepsMarkerStatistics()
		{
			// This is the behaviour CStateSignalSlot::updateTimingStatistics depends on: the
			// reactiontime_ / finishtime_ / acknowledgetime_ signal parameters are fed from
			// getMaxDurationInMicroseconds, which must keep working with telemetry disabled.
			auto fixture = createUniqueFixture("off_stats", false);
			auto pChannel = createChannel(fixture, "off_stats_channel");

			auto pMarker = pChannel->startIntervalMarker(42);
			fixture.m_pChrono->advanceMicroseconds(500);
			pMarker->finishMarker();

			assertTrue(pMarker->isFinished(), "Marker should be finished with telemetry disabled");
			assertTrue(pMarker->getDuration() == 500, "Marker duration should be recorded with telemetry disabled");
			assertTrue(pChannel->getMaxDurationInMicroseconds() == pMarker->getDuration(), "Channel max duration should track the marker with telemetry disabled");
			assertTrue(pChannel->getTotalMarkersCreated() == 1, "Marker count should be tracked with telemetry disabled");
		}

		void testTelemetryOffScopeDoesNotThrow()
		{
			auto fixture = createUniqueFixture("off_scope", false);
			auto pChannel = createChannel(fixture, "off_scope_channel");

			bool thrown = false;
			try {
				for (uint32_t nIndex = 0; nIndex < 16; nIndex++) {
					auto scope = pChannel->startIntervalScope(nIndex);
					fixture.m_pChrono->advanceMicroseconds(10);
				}
			}
			catch (...) {
				thrown = true;
			}

			assertFalse(thrown, "Telemetry scopes must not throw with telemetry disabled");
			assertTrue(pChannel->getTotalMarkersCreated() == 16, "All markers should still be created");
			assertTrue(pChannel->getMaxDurationInMicroseconds() > 0, "Scope durations should still be recorded");
		}

		void testTelemetryOffReaderIsEmpty()
		{
			auto fixture = createUniqueFixture("off_reader", false);
			auto pChannel = createChannel(fixture, "off_reader_channel");
			pChannel->createInstantMarker(1);
			fixture.m_pHandler->archiveOldChunksToDB();

			// Channel registration is deliberately unaffected by the off-switch, so that an "off"
			// session is still self-describing.
			auto pReader = fixture.m_pDataModel->CreateTelemetryReader(fixture.m_sJournalUUID);
			assertTrue(pReader->GetChannelCount() == 1, "Reader should report the registered channel");
			assertTrue(pReader->GetChunkCount() == 0, "Reader should report no chunks for a disabled session");

			uint32_t nChannelIndex = 0;
			assertTrue(pReader->FindChannelByIdentifier("off_reader_channel", nChannelIndex), "Reader should find the registered channel");
		}

		void testTelemetrySettingAfterInitThrows()
		{
			auto fixture = createUniqueFixture("set_after_init", true);

			bool thrown = false;
			try {
				fixture.m_pDataModel->SetTelemetryEnabled(false);
			}
			catch (...) {
				thrown = true;
			}

			assertTrue(thrown, "Expected SetTelemetryEnabled after InitialiseDatabase to throw");
		}

		void testTelemetryEnabledDefaultsToOn()
		{
			// A caller that never calls SetTelemetryEnabled must get stock behaviour.
			auto pDataWrapper = AMCUnitTest::loadLibMCDataInProcess();
			auto pDataModel = pDataWrapper->CreateDataModelInstance();
			assertTrue(pDataModel->GetTelemetryEnabled(), "Telemetry should default to enabled");
		}
	};

}

#endif // __AMCTEST_UNITTEST_TELEMETRY
