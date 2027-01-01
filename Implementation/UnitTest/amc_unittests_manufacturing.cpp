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

#include "amc_unittests_manufacturingfixture.hpp"
#include "amc_toolpathhandler.hpp"
#include <fstream>

namespace AMCUnitTest {
	namespace {
		using Status = LibMCEnv::eBuildExecutionStatus;
		using Format = LibMCEnv::eImagePixelFormat;

		struct CJobFixture : CManufacturingFixture {
			std::string operatorID = user->getUUID();
			std::unique_ptr<LibMCEnv::Impl::IBuild> job = build(3);

			std::unique_ptr<LibMCEnv::Impl::IBuildExecution> start()
			{
				return own(job->StartExecution("Trial", operatorID));
			}
		};

		std::unique_ptr<LibMCEnv::Impl::IDataTable> measurements(CEnvironmentFixture& f)
		{
			auto table = own(f.state.CreateDataTable());
			table->AddColumn("power", "Laser power", LibMCEnv::eDataTableColumnType::DoubleColumn);
			table->AddColumn("part", "Part index", LibMCEnv::eDataTableColumnType::Int32Column);
			const double power[] = {50.25, 100, 149.75};
			const int32_t parts[] = {1, 2, 1};
			table->SetDoubleColumnValues("power", 3, power);
			table->SetInt32ColumnValues("part", 3, parts);
			return table;
		}

		bool validMeasurements(LibMCEnv::Impl::IDataTable* table)
		{
			if (table->GetRowCount() != 3 || table->GetColumnCount() != 2)
				return false;
			double power[3]{};
			int32_t parts[3]{};
			table->GetDoubleColumnValues("power", 3, nullptr, power);
			table->GetInt32ColumnValues("part", 3, nullptr, parts);
			return power[0] == 50.25 && power[1] == 100 && power[2] == 149.75 &&
				parts[0] == 1 && parts[1] == 2 && parts[2] == 1;
		}

		std::unique_ptr<LibMCEnv::Impl::IImageData> preview(CEnvironmentFixture& f)
		{
			auto image = own(f.state.CreateEmptyImage(3, 2, 120, 240, Format::RGBA32bit));
			image->SetPixel(0, 0, 0xff123456);
			image->SetPixel(2, 1, 0xffabcdef);
			return image;
		}

		bool validPreview(LibMCEnv::Impl::IImageData* image)
		{
			uint32_t width, height;
			image->GetSizeInPixels(width, height);
			return width == 3 && height == 2 && image->GetPixel(0, 0) == 0xff123456 && image->GetPixel(2, 1) == 0xffabcdef;
		}

		Bytes readStream(std::unique_ptr<LibMCEnv::Impl::IStreamReader> reader)
		{
			Bytes bytes(reader->GetSize());
			reader->ReadAllData(bytes.size(), nullptr, bytes.data());
			return bytes;
		}

		// All SDK handles and the first machine context go out of scope before reopening the database.
		struct CRecordedBuild {
			CTemporaryDatabase database;
			std::string buildID, runID, partID, storageID, hash, operatorID;
			uint64_t started = 0, ended = 0;

			CRecordedBuild()
			{
				CManufacturingFixture first(database);
				auto data = first.reference3MF();
				hash = Utils::calculateSHA256FromData(data.data(), data.size());
				auto job = first.uploadJob(data);
				buildID = job->GetBuildUUID();
				storageID = job->GetStorageUUID();
				operatorID = first.user->getUUID();
				job->StoreMetaDataString("batch", "Batch42");
				job->LoadToolpath();
				auto path = own(job->CreateToolpathAccessor());
				auto layer = own(path->LoadLayer(0));
				partID = layer->GetSegmentPartUUID(1);
				job->DisablePart(layer->GetSegmentPartUUID(0));
				auto run = own(job->StartExecution("Print right part", operatorID));
				runID = run->GetUUID();
				started = run->GetStartTimeStampInMicroseconds();
				auto filtered = own(path->LoadLayer(0));
				if (filtered->GetSegmentCount() != 1)
					throw std::runtime_error("Expected exactly one enabled segment");
				run->StoreMetaDataString("printedpart", filtered->GetSegmentPartUUID(0));
				run->StoreDataTable("readings", "Power", measurements(first).get(), nullptr, operatorID);
				run->StorePNGImage("capture", "Capture", preview(first).get(), nullptr, operatorID);
				Bytes trace{0, 7, 255, 0};
				run->AddBinaryData("trace", "Trace", "application/octet-stream", operatorID, trace.size(), trace.data());
				run->SetStatusToFinished();
				ended = run->GetEndTimeStampInMicroseconds();
			}
		};

		rapidjson::Document apiLayer(CEnvironmentFixture& f, const std::string& id, uint32_t index, uint32_t status = 200)
		{
			return f.request(Request::rtPost, "api/build/toolpath", R"({"builduuid":")" + id +
				R"(","layerindex":)" + std::to_string(index) + "}", status);
		}
	}

	class CBuildIntegrityTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "BuildIntegrity"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ExecutionParent", "Resolve the originating build from the execution", mandatory, [this]() {
				CEnvironmentFixture f;
				auto job = f.build();
				auto run = own(job->StartExecution("Trial", f.user->getUUID()));
				assertTrue(own(run->GetBuild())->GetBuildUUID() == job->GetBuildUUID());
			});
			registerTest("BuildTimestamps", "Keep creation time separate from the most recent run", mandatory, [this]() {
				CJobFixture f;
				assertTrue(!f.job->GetCreatedTimestamp().empty() && f.job->GetLastExecutionTimestamp().empty());
				auto run = f.start();
				assertTrue(f.job->GetLastExecutionTimestamp() == AMCCommon::CChrono::convertToISO8601TimeUTC(run->GetStartTimeStampInMicroseconds()));
			});
			registerTest("InitialStatus", "Report only the active state on a new run", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				assertTrue(run->IsInProcess() && !run->IsFinished() && !run->IsFailed() && run->GetExecutionStatus() == Status::InProcess);
			});
			registerTest("FailedExecution", "Keep the failed result when resolving the run through the build", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				run->SetStatusToFailed();
				auto copy = own(f.job->FindExecution(run->GetUUID()));
				assertTrue(copy->IsFailed() && !copy->IsInProcess() && !copy->IsFinished());
			});
			registerTest("FailedIsTerminal", "Reject both terminal transitions after failure", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				run->SetStatusToFailed();
				expectSDKError(LIBMCENV_ERROR_CANNOTCHANGESTATUSOFBUILDEXECUTION, [&]() { run->SetStatusToFinished(); });
				expectSDKError(LIBMCENV_ERROR_CANNOTCHANGESTATUSOFBUILDEXECUTION, [&]() { run->SetStatusToFailed(); });
				assertTrue(run->IsFailed());
			});
			registerTest("FinishedIsTerminal", "Reject a failure report after successful completion", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				run->SetStatusToFinished();
				expectSDKError(LIBMCENV_ERROR_CANNOTCHANGESTATUSOFBUILDEXECUTION, [&]() { run->SetStatusToFailed(); });
				assertTrue(run->IsFinished());
			});
			registerTest("Description", "Persist a changed execution description independently of the job name", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				assertTrue(run->GetDescription() == "Trial");
				run->SetDescription("Run 2");
				assertTrue(own(f.state.GetBuildExecution(run->GetUUID()))->GetDescription() == "Run 2" && f.job->GetName() == "test.3mf");
			});
			registerTest("AnonymousExecution", "Distinguish a run with no attached operator", mandatory, [this]() {
				CJobFixture f;
				auto run = own(f.job->StartExecution("Automatic", ""));
				assertFalse(run->HasAttachedUser());
				expectSDKError(LIBMCENV_ERROR_BUILDEXECUTIONHASNOATTACHEDUSER, [&]() { run->GetUserUUID(); });
			});
			registerTest("TimeUnits", "Convert terminal execution timestamps and elapsed time consistently", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				run->SetStatusToFinished();
				auto start = run->GetStartTimeStampInMicroseconds();
				auto end = run->GetEndTimeStampInMicroseconds();
				assertTrue(start > 0 && end >= start && run->GetStartTimeStampInMilliseconds() == start / 1000);
				assertTrue(run->GetEndTimeStampInMilliseconds() == end / 1000 && run->GetElapsedTimeInMicroseconds() == end - start);
				assertTrue(run->GetElapsedTimeInMilliseconds() == (end - start) / 1000);
			});
			registerTest("ExecutionFilters", "Separate completed, failed and running executions", mandatory, [this]() {
				CJobFixture f;
				auto done = f.start();
				done->SetStatusToFinished();
				auto failed = f.start();
				failed->SetStatusToFailed();
				auto active = f.start();
				assertTrue(own(f.job->ListExecutions(false))->Count() == 3);
				for (auto run : {done.get(), failed.get(), active.get()}) {
					auto list = own(f.job->ListExecutionsByStatus(run->GetExecutionStatus(), true));
					assertTrue(list->Count() == 1 && list->MoveNext() && own(list->GetCurrentExecution())->GetUUID() == run->GetUUID());
				}
			});
			registerTest("IteratorSnapshot", "Keep iterator membership stable as new trials start", mandatory, [this]() {
				CJobFixture f;
				auto first = f.start();
				first->SetStatusToFinished();
				auto list = own(f.job->ListExecutions(true));
				auto second = f.start();
				assertTrue(list->Count() == 1 && own(f.job->ListExecutions(true))->Count() == 2);
				assertTrue(list->MoveNext() && own(list->GetCurrentExecution())->GetUUID() == first->GetUUID() && !list->MoveNext());
			});
			registerTest("IteratorClone", "Read the same executions through a cloned iterator", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				auto list = own(f.job->ListExecutions(false));
				auto clone = own(list->Clone());
				assertTrue(clone->Count() == 1 && clone->MoveNext() && list->MoveNext());
				auto value = own(clone->GetCurrent());
				auto typed = dynamic_cast<LibMCEnv::Impl::IBuildExecution*>(value.get());
				assertTrue(typed && typed->GetUUID() == run->GetUUID());
			});
			registerTest("EmptyIterator", "Reject a current item on an empty execution list", mandatory, [this]() {
				CJobFixture f;
				auto list = own(f.job->ListExecutions(false));
				assertTrue(list->Count() == 0 && !list->MoveNext());
				expectSDKError(LIBMCENV_ERROR_INVALIDITERATOR, [&]() { own(list->GetCurrentExecution()); });
			});
			registerTest("ActiveJournal", "Resolve the active journal attached to a running build", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				assertTrue(run->GetJournalUUID() == f.model->CreateJournalSession()->GetSessionUUID());
				auto journal = own(run->LoadAttachedJournal(64));
				assertTrue(own(journal->GetStartTime())->ToMicrosecondsSince1970() <= run->GetStartTimeStampInMicroseconds());
			});
			registerTest("MetadataIsolation", "Keep identical keys separate on job and execution", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				f.job->StoreMetaDataString("operator", "author");
				run->StoreMetaDataString("operator", "worker");
				assertTrue(f.job->HasMetaDataString("operator") && run->HasMetaDataString("operator"));
				assertTrue(f.job->GetMetaDataString("operator") == "author" && run->GetMetaDataString("operator") == "worker");
			});
			registerTest("DuplicateMetadata", "Reject duplicate keys and preserve the original job metadata", mandatory, [this]() {
				CJobFixture f;
				f.job->StoreMetaDataString("grade", "A");
				try {
					f.job->StoreMetaDataString("grade", "B");
					assertTrue(false, "Duplicate metadata key accepted");
				}
				catch (const LibMCData::ELibMCDataException& error) {
					assertTrue(error.getErrorCode() == LIBMCDATA_ERROR_BUILDJOBMETADATAKEYDUPLICATE);
				}
				assertTrue(own(f.state.GetBuildJob(f.job->GetBuildUUID()))->GetMetaDataString("grade") == "A");
			});
			registerTest("InvalidMetadata", "Reject invalid keys before reading or writing metadata", mandatory, [this]() {
				CJobFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDMETADATAKEY, [&]() { f.job->StoreMetaDataString("bad key", "value"); });
				expectSDKError(LIBMCENV_ERROR_INVALIDMETADATAKEY, [&]() { f.job->HasMetaDataString(""); });
				expectSDKError(LIBMCENV_ERROR_INVALIDMETADATAKEY, [&]() { f.job->GetMetaDataString("bad key"); });
			});
			registerTest("ExecutionMetadata", "Retain execution-specific values after completion", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				assertFalse(run->HasMetaDataString("result"));
				run->StoreMetaDataString("result", "passed");
				run->SetStatusToFinished();
				assertTrue(own(f.job->FindExecution(run->GetUUID()))->GetMetaDataString("result") == "passed");
			});
			registerTest("ExecutionIsolation", "Keep metadata local across two runs of the same job", mandatory, [this]() {
				CJobFixture f;
				auto first = f.start();
				first->StoreMetaDataString("settings", "one");
				first->SetStatusToFinished();
				auto second = f.start();
				assertFalse(second->HasMetaDataString("settings"));
				second->StoreMetaDataString("settings", "two");
				assertTrue(first->GetMetaDataString("settings") == "one");
			});
			registerTest("BuildIsolation", "Keep job data and execution lists separate for different uploads", mandatory, [this]() {
				CJobFixture f;
				auto other = f.build(1);
				auto run = f.start();
				f.job->StoreMetaDataString("operator", "one");
				assertTrue(!other->HasMetaDataString("operator") && own(other->ListExecutions(false))->Count() == 0);
				assertTrue(f.job->GetBuildUUID() != other->GetBuildUUID() && f.job->GetLayerCount() != other->GetLayerCount());
			});
			registerTest("JobTable", "Retrieve a two-column table by identifier and attachment UUID", mandatory, [this]() {
				CJobFixture f;
				auto table = measurements(f);
				auto id = f.job->StoreDataTable("readings", "Power", table.get(), nullptr, f.operatorID);
				assertTrue(validMeasurements(own(f.job->LoadDataTableByIdentifier("readings")).get()));
				assertTrue(validMeasurements(own(f.job->LoadDataTableByUUID(id)).get()));
			});
			registerTest("RunTable", "Load both column types after completing the execution", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				auto table = measurements(f);
				auto id = run->StoreDataTable("readings", "Power", table.get(), nullptr, f.operatorID);
				run->SetStatusToFinished();
				assertTrue(validMeasurements(own(run->LoadDataTableByUUID(id)).get()));
				assertTrue(validMeasurements(own(run->LoadDataTableByIdentifier("readings")).get()));
			});
			registerTest("InvalidTableName", "Reject unnamed table attachments without publishing them", mandatory, [this]() {
				CJobFixture f;
				auto table = measurements(f);
				expectSDKError(LIBMCENV_ERROR_EMPTYDATATABLENAME, [&]() { f.job->StoreDataTable("table", "", table.get(), nullptr, f.operatorID); });
				assertFalse(f.job->HasAttachmentIdentifier("table"));
			});
			registerTest("InvalidTableIdentifier", "Reject empty and malformed execution table identifiers", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				auto table = measurements(f);
				expectSDKError(LIBMCENV_ERROR_EMPTYDATATABLEIDENTIFIER, [&]() { run->StoreDataTable("", "Power", table.get(), nullptr, f.operatorID); });
				expectSDKError(LIBMCENV_ERROR_INVALIDDATATABLEIDENTIFIER, [&]() { run->StoreDataTable("bad key", "Power", table.get(), nullptr, f.operatorID); });
			});
			registerTest("JobPNG", "Round trip a non-square preview through both build attachment lookups", mandatory, [this]() {
				CJobFixture f;
				auto image = preview(f);
				auto id = f.job->StorePNGImage("preview", "Preview", image.get(), nullptr, f.operatorID);
				assertTrue(validPreview(own(f.job->LoadPNGImageByUUID(id, 120, 240, Format::RGBA32bit)).get()));
				assertTrue(validPreview(own(f.job->LoadPNGImageByIdentifier("preview", 120, 240, Format::RGBA32bit)).get()));
			});
			registerTest("ExecutionPNG", "Load a captured image from its execution without publishing to the job", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				auto image = preview(f);
				auto id = run->StorePNGImage("capture", "Capture", image.get(), nullptr, f.operatorID);
				assertTrue(validPreview(own(run->LoadPNGImageByIdentifier("capture", 120, 240, Format::RGBA32bit)).get()));
				assertTrue(validPreview(own(run->LoadPNGImageByUUID(id, 120, 240, Format::RGBA32bit)).get()));
				assertFalse(f.job->HasAttachmentIdentifier("capture"));
			});
			registerTest("PNGSignature", "Store a genuine PNG stream with the image MIME type", mandatory, [this]() {
				CJobFixture f;
				auto image = preview(f);
				auto id = f.job->StorePNGImage("preview", "Preview", image.get(), nullptr, f.operatorID);
				auto stream = own(f.job->LoadStreamByUUID(id));
				assertTrue(stream->GetMIMEType() == "image/png");
				auto bytes = readStream(std::move(stream));
				const Bytes signature = {137, 80, 78, 71, 13, 10, 26, 10};
				assertTrue(bytes.size() > signature.size() && std::equal(signature.begin(), signature.end(), bytes.begin()));
			});
			registerTest("BinaryScope", "Reuse an identifier on a job and its run without overwriting bytes", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				Bytes a{0, 1, 0, 255}, b{255, 0, 2};
				auto id = f.job->AddBinaryData("raw", "Source", "application/octet-stream", f.operatorID, a.size(), a.data());
				auto other = run->AddBinaryData("raw", "Result", "application/octet-stream", f.operatorID, b.size(), b.data());
				assertTrue(id != other && readStream(own(f.job->LoadStreamByIdentifier("raw"))) == a);
				assertTrue(readStream(own(run->LoadStreamByIdentifier("raw"))) == b && !run->HasAttachment(id));
			});
			registerTest("JobTempStream", "Reject incomplete streams and allow the same stream once finished", mandatory, [this]() {
				CJobFixture f;
				auto writer = own(f.state.CreateTemporaryStream("log.txt", "text/plain"));
				writer->WriteString("abc");
				expectSDKError(LIBMCENV_ERROR_STREAMWRITERISNOTFINISHED, [&]() { f.job->AttachTempStream("log", "Log", f.operatorID, writer.get()); });
				assertFalse(f.job->HasAttachmentIdentifier("log"));
				writer->Finish();
				auto id = f.job->AttachTempStream("log", "Log", f.operatorID, writer.get());
				assertTrue(readStream(own(f.job->LoadStreamByUUID(id))) == Bytes({'a','b','c'}));
			});
			registerTest("RunTempStream", "Preserve a temporary stream attached to a failed run", mandatory, [this]() {
				CJobFixture f;
				auto run = f.start();
				auto writer = own(f.state.CreateTemporaryStream("log.txt", "text/plain"));
				writer->WriteString("fail");
				expectSDKError(LIBMCENV_ERROR_STREAMWRITERISNOTFINISHED, [&]() { run->AttachTempStream("log", "Log", f.operatorID, writer.get()); });
				writer->Finish();
				run->AttachTempStream("log", "Log", f.operatorID, writer.get());
				run->SetStatusToFailed();
				assertTrue(readStream(own(run->LoadStreamByIdentifier("log"))) == Bytes({'f','a','i','l'}));
			});
			registerTest("UnknownPart", "Reject absent and malformed part IDs without disabling real geometry", mandatory, [this]() {
				CJobFixture f;
				f.job->LoadToolpath();
				expectSDKError(LIBMCENV_ERROR_TOOLPATHPARTNOTFOUND, [&]() { f.job->DisablePart(Utils::createUUID()); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.job->DisablePart("bad"); });
				assertFalse(f.job->PartIsDisabled(own(own(f.job->CreateToolpathAccessor())->GetPart(0))->GetUUID()));
			});
			registerTest("UnloadedHeights", "Require a loaded job for height queries", mandatory, [this]() {
				CJobFixture f;
				f.job->LoadToolpath();
				f.job->UnloadToolpath();
				expectSDKError(LIBMCENV_ERROR_TOOLPATHNOTLOADED, [&]() { f.job->GetBuildHeightInMM(); });
				expectSDKError(LIBMCENV_ERROR_TOOLPATHNOTLOADED, [&]() { f.job->GetZValueInMM(0); });
			});
			registerTest("LayerBoundary", "Reject a build height read at the exclusive layer count", mandatory, [this]() {
				CJobFixture f;
				f.job->LoadToolpath();
				expectSDKError(LIBMCENV_ERROR_INVALIDLAYERINDEX, [&]() { f.job->GetZValueInMM(f.job->GetLayerCount()); });
			});
		}
	};

	class CManufacturingDataTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ManufacturingData"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("StreamPosition", "Validate a multi-block stream without consuming the caller's cursor", mandatory, [this]() {
				CConfiguredAPI f;
				Bytes data(131073, 37);
				data[65536] = 123;
				data.back() = 0;
				auto id = Utils::createUUID();
				f.storage->StoreNewStream(id, "data.bin", "application/octet-stream", data, f.user->getUUID(), 1700000000000000ULL);
				auto stream = f.storage->RetrieveStream(id);
				void *read = nullptr, *seek = nullptr, *handle = nullptr;
				stream->GetCallbacks(read, seek, handle);
				assertTrue(read && seek && handle);
				uint32_t error = 0;
				reinterpret_cast<LibMCData::StreamSeekCallback>(seek)(65536, handle, &error);
				assertTrue(error == LIBMCDATA_SUCCESS);
				stream->EnsureSHA256IsValid();
				uint8_t value = 0;
				reinterpret_cast<LibMCData::StreamReadCallback>(read)(&value, 1, handle, &error);
				assertTrue(error == LIBMCDATA_SUCCESS && value == 123);
			});
			registerTest("AlteredSource", "Reject a changed 3MF byte even if the file length is unchanged", mandatory, [this]() {
				CRecordedBuild record;
				auto path = record.database.path() / (record.storageID + ".stream");
				auto size = std::filesystem::file_size(path);
				{
					std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
					int first = file.get();
					assertTrue(first != EOF);
					file.seekp(0);
					file.put(static_cast<char>(first ^ 1));
					file.close();
					assertTrue(file.good());
				}
				assertTrue(std::filesystem::file_size(path) == size);
				CManufacturingFixture f(record.database);
				auto job = own(f.state.GetBuildJob(record.buildID));
				try {
					job->EnsureStorageSHA256IsValid();
					assertTrue(false, "Unexpected acceptance of damaged build data");
				}
				catch (const LibMCData::ELibMCDataException& error) {
					assertTrue(error.getErrorCode() == LIBMCDATA_ERROR_INVALIDSHA256SUM);
				}
			});
			registerTest("TruncatedSource", "Reject a truncated 3MF after reopening storage", mandatory, [this]() {
				CRecordedBuild record;
				auto path = record.database.path() / (record.storageID + ".stream");
				std::filesystem::resize_file(path, std::filesystem::file_size(path) - 1);
				CManufacturingFixture f(record.database);
				auto job = own(f.state.GetBuildJob(record.buildID));
				try {
					job->EnsureStorageSHA256IsValid();
					assertTrue(false, "Unexpected acceptance of damaged build data");
				}
				catch (const LibMCData::ELibMCDataException& error) {
					assertTrue(error.getErrorCode() == LIBMCDATA_ERROR_INVALIDSHA256SUM);
				}
			});
			registerTest("UploadedHeight", "Compare stored and loaded heights of a multi-layer upload", mandatory, [this]() {
				CEnvironmentFixture f;
				auto job = f.build(3);
				job->LoadToolpath();
				auto path = own(job->CreateToolpathAccessor());
				assertTrue(std::abs(job->GetBuildHeightInMM() - path->GetBuildHeightInMM()) < 1e-6);
			});
			registerTest("APIPartIdentity", "Resolve each API build item through the SDK", mandatory, [this]() {
				CToolpathFixture f;
				auto doc = f.request(Request::rtGet, "api/build/" + f.job->GetBuildUUID());
				auto& items = field(doc, "parts", rapidjson::kArrayType);
				assertTrue(items.Size() == 2 && numberField(doc, "layercount") == f.path->GetLayerCount());
				for (const auto& item : items.GetArray()) {
					auto part = own(f.path->FindPartByUUID(textField(item, "uuid")));
					assertTrue(part->GetPartNumber() == textField(item, "partnumber"));
				}
			});
			registerTest("APISegments", "Match segment types and part identities on all layers", mandatory, [this]() {
				CToolpathFixture f;
				for (uint32_t i = 0; i < 3; ++i) {
					auto doc = apiLayer(f, f.job->GetBuildUUID(), i);
					auto& segments = field(doc, "segments", rapidjson::kArrayType);
					auto layer = own(f.path->LoadLayer(i));
					assertTrue(segments.Size() == 2 && segments.Size() == layer->GetSegmentCount());
					assertTrue(textField(segments[0], "type") == "polyline" && textField(segments[1], "type") == "hatch");
					for (uint32_t j = 0; j < 2; ++j)
						assertTrue(textField(segments[j], "partuuid") == layer->GetSegmentPartUUID(j));
				}
			});
			registerTest("APIProfile", "Compare nominal exposure parameters with the SDK", mandatory, [this]() {
				CToolpathFixture f;
				auto doc = apiLayer(f, f.job->GetBuildUUID(), 0);
				auto& segments = field(doc, "segments", rapidjson::kArrayType);
				assertTrue(segments.Size() == 2);
				for (uint32_t i = 0; i < 2; ++i) {
					assertTrue(textField(segments[i], "profilename") == "contour");
					for (auto key : {"laserpower", "laserspeed"})
						assertTrue(field(segments[i], key, rapidjson::kNumberType).GetDouble() == f.layer->GetSegmentProfileDoubleValue(i, "", key));
				}
			});
			registerTest("APIPolyline", "Compare every polyline point in millimeters", mandatory, [this]() {
				CToolpathFixture f;
				auto doc = apiLayer(f, f.job->GetBuildUUID(), 0);
				auto& segments = field(doc, "segments", rapidjson::kArrayType);
				assertTrue(segments.Size() == 2);
				auto& points = field(segments[0], "points", rapidjson::kArrayType);
				assertTrue(points.Size() == 3);
				LibMCEnv::sFloatPosition2D mm[3];
				f.layer->GetSegmentPolylineDataInMM(0, 3, nullptr, mm);
				for (uint32_t i = 0; i < 3; ++i) {
					assertTrue(field(points[i], "x", rapidjson::kNumberType).GetDouble() == mm[i].m_Coordinates[0]);
					assertTrue(field(points[i], "y", rapidjson::kNumberType).GetDouble() == mm[i].m_Coordinates[1]);
				}
			});
			registerTest("APIHatches", "Check hatch endpoints in the toolpath preview", mandatory, [this]() {
				CToolpathFixture f;
				auto doc = apiLayer(f, f.job->GetBuildUUID(), 0);
				auto& segments = field(doc, "segments", rapidjson::kArrayType);
				assertTrue(segments.Size() == 2);
				auto& points = field(segments[1], "points", rapidjson::kArrayType);
				assertTrue(points.Size() == 4);
				LibMCEnv::sFloatHatch2D mm[2];
				f.layer->GetSegmentHatchDataInMM(1, 2, nullptr, mm);
				for (uint32_t i = 0; i < 2; ++i) {
					assertTrue(field(points[2 * i], "x", rapidjson::kNumberType).GetDouble() == mm[i].m_X1);
					assertTrue(field(points[2 * i + 1], "x", rapidjson::kNumberType).GetDouble() == mm[i].m_X2);
					assertTrue(std::abs(field(points[2 * i + 1], "y", rapidjson::kNumberType).GetDouble() - mm[i].m_Y2) < 1e-6);
				}
			});
			registerTest("PreviewDisabledPart", "Keep disabled geometry visible in previews and exclude it from execution", mandatory, [this]() {
				CToolpathFixture f;
				auto id = f.layer->GetSegmentPartUUID(0);
				f.job->DisablePart(id);
				auto doc = apiLayer(f, f.job->GetBuildUUID(), 0);
				auto& parts = field(doc, "parts", rapidjson::kArrayType);
				assertTrue(parts.Size() == 2 && field(doc, "segments", rapidjson::kArrayType).Size() == 2);
				for (const auto& part : parts.GetArray())
					field(part, "disabled", textField(part, "uuid") == id ? rapidjson::kTrueType : rapidjson::kFalseType);
				auto active = own(f.path->LoadLayer(0));
				assertTrue(active->GetSegmentCount() == 1 && active->GetSegmentPartUUID(0) != id);
			});
			registerTest("PartStateVersion", "Invalidate the client preview on disable and re-enable", mandatory, [this]() {
				CToolpathFixture f;
				auto uri = "api/build/" + f.job->GetBuildUUID();
				auto version = [&]() { return numberField(f.request(Request::rtGet, uri), "partstateversion"); };
				auto original = version();
				f.job->DisablePart(f.layer->GetSegmentPartUUID(1));
				auto disabled = version();
				f.job->EnableAllParts();
				assertTrue(disabled > original && version() > disabled);
			});
			registerTest("APILayerLimit", "Reject a zero-based layer index equal to the layer count", mandatory, [this]() {
				CToolpathFixture f;
				auto error = apiLayer(f, f.job->GetBuildUUID(), f.job->GetLayerCount(), 400);
				assertTrue(numberField(error, "errorcode") == LIBMC_ERROR_INVALIDLAYERINDEX);
			});
			registerTest("SDKLayerLimit", "Reject out-of-range layer reads with the SDK layer index error", mandatory, [this]() {
				CToolpathFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDLAYERINDEX, [&]() { own(f.path->LoadLayer(f.path->GetLayerCount())); });
			});
			registerTest("ReopenSource", "Verify the original 3MF storage identity and checksum after restart", mandatory, [this]() {
				CRecordedBuild record;
				CManufacturingFixture f(record.database);
				auto job = own(f.state.GetBuildJob(record.buildID));
				job->EnsureStorageSHA256IsValid();
				assertTrue(job->GetStorageUUID() == record.storageID && job->GetStorageSHA256() == record.hash);
				auto doc = f.request(Request::rtGet, "api/build/" + record.buildID);
				assertTrue(textField(doc, "storagestream") == record.storageID && numberField(doc, "layercount") == 3);
			});
			registerTest("ReopenExecution", "Resolve the completed run and parent by their original IDs", mandatory, [this]() {
				CRecordedBuild record;
				CManufacturingFixture f(record.database);
				auto run = own(f.state.GetBuildExecution(record.runID));
				assertTrue(run->IsFinished() && run->GetDescription() == "Print right part");
				auto job = own(run->GetBuild());
				assertTrue(job->GetBuildUUID() == record.buildID && job->GetMetaDataString("batch") == "Batch42");
				assertTrue(run->GetUserUUID() == record.operatorID && f.user->getUUID() == record.operatorID);
			});
			registerTest("ReopenTiming", "Preserve exact start and end timestamps across sessions", mandatory, [this]() {
				CRecordedBuild record;
				CManufacturingFixture f(record.database);
				auto run = own(f.state.GetBuildExecution(record.runID));
				assertTrue(run->GetStartTimeStampInMicroseconds() == record.started && run->GetEndTimeStampInMicroseconds() == record.ended);
				assertTrue(run->GetElapsedTimeInMicroseconds() == record.ended - record.started);
			});
			registerTest("ReopenPartGeometry", "Resolve the recorded enabled part back to its original placement", mandatory, [this]() {
				CRecordedBuild record;
				CManufacturingFixture f(record.database);
				auto job = own(f.state.GetBuildJob(record.buildID));
				auto run = own(job->FindExecution(record.runID));
				auto printed = run->GetMetaDataString("printedpart");
				assertTrue(printed == record.partID);
				job->LoadToolpath();
				auto path = own(job->CreateToolpathAccessor());
				auto part = own(path->FindPartByUUID(printed));
				auto root = own(part->GetRootComponent());
				assertTrue(part->GetPartNumber() == "right" && root->GetAbsoluteTransform().m_Translation[0] == 5);
				assertTrue(root->GetSolidCount() == 1);
			});
			registerTest("ReopenRecipe", "Load the original binary recipe by relationship after restart", mandatory, [this]() {
				CRecordedBuild record;
				CManufacturingFixture f(record.database);
				auto job = own(f.state.GetBuildJob(record.buildID));
				f.system()->toolpathHandler()->registerAttachmentRelationsToRead(f.relationship);
				job->LoadToolpath();
				auto path = own(job->CreateToolpathAccessor());
				assertTrue(path->GetBinaryMetaDataAsStringBySchema(f.relationship) == "Ti64");
				assertTrue(own(path->LoadLayer(2))->GetSegmentProfileValue(0, "", "material") == "steel");
			});
			registerTest("ReopenTable", "Recover typed process readings after restart", mandatory, [this]() {
				CRecordedBuild record;
				CManufacturingFixture f(record.database);
				auto run = own(f.state.GetBuildExecution(record.runID));
				assertTrue(validMeasurements(own(run->LoadDataTableByIdentifier("readings")).get()));
			});
			registerTest("ReopenCapture", "Decode the saved capture after restart", mandatory, [this]() {
				CRecordedBuild record;
				CManufacturingFixture f(record.database);
				auto run = own(f.state.GetBuildExecution(record.runID));
				assertTrue(validPreview(own(run->LoadPNGImageByIdentifier("capture", 120, 240, Format::RGBA32bit)).get()));
			});
			registerTest("ReopenTrace", "Preserve embedded zero bytes and attachment scope after restart", mandatory, [this]() {
				CRecordedBuild record;
				CManufacturingFixture f(record.database);
				auto run = own(f.state.GetBuildExecution(record.runID));
				assertTrue(readStream(own(run->LoadStreamByIdentifier("trace"))) == Bytes({0, 7, 255, 0}));
				assertFalse(own(run->GetBuild())->HasAttachmentIdentifier("trace"));
			});
			registerTest("RetryAfterRestart", "Keep the successful run and a failed retry independently queryable", mandatory, [this]() {
				CRecordedBuild record;
				CManufacturingFixture f(record.database);
				auto job = own(f.state.GetBuildJob(record.buildID));
				auto retry = own(job->StartExecution("Retry", record.operatorID));
				retry->SetStatusToFailed();
				auto done = own(job->ListExecutionsByStatus(Status::Finished, false));
				auto failed = own(job->ListExecutionsByStatus(Status::Failed, false));
				assertTrue(done->Count() == 1 && done->MoveNext() && own(done->GetCurrentExecution())->GetUUID() == record.runID);
				assertTrue(failed->Count() == 1 && failed->MoveNext() && own(failed->GetCurrentExecution())->GetUUID() == retry->GetUUID());
				assertFalse(retry->HasAttachmentIdentifier("trace"));
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerManufacturingTests()
{
	registerTestGroup(std::make_shared<CBuildIntegrityTests>());
	registerTestGroup(std::make_shared<CManufacturingDataTests>());
}
