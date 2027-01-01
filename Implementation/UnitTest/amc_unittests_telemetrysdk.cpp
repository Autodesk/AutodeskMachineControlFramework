/*++

Copyright (C) 2022 Autodesk Inc.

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

#include "amc_unittests_environmentfixture.hpp"

#include "amc_unittests_manualclock.hpp"
#include "amc_statejournalreader.hpp"
#include "amc_telemetry.hpp"
#include "libmcenv_journalhandler_historic.hpp"
#include "libmcenv_telemetrychannel.hpp"
#include "libmcenv_telemetryhandler.hpp"
#include "libmcenv_telemetryintervaliterator.hpp"
#include <future>
#include <set>

namespace AMCUnitTest {
	namespace {
		template<class F> void expectDataError(LibMCDataResult expected, F action)
		{
			try {
				action();
			}
			catch (const LibMCData::ELibMCDataException& error) {
				if (error.getErrorCode() == expected)
					return;
				throw;
			}
			throw std::runtime_error("Expected data model error " + std::to_string(expected));
		}

		using Entry = LibMCData::sTelemetryChunkEntry;
		using EntryType = LibMCData::eTelemetryChunkEntryType;
		using Channel = LibMCEnv::Impl::CTelemetryChannel;
		using ChannelType = LibMCEnv::eTelemetryChannelType;
		using Handler = LibMCEnv::Impl::CTelemetryHandler;
		using Interval = LibMCEnv::Impl::ITelemetryInterval;
		using Iterator = LibMCEnv::Impl::ITelemetryIntervalIterator;
		constexpr auto start = EntryType::IntervalStartMarker;
		constexpr auto finish = EntryType::IntervalEndMarker;
		constexpr auto instant = EntryType::InstantMarker;
		constexpr uint64_t minute = 60000000;
		constexpr uint64_t context = 0xfedcba9876543210ULL;

		struct CTelemetryFixture {
			CTemporaryDatabase database;
			LibMCData::PDataModel model = database.open();
			LibMCData::PTelemetrySession session = model->CreateTelemetrySession();
			std::string id = session->GetSessionUUID();
			std::shared_ptr<CManualClock> clock = std::make_shared<CManualClock>();

			void channel(uint32_t index, const std::string& name, const std::string& description)
			{
				session->CreateChannelInDB(Utils::createUUID(), LibMCData::eTelemetryChannelType::CustomMarker,
					index, name, description);
			}

			void write(uint64_t index, uint64_t from, uint64_t to, const std::vector<Entry>& entries)
			{
				session->WriteTelemetryChunk(index, from, to, entries);
			}

			LibMCData::PTelemetryReader reader()
			{
				return model->CreateTelemetryReader(id);
			}

			auto history()
			{
				auto journal = std::make_shared<AMC::CStateJournalReader>(model->CreateJournalReader(id), 4096, nullptr);
				LibMCEnv::Impl::CJournalHandler_Historic historic(journal, model, id, clock);
				return own(historic.LoadTelemetryHandler());
			}

			auto sample()
			{
				// Neither the channel IDs nor the chunk IDs have to be contiguous.
				channel(1, "main.cycle", "Cycle time");
				channel(7, "drive.cycle", "Drive time");
				channel(9, "main.idle", "Idle");
				write(0, 0, 99, {
					{instant, 1, 10, 0, 12}, {start, 1, 1, 10, context}, {start, 7, 2, 20, 42},
					{finish, 1, 1, 30, 0}, {instant, 1, 11, 30, context}, {start, 1, 3, 50, 33},
					{instant, 7, 12, 60, 44}, {finish, 7, 2, 80, 0}
				});
				write(2, 100, 200, {
					{finish, 1, 3, 110, 0}, {start, 1, 4, 120, 45}, {finish, 1, 4, 141, 0},
					{start, 7, 5, 151, 0}, {instant, 1, 13, 200, 55}
				});
				return history();
			}

			void reopen()
			{
				session.reset();
				model.reset();
				model = database.open();
			}
		};

		struct CRecordingFixture : CTelemetryFixture {
			AMC::PTelemetryWriter writer;
			AMC::PTelemetryHandler handler;
			AMC::PTelemetryChannel core;
			std::unique_ptr<Channel> sdk;

			explicit CRecordingFixture(bool enabled = true)
			{
				writer = std::make_shared<AMC::CTelemetryWriter>(session, clock, enabled);
				handler = std::make_shared<AMC::CTelemetryHandler>(writer);
				core = handler->registerChannel("main.cycle", "Cycle time", LibMCData::eTelemetryChannelType::CustomMarker);
				sdk = std::make_unique<Channel>(handler, "main", "cycle");
			}

			void close()
			{
				sdk.reset();
				core.reset();
				handler.reset();
				writer.reset();
			}

			void record(uint64_t duration)
			{
				auto scope = own(sdk->StartMarkerScope(context));
				clock->advanceMicroseconds(duration);
			}
		};

		auto nextInterval(Iterator& iterator)
		{
			if (!iterator.MoveNext())
				throw std::runtime_error("Expected another completed telemetry interval");
			return own(iterator.GetCurrentInterval());
		}

		std::vector<uint64_t> markerIDs(Iterator& iterator)
		{
			std::vector<uint64_t> ids;
			while (iterator.MoveNext())
				ids.push_back(own(iterator.GetCurrentInterval())->GetMarkerID());
			return ids;
		}

		std::vector<Entry> instants(LibMCData::PTelemetryReader reader, uint64_t from, uint64_t to, uint32_t channel)
		{
			std::vector<Entry> entries;
			reader->QueryInstantMarkers(from, to, channel, entries);
			return entries;
		}
	}

	class CTelemetryHistoryTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TelemetryHistory"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("EmptySession", "Open an empty historic session through the journal SDK", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.history();
				assertTrue(h->GetSessionUUID() == f.id && h->GetChannelCount() == 0 && h->GetLifeTimeInMicroseconds() == 0);
			});
			registerTest("SessionClock", "Return UTC start and end times separated by the archived lifetime", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto first = own(h->GetStartTime());
				auto last = own(h->GetEndTime());
				assertTrue(last->ToMicrosecondsSince1970() == first->ToMicrosecondsSince1970() + 200);
			});
			registerTest("EmptyClock", "Keep start and end equal before the first sample", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.history();
				assertTrue(own(h->GetStartTime())->ToMicrosecondsSince1970() == own(h->GetEndTime())->ToMicrosecondsSince1970());
			});
			registerTest("LateRecording", "Include the quiet period before the first recorded chunk", mandatory, [this]() {
				CTelemetryFixture f;
				f.channel(1, "main.cycle", "Cycle time");
				f.write(4, 100, 150, {{instant, 1, 1, 125, 4}});
				auto h = f.history();
				assertTrue(h->GetLifeTimeInMicroseconds() == 150);
			});
			registerTest("Enumeration", "Enumerate channels by position in stored ID order", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				assertTrue(h->GetChannelCount() == 3 && h->GetChannelIdentifier(0) == "main.cycle");
				assertTrue(h->GetChannelIdentifier(1) == "drive.cycle" && h->GetChannelIdentifier(2) == "main.idle");
			});
			registerTest("FirstDescription", "Resolve the first channel without an off-by-one error", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				assertTrue(h->GetChannelDescription("main.cycle") == "Cycle time");
			});
			registerTest("SparseDescription", "Resolve stored IDs that exceed the number of channels", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				assertTrue(h->GetChannelDescription("drive.cycle") == "Drive time" && h->GetChannelDescription("main.idle") == "Idle");
			});
			registerTest("MissingDescription", "Report an unknown channel through the SDK", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				expectSDKError(LIBMCENV_ERROR_TELEMETRYCHANNELNOTFOUND, [&]() { h->GetChannelDescription("missing"); });
			});
			registerTest("ExactName", "Keep qualified lookups case sensitive and namespace specific", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				assertTrue(h->HasChannel("main.cycle") && h->HasChannel("drive.cycle"));
				assertTrue(!h->HasChannel("cycle") && !h->HasChannel("MAIN.CYCLE"));
			});
			registerTest("ChannelBounds", "Reject an out-of-range enumeration position", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				expectDataError(LIBMCDATA_ERROR_INVALIDVARIABLEINDEX, [&]() { h->GetChannelIdentifier(3); });
			});
			registerTest("NullReader", "Reject an empty telemetry reader", mandatory, [this]() {
				CTelemetryFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { Handler(nullptr, f.clock, ""); });
			});
			registerTest("NullClock", "Require a clock when constructing the SDK handler", mandatory, [this]() {
				CTelemetryFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { Handler(f.reader(), nullptr, ""); });
			});
			registerTest("Snapshot", "A new reader sees channel registrations after an earlier snapshot", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.history();
				f.channel(2, "main.new", "New");
				assertTrue(!h->HasChannel("main.new") && f.history()->HasChannel("main.new"));
			});
			registerTest("ReopenHistory", "Preserve session identity and channel metadata across database reopen", mandatory, [this]() {
				CTelemetryFixture f;
				f.sample();
				f.reopen();
				auto h = f.history();
				assertTrue(h->GetSessionUUID() == f.id && h->GetChannelDescription("drive.cycle") == "Drive time");
			});
		}
	};

	class CTelemetryIntervalsTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TelemetryIntervals"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("CompletionOrder", "Return completed intervals in end-marker order across chunks", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto it = own(h->QueryIntervalsFromTimeRange("", 0, 200));
				assertTrue(markerIDs(*it) == std::vector<uint64_t>({1, 2, 3, 4}));
			});
			registerTest("FilterChannel", "Filter by qualified channel across the full session", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto it = own(h->QueryIntervalsFromTimeRange("main.cycle", 0, 200));
				assertTrue(markerIDs(*it) == std::vector<uint64_t>({1, 3, 4}));
			});
			registerTest("SparseChannel", "Return the actual channel identifier for a sparse stored ID", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto it = own(h->QueryIntervalsFromTimeRange("drive.cycle", 0, 200));
				auto item = nextInterval(*it);
				assertTrue(item->GetChannelIdentifier() == "drive.cycle" && item->GetMarkerID() == 2 && !it->MoveNext());
			});
			registerTest("Payload", "Preserve timestamps and the full context of the opening marker", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto it = own(h->QueryIntervalsFromTimeRange("", 0, 200));
				auto item = nextInterval(*it);
				assertTrue(item->GetStartTimestamp() == 10 && item->GetEndTimestamp() == 30);
				assertTrue(item->GetDuration() == 20 && item->GetContextData() == context);
			});
			registerTest("InclusiveEndpoints", "Include an interval exactly on both query endpoints", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto it = own(h->QueryIntervalsFromTimeRange("", 10, 30));
				assertTrue(it->Count() == 1 && nextInterval(*it)->GetMarkerID() == 1);
			});
			registerTest("PartialPairs", "Exclude an interval if either endpoint falls outside the query", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				assertTrue(own(h->QueryIntervalsFromTimeRange("", 11, 30))->Count() == 0);
				assertTrue(own(h->QueryIntervalsFromTimeRange("", 10, 29))->Count() == 0);
			});
			registerTest("CrossChunk", "Join a pair whose ends occupy different stored chunks", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto it = own(h->QueryIntervalsFromTimeRange("main.cycle", 50, 110));
				auto item = nextInterval(*it);
				assertTrue(item->GetMarkerID() == 3 && item->GetDuration() == 60 && item->GetContextData() == 33);
			});
			registerTest("Incomplete", "Ignore an unclosed interval at the end of the session", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				assertTrue(own(h->QueryIntervalsFromTimeRange("drive.cycle", 151, 200))->Count() == 0);
			});
			registerTest("TrailingWindow", "Compute a relative interval window from the stored end", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto it = own(h->QueryIntervalsFromTimeDelta("", 80));
				assertTrue(it->Count() == 1 && nextInterval(*it)->GetMarkerID() == 4);
			});
			registerTest("LongWindow", "Clamp a delta larger than the lifetime at session start", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				assertTrue(own(h->QueryIntervalsFromTimeDelta("", UINT64_MAX))->Count() == 4);
			});
			registerTest("ZeroWindow", "A zero delta only queries the last timestamp", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				assertTrue(own(h->QueryIntervalsFromTimeDelta("", 0))->Count() == 0);
			});
			registerTest("UnknownChannel", "Reject unknown filters for absolute and relative queries", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				expectSDKError(LIBMCENV_ERROR_TELEMETRYCHANNELNOTFOUND, [&]() { own(h->QueryIntervalsFromTimeRange("missing", 0, 1)); });
				expectSDKError(LIBMCENV_ERROR_TELEMETRYCHANNELNOTFOUND, [&]() { own(h->QueryIntervalsFromTimeDelta("missing", 1)); });
			});
			registerTest("ReusedMarkerIDs", "Keep the same marker ID independent across channels", mandatory, [this]() {
				CTelemetryFixture f;
				f.channel(1, "main.cycle", "Cycle time");
				f.channel(2, "drive.cycle", "Drive");
				f.write(0, 0, 100, {{start, 1, 5, 1, 10}, {start, 2, 5, 3, 20}, {finish, 1, 5, 9, 0}, {finish, 2, 5, 20, 0}});
				auto it = own(f.history()->QueryIntervalsFromTimeRange("", 0, 200));
				auto a = nextInterval(*it);
				auto b = nextInterval(*it);
				assertTrue(a->GetDuration() == 8 && a->GetContextData() == 10 && b->GetDuration() == 17 && b->GetContextData() == 20);
			});
			registerTest("WrongChannelEnd", "Never pair markers from unrelated channels", mandatory, [this]() {
				CTelemetryFixture f;
				f.channel(1, "main.cycle", "Cycle time");
				f.channel(2, "other", "Other");
				f.write(0, 0, 100, {{start, 1, 2, 10, 4}, {finish, 2, 2, 20, 0}});
				auto it = own(f.history()->QueryIntervalsFromTimeRange("", 0, 200));
				assertTrue(it->Count() == 0);
			});
			registerTest("DuplicateEnd", "Consume a start marker only once", mandatory, [this]() {
				CTelemetryFixture f;
				f.channel(1, "main.cycle", "Cycle time");
				f.write(0, 0, 100, {{start, 1, 2, 10, 4}, {finish, 1, 2, 20, 0}, {finish, 1, 2, 30, 0}});
				auto it = own(f.history()->QueryIntervalsFromTimeRange("", 0, 200));
				assertTrue(it->Count() == 1 && nextInterval(*it)->GetEndTimestamp() == 20);
			});
			registerTest("BackwardTimestamp", "Ignore a backwards timestamp and allow the correct end to follow", mandatory, [this]() {
				CTelemetryFixture f;
				f.channel(1, "main.cycle", "Cycle time");
				f.write(0, 0, 100, {{start, 1, 2, 20, 4}, {finish, 1, 2, 10, 0}, {finish, 1, 2, 21, 0}});
				auto it = own(f.history()->QueryIntervalsFromTimeRange("", 0, 200));
				assertTrue(it->Count() == 1 && nextInterval(*it)->GetDuration() == 1);
			});
			registerTest("SameTick", "Keep a completed zero-duration interval distinct from an instant marker", mandatory, [this]() {
				CTelemetryFixture f;
				f.channel(1, "main.cycle", "Cycle time");
				f.write(0, 0, 100, {{start, 1, 5, 10, 1}, {finish, 1, 5, 10, 1}});
				auto it = own(f.history()->QueryIntervalsFromTimeRange("", 0, 200));
				assertTrue(it->Count() == 1 && nextInterval(*it)->GetDuration() == 0);
			});
			registerTest("BeforeFirst", "Reject current access before moving the iterator", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto it = own(h->QueryIntervalsFromTimeRange("", 0, 200));
				expectSDKError(LIBMCENV_ERROR_INVALIDITERATOR, [&]() { own(it->GetCurrentInterval()); });
				expectSDKError(LIBMCENV_ERROR_INVALIDITERATOR, [&]() { own(it->GetCurrent()); });
			});
			registerTest("IteratorClone", "Clone an interval snapshot and traverse it independently", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto it = own(h->QueryIntervalsFromTimeRange("", 0, 200));
				auto item = nextInterval(*it);
				auto clone = own(it->Clone());
				assertTrue(clone->Count() == 4 && clone->MoveNext());
				auto generic = own(clone->GetCurrent());
				auto typed = dynamic_cast<Interval*>(generic.get());
				assertTrue(typed && typed->GetMarkerID() == item->GetMarkerID());
				assertTrue(nextInterval(*it)->GetMarkerID() == 2 && typed->GetMarkerID() == 1);
			});
			registerTest("ReverseTraversal", "Move back to the first result and preserve it at the boundary", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto it = own(h->QueryIntervalsFromTimeRange("", 0, 200));
				auto item = nextInterval(*it);
				nextInterval(*it);
				assertTrue(it->MovePrevious() && !it->MovePrevious());
				assertTrue(own(it->GetCurrentInterval())->GetMarkerID() == item->GetMarkerID());
			});
			registerTest("DetachedValue", "Keep interval values alive after releasing their iterator and handler", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto it = own(h->QueryIntervalsFromTimeRange("", 0, 200));
				auto item = nextInterval(*it);
				it.reset();
				h.reset();
				assertTrue(item->GetChannelIdentifier() == "main.cycle" && item->GetContextData() == context);
			});
			registerTest("NullInterval", "Reject a null interval without changing the iterator", mandatory, [this]() {
				LibMCEnv::Impl::CTelemetryIntervalIterator it;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { it.AddInterval(nullptr); });
				assertTrue(it.Count() == 0);
			});
		}
	};

	class CTelemetryStatisticsTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TelemetryStatistics"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("Counts", "Count completed intervals and instant events separately", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto stats = own(h->GetChannelStatistics("main.cycle", 0, 0));
				assertTrue(stats->GetChannelIdentifier() == "main.cycle" && stats->GetIntervalCount() == 3 && stats->GetInstantMarkerCount() == 3);
			});
			registerTest("Durations", "Aggregate across chunks with integer microsecond averaging", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto stats = own(h->GetChannelStatistics("main.cycle", 0, 0));
				assertTrue(stats->GetTotalDuration() == 101 && stats->GetAverageDuration() == 33);
				assertTrue(stats->GetMinDuration() == 20 && stats->GetMaxDuration() == 60);
			});
			registerTest("SecondChannel", "Keep per-channel totals isolated and ignore unfinished intervals", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto stats = own(h->GetChannelStatistics("drive.cycle", 0, 0));
				assertTrue(stats->GetTotalDuration() == 60 && stats->GetIntervalCount() == 1 && stats->GetInstantMarkerCount() == 1);
			});
			registerTest("ClosedWindow", "Count only fully enclosed pairs and in-range instants", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto stats = own(h->GetChannelStatistics("main.cycle", 30, 110));
				assertTrue(stats->GetIntervalCount() == 1 && stats->GetInstantMarkerCount() == 1 && stats->GetTotalDuration() == 60);
			});
			registerTest("ThroughEnd", "Treat zero end as the end of the recording", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto stats = own(h->GetChannelStatistics("main.cycle", 120, 0));
				assertTrue(stats->GetIntervalCount() == 1 && stats->GetTotalDuration() == 21 && stats->GetInstantMarkerCount() == 1);
			});
			registerTest("IdleChannel", "Return zero durations and counts for a known idle channel", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto stats = own(h->GetChannelStatistics("main.idle", 0, 0));
				assertTrue(stats->GetIntervalCount() == 0 && stats->GetInstantMarkerCount() == 0);
				assertTrue(stats->GetAverageDuration() == 0 && stats->GetTotalDuration() == 0);
				assertTrue(stats->GetMinDuration() == 0 && stats->GetMaxDuration() == 0);
			});
			registerTest("InstantOnly", "Avoid dividing by zero for an instant-only range", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				auto stats = own(h->GetChannelStatistics("main.cycle", 30, 30));
				assertTrue(stats->GetInstantMarkerCount() == 1 && stats->GetIntervalCount() == 0 && stats->GetAverageDuration() == 0);
			});
			registerTest("MissingChannel", "Reject a statistics query for an unknown channel", mandatory, [this]() {
				CTelemetryFixture f;
				auto h = f.sample();
				expectSDKError(LIBMCENV_ERROR_TELEMETRYCHANNELNOTFOUND, [&]() { own(h->GetChannelStatistics("absent", 0, 0)); });
			});
			registerTest("LateStatistics", "Include measurements recorded after a quiet initial period", mandatory, [this]() {
				CTelemetryFixture f;
				f.channel(1, "main.cycle", "Cycle time");
				f.write(5, 500, 600, {{start, 1, 1, 530, 2}, {finish, 1, 1, 570, 0}});
				auto h = f.history();
				assertTrue(own(h->GetChannelStatistics("main.cycle", 0, 0))->GetTotalDuration() == 40);
				assertTrue(own(h->QueryIntervalsFromTimeDelta("", 70))->Count() == 1);
			});
			registerTest("ReopenStatistics", "Keep aggregate values stable after closing and reopening the journal", mandatory, [this]() {
				CTelemetryFixture f;
				f.sample();
				f.reopen();
				auto stats = own(f.history()->GetChannelStatistics("main.cycle", 0, 0));
				assertTrue(stats->GetTotalDuration() == 101 && stats->GetIntervalCount() == 3 && stats->GetInstantMarkerCount() == 3);
			});
		}
	};

	class CTelemetryChannelsTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TelemetryChannels"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ChannelIdentity", "Bind parent and local name to the registered core channel", mandatory, [this]() {
				CRecordingFixture f;
				assertTrue(f.sdk->GetParent() == "main" && f.sdk->GetIdentifier() == "cycle");
				assertTrue(f.sdk->GetGlobalIdentifier() == f.core->getChannelIdentifier());
			});
			registerTest("ScopeIdentity", "Return qualified channel identity on a live SDK scope", mandatory, [this]() {
				CRecordingFixture f;
				auto scope = own(f.sdk->StartMarkerScope(context));
				assertTrue(scope->GetParent() == "main" && scope->GetIdentifier() == "cycle");
				assertTrue(scope->GetGlobalIdentifier() == f.sdk->GetGlobalIdentifier());
			});
			registerTest("ScopeStart", "Keep the opening timestamp fixed as the clock advances", mandatory, [this]() {
				CRecordingFixture f;
				auto scope = own(f.sdk->StartMarkerScope(context));
				f.clock->advanceMicroseconds(500);
				assertTrue(scope->GetStartTimestamp() == 1 && scope->GetMarkerID() != 0);
			});
			registerTest("SharedIDs", "Assign distinct marker IDs across channels and marker types", mandatory, [this]() {
				CRecordingFixture f;
				auto scope = own(f.sdk->StartMarkerScope(context));
				auto other = f.handler->registerChannel("drive.cycle", "Drive", LibMCData::eTelemetryChannelType::RemoteQuery);
				auto id = other->createInstantMarker(3);
				assertTrue(id > scope->GetMarkerID() && f.sdk->CreateInstantMarker(1) > id);
			});
			registerTest("TypeRoundTrip", "Preserve all seven channel types across SDK, database and string conversions", mandatory, [this]() {
				for (auto type : {ChannelType::CustomMarker, ChannelType::RemoteQuery, ChannelType::StateExecution,
					ChannelType::StateRepeatDelay, ChannelType::SignalQueue, ChannelType::SignalProcessing, ChannelType::SignalAcknowledgement}) {
					auto data = Channel::mapEnvChannelTypeToDataChannelType(type);
					assertTrue(Channel::mapDataChannelTypeToEnvChannelType(data) == type);
					assertTrue(Channel::mapChannelTypeStringToEnvChannelType(Channel::mapEnvChannelTypeToTypeString(type)) == type);
				}
			});
			registerTest("InvalidType", "Reject unrecognized SDK and stored channel types", mandatory, [this]() {
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { Channel::mapEnvChannelTypeToDataChannelType(static_cast<ChannelType>(999)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { Channel::mapDataChannelTypeToEnvChannelType(static_cast<LibMCData::eTelemetryChannelType>(999)); });
			});
			registerTest("InvalidTypeString", "Reject an unknown channel type string", mandatory, [this]() {
				expectError(LIBMC_ERROR_INVALIDTELEMETRYCHANNELTYPE, [&]() { Channel::mapChannelTypeStringToEnvChannelType("invalid"); });
			});
			registerTest("NullHandler", "Require a telemetry handler for a channel", mandatory, [this]() {
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { Channel(nullptr, "main", "cycle"); });
			});
			registerTest("MissingScopeChannel", "Fail before opening a scope on an unregistered channel", mandatory, [this]() {
				CRecordingFixture f;
				Channel other(f.handler, "main", "absent");
				expectError(LIBMC_ERROR_TELEMETRYCHANNELNOTFOUND, [&]() { own(other.StartMarkerScope(1)); });
				assertTrue(f.core->getTotalMarkersCreated() == 0);
			});
			registerTest("MissingInstantChannel", "Fail before recording an instant on an unregistered channel", mandatory, [this]() {
				CRecordingFixture f;
				Channel other(f.handler, "drive", "cycle");
				expectError(LIBMC_ERROR_TELEMETRYCHANNELNOTFOUND, [&]() { other.CreateInstantMarker(1); });
				assertTrue(f.core->getTotalMarkersCreated() == 0);
			});
			registerTest("DuplicateRecovery", "Preserve the original channel and allow the next registration", mandatory, [this]() {
				CRecordingFixture f;
				expectError(LIBMC_ERROR_TELEMETRYCHANNELALREADYEXISTS, [&]() { f.handler->registerChannel("main.cycle", "Other", LibMCData::eTelemetryChannelType::CustomMarker); });
				auto next = f.handler->registerChannel("main.power", "Power", LibMCData::eTelemetryChannelType::CustomMarker);
				assertTrue(next->getChannelIndex() == 2 && f.handler->findChannelByUUID(f.core->getChannelUUID()) == f.core);
			});
			registerTest("StateChannel", "Register and record through the state environment", mandatory, [this]() {
				CEnvironmentFixture f;
				auto channel = own(f.state.RegisterTelemetryChannel("cycle", "Cycle", ChannelType::CustomMarker));
				auto scope = own(channel->StartMarkerScope(42));
				auto id = channel->CreateInstantMarker(3);
				assertTrue(scope->GetGlobalIdentifier() == "main.cycle" && id != scope->GetMarkerID());
			});
			registerTest("DriverChannel", "Keep driver and state recordings independent", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				auto a = own(f.state.RegisterTelemetryChannel("cycle", "Cycle", ChannelType::CustomMarker));
				auto b = own(driver->RegisterTelemetryChannel("cycle", "Cycle", ChannelType::CustomMarker));
				auto scope = own(b->StartMarkerScope(7));
				assertTrue(scope->GetGlobalIdentifier() == "drive.cycle" && scope->GetMarkerID() != a->CreateInstantMarker(7));
			});
			registerTest("SharedLookup", "Find an existing channel and write through both SDK handles", mandatory, [this]() {
				CEnvironmentFixture f;
				auto a = own(f.state.RegisterTelemetryChannel("cycle", "Cycle", ChannelType::CustomMarker));
				auto b = own(f.state.FindTelemetryChannel("cycle", true));
				a->CreateInstantMarker(1);
				b->CreateInstantMarker(2);
				assertTrue(f.system()->getTelemetryHandlerInstance()->findChannelByIdentifier("main.cycle", true)->getTotalMarkersCreated() == 2);
			});
		}
	};

	class CTelemetryRecordingTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TelemetryRecording"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ArchiveRetry", "Keep the queued chunk available after a failed archive write", mandatory, [this]() {
				CRecordingFixture f;
				// Occupy ID 1 to force a deterministic SQLite unique constraint failure.
				f.write(1, 0, 20, {{instant, 1, 1, 10, 123}});
				f.sdk->CreateInstantMarker(456);
				auto first = f.writer->getOrCreateChunkByTimestamp(1);
				f.clock->advanceMicroseconds(2 * minute);
				f.sdk->CreateInstantMarker(789);
				for (int attempt = 0; attempt < 2; ++attempt) {
					bool failed = false;
					try {
						f.handler->archiveOldChunksToDB();
					}
					catch (const LibMCData::ELibMCDataException&) {
						failed = true;
					}
					assertTrue(failed && !first->hasBeenArchived());
				}
				f.close();
				auto entries = instants(f.reader(), 0, 3 * minute, 1);
				assertTrue(entries.size() == 2 && entries[0].m_ContextData == 123 && entries[1].m_ContextData == 789);
			});
			registerTest("ConcurrentWriters", "Keep instant IDs unique and all contexts intact across concurrent producers", mandatory, [this]() {
				CRecordingFixture f;
				std::vector<std::future<void>> tasks;
				for (uint64_t worker = 0; worker < 4; ++worker) {
					tasks.emplace_back(std::async(std::launch::async, [&, worker]() {
						for (uint64_t i = 0; i < 32; ++i)
							f.core->createInstantMarker(worker * 32 + i);
					}));
				}
				for (auto& task : tasks)
					task.get();
				assertTrue(f.core->getTotalMarkersCreated() == 128);
				f.close();
				auto entries = instants(f.reader(), 0, 1, 1);
				std::set<uint64_t> ids, contexts;
				for (const auto& entry : entries) {
					ids.insert(entry.m_MarkerID);
					contexts.insert(entry.m_ContextData);
				}
				assertTrue(entries.size() == 128 && ids.size() == 128 && contexts.size() == 128);
				assertTrue(*contexts.begin() == 0 && *contexts.rbegin() == 127);
			});
			registerTest("ScopeUnwind", "Close a scoped marker while unwinding an exception", mandatory, [this]() {
				CRecordingFixture f;
				struct Abort {};
				try {
					auto scope = own(f.sdk->StartMarkerScope(3));
					f.clock->advanceMicroseconds(17);
					throw Abort{};
				}
				catch (const Abort&) {}
				f.close();
				auto it = own(f.history()->QueryIntervalsFromTimeRange("", 0, 200));
				assertTrue(it->Count() == 1 && nextInterval(*it)->GetDuration() == 17);
			});
			registerTest("ArchivedSnapshot", "Keep an older reader stable across the final flush", mandatory, [this]() {
				CRecordingFixture f;
				f.record(7);
				auto before = f.reader();
				f.close();
				assertTrue(before->GetChunkCount() == 0 && f.reader()->GetChunkCount() == 1);
			});
			registerTest("QuietStart", "Preserve timestamps after multiple empty buckets at session start", mandatory, [this]() {
				CRecordingFixture f;
				f.clock->advanceMicroseconds(3 * minute);
				f.record(42);
				f.close();
				auto h = f.history();
				auto it = own(h->QueryIntervalsFromTimeDelta("main.cycle", 42));
				assertTrue(h->GetLifeTimeInMicroseconds() == 3 * minute + 43);
				assertTrue(it->Count() == 1 && nextInterval(*it)->GetStartTimestamp() == 3 * minute + 1);
			});
			registerTest("ScopeAfterChannelRelease", "Finish a scope after its SDK channel handle is released", mandatory, [this]() {
				CRecordingFixture f;
				auto scope = own(f.sdk->StartMarkerScope(context));
				f.sdk.reset();
				f.clock->advanceMicroseconds(13);
				scope.reset();
				f.close();
				auto it = own(f.history()->QueryIntervalsFromTimeRange("", 0, 200));
				assertTrue(it->Count() == 1 && nextInterval(*it)->GetDuration() == 13);
			});
			registerTest("LiveDuration", "Update the longest duration only when the SDK scope is released", mandatory, [this]() {
				CRecordingFixture f;
				auto scope = own(f.sdk->StartMarkerScope(context));
				f.clock->advanceMicroseconds(75);
				assertTrue(f.core->getMaxDurationInMicroseconds() == 0);
				scope.reset();
				assertTrue(f.core->getMaxDurationInMicroseconds() == 75);
			});
			registerTest("MixedMarkers", "Keep instant events from reducing the maximum interval duration", mandatory, [this]() {
				CRecordingFixture f;
				f.record(27);
				f.sdk->CreateInstantMarker(9);
				f.record(8);
				uint64_t total = 0, longest = 0;
				f.core->getStatistics(total, longest);
				assertTrue(total == 3 && longest == 27);
			});
			registerTest("ShortSession", "Persist a completed interval before the first chunk rollover", mandatory, [this]() {
				CRecordingFixture f;
				f.record(42);
				f.close();
				auto h = f.history();
				auto it = own(h->QueryIntervalsFromTimeRange("main.cycle", 0, 100));
				auto item = nextInterval(*it);
				assertTrue(item->GetDuration() == 42 && item->GetContextData() == context);
			});
			registerTest("FinalTimestamp", "Stop a partial chunk at shutdown instead of the next minute", mandatory, [this]() {
				CRecordingFixture f;
				f.record(42);
				f.close();
				auto h = f.history();
				assertTrue(h->GetLifeTimeInMicroseconds() == 43 && own(h->QueryIntervalsFromTimeDelta("", 42))->Count() == 1);
			});
			registerTest("InstantAtShutdown", "Keep the final instant marker and its 64-bit user context", mandatory, [this]() {
				CRecordingFixture f;
				auto id = f.sdk->CreateInstantMarker(context);
				f.close();
				auto entries = instants(f.reader(), 0, 1, 1);
				assertTrue(entries.size() == 1 && entries[0].m_MarkerID == id && entries[0].m_ContextData == context);
			});
			registerTest("TwoOpenChunks", "Flush both writable chunks when a session closes", mandatory, [this]() {
				CRecordingFixture f;
				f.record(minute + 2);
				f.close();
				assertTrue(f.reader()->GetChunkCount() == 2);
				assertTrue(own(f.history()->GetChannelStatistics("main.cycle", 0, 0))->GetTotalDuration() == minute + 2);
			});
			registerTest("IdleBuckets", "Skip empty buckets while retaining a long cross-chunk interval", mandatory, [this]() {
				CRecordingFixture f;
				f.record(3 * minute);
				f.close();
				std::vector<uint32_t> chunks;
				f.reader()->FindChunksInTimeRange(0, 4 * minute, chunks);
				assertTrue(chunks == std::vector<uint32_t>({1, 4}) && f.reader()->GetChunkCount() == 2);
				assertTrue(own(f.history()->GetChannelStatistics("main.cycle", 0, 0))->GetTotalDuration() == 3 * minute);
			});
			registerTest("ArchiveThenClose", "Join an archived opening marker to an end marker in the final chunk", mandatory, [this]() {
				CRecordingFixture f;
				auto scope = own(f.sdk->StartMarkerScope(context));
				f.clock->advanceMicroseconds(2 * minute);
				scope.reset();
				f.handler->archiveOldChunksToDB();
				assertTrue(f.reader()->GetChunkCount() == 1);
				f.close();
				assertTrue(f.reader()->GetChunkCount() == 2);
				assertTrue(own(f.history()->GetChannelStatistics("main.cycle", 0, 0))->GetTotalDuration() == 2 * minute);
			});
			registerTest("ArchiveTwice", "Do not archive a sealed chunk twice", mandatory, [this]() {
				CRecordingFixture f;
				f.record(20);
				f.clock->advanceMicroseconds(2 * minute);
				f.sdk->CreateInstantMarker(7);
				f.handler->archiveOldChunksToDB();
				f.handler->archiveOldChunksToDB();
				assertTrue(f.reader()->GetChunkCount() == 1 && f.reader()->ReadChunkData(1)->GetEntryCount() == 2);
			});
			registerTest("NoEvents", "Closing a registered but unused channel creates no chunks", mandatory, [this]() {
				CRecordingFixture f;
				f.close();
				assertTrue(f.reader()->GetChunkCount() == 0 && f.history()->HasChannel("main.cycle"));
			});
			registerTest("Disabled", "Keep live counts while suppressing all archived entries", mandatory, [this]() {
				CRecordingFixture f(false);
				f.record(50);
				f.sdk->CreateInstantMarker(context);
				assertTrue(f.core->getTotalMarkersCreated() == 2 && f.core->getMaxDurationInMicroseconds() == 50);
				f.close();
				assertTrue(f.reader()->GetChunkCount() == 0 && f.history()->GetChannelCount() == 1);
			});
			registerTest("NestedScopes", "Complete two overlapping intervals in reverse creation order", mandatory, [this]() {
				CRecordingFixture f;
				auto scope = own(f.sdk->StartMarkerScope(context));
				f.clock->advanceMicroseconds(4);
				f.record(8);
				scope.reset();
				f.close();
				auto it = own(f.history()->QueryIntervalsFromTimeRange("", 0, 200));
				assertTrue(nextInterval(*it)->GetDuration() == 8 && nextInterval(*it)->GetDuration() == 12);
			});
			registerTest("MoveAssignment", "Close the displaced scope exactly once before adopting the new one", mandatory, [this]() {
				CRecordingFixture f;
				{
					auto oldScope = f.core->startIntervalScope(1);
					f.clock->advanceMicroseconds(10);
					auto newScope = f.core->startIntervalScope(2);
					oldScope = std::move(newScope);
					assertTrue(f.core->getMaxDurationInMicroseconds() == 10);
					f.clock->advanceMicroseconds(3);
				}
				f.close();
				auto it = own(f.history()->QueryIntervalsFromTimeRange("", 0, 200));
				assertTrue(it->Count() == 2 && nextInterval(*it)->GetDuration() == 10 && nextInterval(*it)->GetDuration() == 3);
			});
			registerTest("ReopenRecording", "Read recorded markers using a newly opened data model", mandatory, [this]() {
				CRecordingFixture f;
				f.record(74);
				f.sdk->CreateInstantMarker(8);
				f.close();
				f.reopen();
				auto stats = own(f.history()->GetChannelStatistics("main.cycle", 0, 0));
				assertTrue(stats->GetIntervalCount() == 1 && stats->GetTotalDuration() == 74 && stats->GetInstantMarkerCount() == 1);
			});
			registerTest("FailedDoubleFinish", "A rejected second finish does not persist a duplicate end", mandatory, [this]() {
				CRecordingFixture f;
				auto marker = f.core->startIntervalMarker(1);
				f.clock->advanceMicroseconds(8);
				marker->finishMarker();
				expectError(LIBMC_ERROR_TELEMETRYMARKERHASALREADYBEENFINISHED, [&]() { marker->finishMarker(); });
				f.close();
				assertTrue(f.reader()->ReadChunkData(1)->GetEntryCount() == 2);
			});
			registerTest("OpenAtClose", "Ignore a recorded start that never received a matching end", mandatory, [this]() {
				CRecordingFixture f;
				auto marker = f.core->startIntervalMarker(1);
				f.close();
				assertTrue(f.reader()->ReadChunkData(1)->GetEntryCount() == 1);
				assertTrue(own(f.history()->QueryIntervalsFromTimeDelta("", 10))->Count() == 0);
			});
		}
	};

	class CTelemetryStorageTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TelemetryStorage"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ChunkCount", "Count only stored chunks when the ID sequence has gaps", mandatory, [this]() {
				CTelemetryFixture f;
				f.sample();
				auto reader = f.reader();
				assertTrue(reader->GetChunkCount() == 2);
			});
			registerTest("ChunkIndex", "Read metadata and entries using the same sparse stored ID", mandatory, [this]() {
				CTelemetryFixture f;
				f.sample();
				auto reader = f.reader();
				uint64_t from = 0, to = 0, count = 0;
				reader->GetChunkInformation(2, from, to, count);
				auto chunk = reader->ReadChunkData(2);
				assertTrue(chunk->GetChunkIndex() == 2 && from == 100 && to == 200 && count == 5);
				assertTrue(chunk->GetStartTimeStamp() == from && chunk->GetEndTimeStamp() == to && chunk->GetEntryCount() == count);
			});
			registerTest("MissingBucket", "Reject metadata and entry requests for a gap in stored IDs", mandatory, [this]() {
				CTelemetryFixture f;
				f.sample();
				auto reader = f.reader();
				uint64_t from = 0, to = 0, count = 0;
				expectDataError(LIBMCDATA_ERROR_INVALIDCHUNKINDEX, [&]() { reader->GetChunkInformation(1, from, to, count); });
				expectDataError(LIBMCDATA_ERROR_JOURNALCHUNKNOTFOUND, [&]() { reader->ReadChunkData(1); });
			});
			registerTest("DistantIndex", "Find a sparse chunk without counting the intervening idle time as data", mandatory, [this]() {
				CTelemetryFixture f;
				f.channel(1, "main.cycle", "Cycle time");
				f.write(6000, 100, 200, {{instant, 1, 1, 100, 42}});
				auto reader = f.reader();
				std::vector<uint32_t> chunks;
				reader->FindChunksInTimeRange(100, 100, chunks);
				assertTrue(reader->GetChunkCount() == 1 && chunks == std::vector<uint32_t>{6000});
			});
			registerTest("RangeEdges", "Include both adjacent chunks at their shared query boundary", mandatory, [this]() {
				CTelemetryFixture f;
				f.sample();
				auto reader = f.reader();
				std::vector<uint32_t> chunks;
				reader->FindChunksInTimeRange(99, 100, chunks);
				assertTrue(chunks == std::vector<uint32_t>({0, 2}));
			});
			registerTest("OutsideRange", "Return no chunk after the session end", mandatory, [this]() {
				CTelemetryFixture f;
				f.sample();
				auto reader = f.reader();
				std::vector<uint32_t> chunks;
				reader->FindChunksInTimeRange(201, 202, chunks);
				assertTrue(chunks.empty());
			});
			registerTest("RawContext", "Read back all entry fields through the generated data bindings", mandatory, [this]() {
				CTelemetryFixture f;
				f.sample();
				auto reader = f.reader();
				std::vector<Entry> entries;
				reader->ReadChunkData(0)->GetEntries(entries);
				assertTrue(entries.size() == 8 && entries[1].m_MarkerID == 1 && entries[1].m_EntryType == start);
				assertTrue(entries[1].m_ContextData == context && entries[1].m_TimeStamp == 10 && entries[1].m_ChannelIndex == 1);
			});
			registerTest("InstantFilter", "Include both boundaries and exclude instant markers of other channels", mandatory, [this]() {
				CTelemetryFixture f;
				f.sample();
				auto reader = f.reader();
				auto entries = instants(reader, 30, 200, 1);
				assertTrue(entries.size() == 2 && entries[0].m_ContextData == context && entries[1].m_TimeStamp == 200);
			});
			registerTest("InstantWildcard", "Return all instant markers in chronological fixture order", mandatory, [this]() {
				CTelemetryFixture f;
				f.sample();
				auto reader = f.reader();
				auto entries = instants(reader, 0, 200, UINT32_MAX);
				assertTrue(entries.size() == 4 && entries[2].m_ChannelIndex == 7 && entries[3].m_MarkerID == 13);
			});
			registerTest("UnknownFilter", "Return no matches for a missing numeric channel", mandatory, [this]() {
				CTelemetryFixture f;
				f.sample();
				auto reader = f.reader();
				assertTrue(instants(reader, 0, 200, 88).empty());
				std::vector<LibMCData::sTelemetryIntervalData> intervals;
				reader->QueryIntervals(0, 200, 88, intervals);
				assertTrue(intervals.empty());
			});
			registerTest("ReversedChunk", "Reject reversed time bounds without publishing a chunk", mandatory, [this]() {
				CTelemetryFixture f;
				f.channel(1, "main.cycle", "Cycle time");
				expectDataError(LIBMCDATA_ERROR_INVALIDPARAM, [&]() { f.write(0, 30, 20, {{instant, 1, 1, 21, 0}}); });
				assertTrue(f.reader()->GetChunkCount() == 0);
			});
			registerTest("EmptyChunk", "Skip zero-entry writes without creating index gaps in the result", mandatory, [this]() {
				CTelemetryFixture f;
				f.channel(1, "main.cycle", "Cycle time");
				f.write(0, 0, 99, {});
				f.write(1, 100, 199, {{instant, 1, 1, 110, 0}});
				assertTrue(f.reader()->GetChunkCount() == 1);
			});
			registerTest("ReadOnlyBoundary", "Keep two writable buckets and seal only the oldest on rollover", mandatory, [this]() {
				CRecordingFixture f;
				auto first = f.writer->getOrCreateChunkByTimestamp(minute - 1);
				auto second = f.writer->getOrCreateChunkByTimestamp(minute);
				assertTrue(!first->isReadOnly() && first->getChunkID() == 1 && second->getChunkID() == 2);
				f.writer->getOrCreateChunkByTimestamp(2 * minute);
				assertTrue(first->isReadOnly() && !second->isReadOnly());
			});
			registerTest("SealedWrite", "Reject writes to a sealed chunk without losing stored markers", mandatory, [this]() {
				CRecordingFixture f;
				f.sdk->CreateInstantMarker(18);
				auto first = f.writer->getOrCreateChunkByTimestamp(1);
				f.writer->getOrCreateChunkByTimestamp(2 * minute);
				expectError(LIBMC_ERROR_TELEMETRYCHUNKISREADONLY, [&]() { first->writeEntry({instant, 1, 2, 1, 0}); });
				f.handler->archiveOldChunksToDB();
				assertTrue(first->hasBeenArchived() && f.reader()->ReadChunkData(1)->GetEntryCount() == 1);
			});
			registerTest("EarlyArchive", "Refuse to archive a mutable bucket", mandatory, [this]() {
				CRecordingFixture f;
				auto chunk = f.writer->getOrCreateChunkByTimestamp(1);
				expectError(LIBMC_ERROR_TELEMETRYCHUNKSCANONLYBEARCHIVEDIFREADONLY, [&]() { chunk->writeToArchive(f.session); });
				assertTrue(!chunk->hasBeenArchived());
			});
			registerTest("FutureGuard", "Reject a timestamp more than an hour ahead of the clock", mandatory, [this]() {
				CRecordingFixture f;
				expectError(LIBMC_ERROR_TELEMETRYCHUNKINDEXOUTOFRANGE, [&]() { f.writer->getOrCreateChunkByTimestamp(62 * minute); });
				assertTrue(f.writer->getOrCreateChunkByTimestamp(1)->getChunkID() == 1);
			});
			registerTest("NullSession", "Refuse to construct a writer without a storage session", mandatory, [this]() {
				CTelemetryFixture f;
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { AMC::CTelemetryWriter(nullptr, f.clock, true); });
			});
			registerTest("NullClock", "Refuse to construct a writer without a time source", mandatory, [this]() {
				CTelemetryFixture f;
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { AMC::CTelemetryWriter(f.session, nullptr, true); });
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerTelemetrySDKTests()
{
	registerTestGroup(std::make_shared<CTelemetryHistoryTests>());
	registerTestGroup(std::make_shared<CTelemetryIntervalsTests>());
	registerTestGroup(std::make_shared<CTelemetryStatisticsTests>());
	registerTestGroup(std::make_shared<CTelemetryChannelsTests>());
	registerTestGroup(std::make_shared<CTelemetryRecordingTests>());
	registerTestGroup(std::make_shared<CTelemetryStorageTests>());
}
