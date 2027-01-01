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

#include "amc_unittests_systemfixture.hpp"
#include "amc_statejournalreader.hpp"

#include <fstream>

namespace AMCUnitTest {

	class CJournalReaderTests : public CBehaviorTests {
		using Type = LibMCData::eParameterDataType;
		using Reader = AMC::CStateJournalReader;

		static void writeChunk(LibMCData::PJournalSession session, uint32_t index, uint64_t start)
		{
			AMC::CStateJournalStreamChunk_Dynamic chunk(index, start, start + 79, 3, nullptr);
			chunk.writeEntry(0, start, 10 + index);
			chunk.writeEntry(1, start, -6);
			chunk.writeEntry(2, start, 0);
			chunk.writeEntry(0, start + 40, 20 + index);
			chunk.writeEntry(1, start + 40, 9);
			chunk.writeEntry(2, start + 40, 1);
			AMC::CStateJournalStreamChunk_InMemory(&chunk, nullptr).writeToJournal(session);
		}

		// Release the writer and its database before opening a fresh model.
		static std::string record(CTemporaryDatabase& db, bool empty = false)
		{
			auto model = db.open();
			auto session = model->CreateJournalSession();
			session->CreateVariableInJournalDB("layer", 11, 0, Type::Integer, 1);
			session->CreateVariableInJournalDB("position", 12, 1, Type::Double, 0.25);
			session->CreateVariableInJournalDB("ready", 13, 2, Type::Bool, 1);
			session->CreateVariableAliasInJournalDB("axis", "position");
			if (!empty) {
				writeChunk(session, 0, 100);
				writeChunk(session, 2, 260);
			}
			return session->GetSessionUUID();
		}

	public:
		std::string getTestGroupName() override { return "StateJournalReader"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("OverlappingChunks", "Reject two inclusive intervals sharing an endpoint", mandatory, [this]() {
				CTemporaryDatabase db;
				auto model = db.open();
				auto session = model->CreateJournalSession();
				writeChunk(session, 0, 100);
				writeChunk(session, 1, 179);
				auto source = model->CreateJournalReader(session->GetSessionUUID());
				expectError(LIBMC_ERROR_OVERLAPPINGJOURNALCHUNKTIMESTAMP, [&]() { Reader reader(source, 4096, nullptr); });
			});
			registerTest("CacheQuota", "Oversized chunks fail explicitly without invalidating the recording", mandatory, [this]() {
				CTemporaryDatabase db;
				auto id = record(db);
				auto model = db.open();
				auto source = model->CreateJournalReader(id);
				Reader limited(source, 1, nullptr);
				expectError(LIBMC_ERROR_JOURNALCHUNKMEMORYEXCEEDSQUOTA, [&]() { limited.computeIntegerSample("layer", 100); });
				Reader reader(source, 4096, nullptr);
				assertTrue(reader.computeIntegerSample("layer", 100) == 10);
			});
			registerTest("Reopen", "Reopen SQLite history and recover variable names, types, units and aliases", mandatory, [this]() {
				CTemporaryDatabase db;
				auto id = record(db);
				auto model = db.open();
				Reader reader(model->CreateJournalReader(id), 4096, nullptr);
				assertTrue(reader.getVariableCount() == 3 && !reader.getStartTimeAsUTC().empty());
				assertTrue(reader.getLifeTimeInMicroseconds() == 239);
				Type type;
				std::string name;
				double units;
				reader.getVariableInformation(1, name, type, units);
				assertTrue(name == "position" && type == Type::Double && units == 0.25);
				assertTrue(reader.computeDoubleSample("axis", 139) == -1.5);
				assertTrue(reader.computeIntegerSample("position", 139) == -2);
				assertTrue(reader.computeDoubleSample("position", 140) == 2.25);
				assertTrue(reader.computeIntegerSample("axis", 140) == 2);
				assertTrue(reader.computeIntegerSample("ready", 139) == 0 && reader.computeDoubleSample("ready", 140) == 1);
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { reader.getVariableInformation(3, name, type, units); });
				expectError(LIBMC_ERROR_JOURNALVARIABLENOTFOUND, [&]() { reader.computeDoubleSample("missing", 140); });
			});
			registerTest("SparseChunks", "Preserve chunk indices after a gap and reload evicted chunks", mandatory, [this]() {
				CTemporaryDatabase db;
				auto id = record(db);
				auto model = db.open();
				Reader reader(model->CreateJournalReader(id), 128, nullptr);
				assertTrue(reader.computeIntegerSample("layer", 100) == 10);
				assertTrue(reader.computeDoubleSample("layer", 179) == 20);
				assertTrue(reader.computeIntegerSample("layer", 180) == 0 && reader.computeDoubleSample("layer", 259) == 0);
				assertTrue(reader.computeIntegerSample("layer", 260) == 12 && reader.computeIntegerSample("layer", 339) == 22);
				assertTrue(reader.computeIntegerSample("layer", 340) == 0);
				assertTrue(reader.computeIntegerSample("layer", 139) == 10);
			});
			registerTest("BeforeFirstChunk", "Sampling before the recording returns an empty value", mandatory, [this]() {
				CTemporaryDatabase db;
				auto id = record(db);
				auto model = db.open();
				Reader reader(model->CreateJournalReader(id), 4096, nullptr);
				assertTrue(reader.computeIntegerSample("layer", 99) == 0);
				assertTrue(reader.computeDoubleSample("position", 0) == 0);
			});
			registerTest("Envelope", "Time buckets include both sides of a step and the missing interval", mandatory, [this]() {
				CTemporaryDatabase db;
				auto id = record(db);
				auto model = db.open();
				Reader reader(model->CreateJournalReader(id), 4096, nullptr);
				std::vector<AMC::sJournalEnvelopeSample> samples;
				reader.sampleVariableEnvelope("layer", 100, 340, 3, samples);
				assertTrue(samples.size() == 3 && samples[0].m_nTimeStampInMicroSeconds == 100);
				assertTrue(samples[0].m_dMinValue == 10 && samples[0].m_dMaxValue == 20);
				assertTrue(samples[0].m_dAverageValue == 15 && samples[0].m_dLastValue == 20);
				assertTrue(samples[1].m_dAverageValue == 0 && samples[2].m_dAverageValue == 17);
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { reader.sampleVariableEnvelope("layer", 1, 1, 1, samples); });
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { reader.sampleVariableEnvelope("layer", 1, 2, 0, samples); });
			});
			registerTest("EmptySession", "A session interrupted before its first commit retains its schema", mandatory, [this]() {
				CTemporaryDatabase db;
				auto id = record(db, true);
				auto model = db.open();
				Reader reader(model->CreateJournalReader(id), 4096, nullptr);
				assertTrue(reader.getVariableCount() == 3 && reader.getLifeTimeInMicroseconds() == 0);
				assertTrue(reader.computeDoubleSample("axis", 0) == 0 && reader.computeIntegerSample("layer", 100) == 0);
				expectError(LIBMC_ERROR_INVALIDPARAM, []() { Reader invalid(nullptr, 4096, nullptr); });
			});
			registerTest("InterruptedWrite", "Ignore a partial chunk written before its SQLite index commit", mandatory, [this]() {
				CTemporaryDatabase db;
				auto id = record(db);
				// The writer flushes chunk bytes before inserting the index row.
				size_t files = 0;
				for (const auto& file : std::filesystem::recursive_directory_iterator(db.path())) {
					if (file.path().extension() == ".data" && file.file_size() > 0) {
						std::ofstream out(file.path(), std::ios::binary | std::ios::app);
						out.write("partial", 7);
						out.close();
						assertTrue(out.good());
						++files;
					}
				}
				assertTrue(files == 1, "Expected one populated journal chunk file");
				auto model = db.open();
				Reader reader(model->CreateJournalReader(id), 4096, nullptr);
				assertTrue(reader.getLifeTimeInMicroseconds() == 239);
				assertTrue(reader.computeIntegerSample("layer", 100) == 10 && reader.computeIntegerSample("layer", 339) == 22);
				assertTrue(reader.computeIntegerSample("layer", 340) == 0);
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerJournalReaderTests()
{
	registerTestGroup(std::make_shared<CJournalReaderTests>());
}
