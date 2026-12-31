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

#include "amc_driverhandler.hpp"
#include "libmcenv_tempstreamwriter.hpp"
#include <fstream>

namespace AMCUnitTest {
	namespace {
		struct CFileFixture : CEnvironmentFixture {
			std::unique_ptr<LibMCEnv::Impl::IWorkingDirectory> dir;

			CFileFixture()
			{
				system()->driverHandler()->setTempBasePath(database.path().string());
				dir = own(state.CreateWorkingDirectory());
			}

			void addUnmanaged()
			{
				std::ofstream out(std::filesystem::path(dir->GetAbsoluteFilePath()) / "external.txt", std::ios::binary);
				out << "external";
				out.close();
				if (!out.good())
					throw std::runtime_error("Could not write unmanaged test file");
			}
		};

		Bytes fileBytes(LibMCEnv::Impl::IWorkingFile* file)
		{
			Bytes bytes(file->GetSize());
			file->ReadContent(bytes.size(), nullptr, bytes.data());
			return bytes;
		}

		std::string finishText(LibMCEnv::Impl::IWorkingFileWriter* writer)
		{
			auto data = fileBytes(own(writer->Finish()).get());
			return std::string(data.begin(), data.end());
		}

		Bytes streamBytes(LibMCEnv::Impl::IStreamReader* reader)
		{
			Bytes data(reader->GetSize());
			reader->ReadAllData(data.size(), nullptr, data.data());
			return data;
		}

		auto sampleReader(CEnvironmentFixture& f, const Bytes& bytes = {1, 0, 3, 255, 5})
		{
			auto writer = own(f.state.CreateTemporaryStream("input.bin", "application/octet-stream"));
			writer->WriteData(bytes.size(), bytes.data());
			return own(writer->GetStreamReader());
		}

		Bytes pattern(size_t length)
		{
			Bytes data(length);
			for (size_t i = 0; i < length; ++i)
				data[i] = static_cast<uint8_t>((i * 13 + i / 251) % 256);
			return data;
		}
	}

	class CWorkingFilesTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "WorkingFiles"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("WriteAfterFinish", "Reject writes after finishing without corrupting the output", mandatory, [this]() {
				CFileFixture f;
				auto writer = own(f.dir->AddBufferedWriter("output.txt", 1));
				writer->WriteString("x");
				auto file = own(writer->Finish());
				expectError(LIBMC_ERROR_CANNOTWRITETOFINISHEDFILE, [&]() { writer->WriteString("y"); });
				assertTrue(fileBytes(file.get()) == Bytes{'x'});
			});
			registerTest("InvalidPrecision", "Reject excessive precision before writing", mandatory, [this]() {
				CFileFixture f;
				auto writer = own(f.dir->AddBufferedWriter("output.txt", 1));
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { writer->WriteFixedFloat(1.0, 0xffffffffu); });
				assertTrue(writer->GetSize() == 0);
			});
			registerTest("StoreBinary", "Round-trip binary data with embedded zero bytes and check its digest", mandatory, [this]() {
				CFileFixture f;
				auto data = pattern(2053);
				auto file = own(f.dir->StoreCustomData("raw.bin", data.size(), data.data()));
				assertTrue(file->IsManaged() && file->FileExists() && fileBytes(file.get()) == data);
				assertTrue(file->CalculateSHA2() == Utils::calculateSHA256FromData(data.data(), data.size()));
			});
			registerTest("EmptyText", "Create and read an empty managed file", mandatory, [this]() {
				CFileFixture f;
				auto file = own(f.dir->StoreCustomString("empty.txt", ""));
				uint64_t needed = 1;
				file->ReadContent(0, &needed, nullptr);
				assertTrue(file->FileExists() && needed == 0 && file->GetSize() == 0);
			});
			registerTest("ShortRead", "Report the required file size without touching a short destination", mandatory, [this]() {
				CFileFixture f;
				auto file = own(f.dir->StoreCustomString("job.txt", "parts"));
				uint64_t needed = 0;
				uint8_t guard = 17;
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { file->ReadContent(1, &needed, &guard); });
				assertTrue(needed == 5 && guard == 17);
			});
			registerTest("MissingFile", "Distinguish a registered path from an existing file", mandatory, [this]() {
				CFileFixture f;
				auto file = own(f.dir->AddManagedFile("future.txt"));
				assertTrue(file->IsManaged() && !file->FileExists() && file->GetSize() == 0);
				expectSDKError(LIBMCENV_ERROR_WORKINGFILEDOESNOTEXIST, [&]() { file->ReadContent(0, nullptr, nullptr); });
			});
			registerTest("DeleteFile", "Deleting a working file makes old handles report it missing", mandatory, [this]() {
				CFileFixture f;
				auto file = own(f.dir->StoreCustomString("remove.txt", "obsolete"));
				assertTrue(file->DeleteFromDisk() && !file->FileExists() && file->DeleteFromDisk());
			});
			registerTest("NewTempFiles", "Generate independent temporary filenames with the requested extension", mandatory, [this]() {
				CFileFixture f;
				auto a = own(f.dir->StoreCustomStringInTempFile("txt", "a"));
				auto b = own(f.dir->StoreCustomStringInTempFile("txt", "b"));
				assertTrue(a->GetAbsoluteFileName() != b->GetAbsoluteFileName() && fileBytes(a.get()) == Bytes{'a'});
				assertTrue(std::filesystem::path(b->GetAbsoluteFileName()).extension() == ".txt");
			});
			registerTest("TempBinary", "Preserve raw bytes when generating the filename", mandatory, [this]() {
				CFileFixture f;
				auto data = pattern(17);
				auto file = own(f.dir->StoreCustomDataInTempFile("bin", data.size(), data.data()));
				assertTrue(fileBytes(file.get()) == data && file->IsManaged());
			});
			registerTest("TempExtension", "Permit a blank extension and enforce the 64 character limit", mandatory, [this]() {
				CFileFixture f;
				auto file = own(f.dir->AddManagedTempFile(""));
				assertTrue(std::filesystem::path(file->GetAbsoluteFileName()).extension().empty());
				expectSDKError(LIBMCENV_ERROR_TEMPFILEEXTENSIONEXCEEDS64CHARACTERS, [&]() { own(f.dir->AddManagedTempFile(std::string(65, 'x'))); });
				expectSDKError(LIBMCENV_ERROR_TEMPFILEEXTENSIONCONTAINSINVALIDCHARACTERS, [&]() { own(f.dir->AddManagedTempFile("bad name")); });
			});
			registerTest("FilenameRules", "Reject reserved filename characters before creating a managed file", mandatory, [this]() {
				CFileFixture f;
				for (auto name : {"a:b", "a?b", "a*b", "a/b", "a\\b", "a>b", "a<b", "a\"b", "a|b", "a..b"})
					expectError(LIBMC_ERROR_INVALIDCHARACTERINFILENAME, [&]() { own(f.dir->StoreCustomString(name, "data")); });
				assertTrue(own(f.dir->RetrieveManagedFiles())->Count() == 0);
			});
			registerTest("NoResources", "Report absent driver and machine packages on a state directory", mandatory, [this]() {
				CFileFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(f.dir->StoreDriverData("file", "missing")); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(f.dir->StoreMachineResourceData("file", "missing")); });
				assertTrue(own(f.dir->RetrieveAllFiles())->Count() == 0);
			});
			registerTest("SeparateFolders", "Store the same filename in two isolated directories", mandatory, [this]() {
				CFileFixture f;
				auto child = own(f.dir->CreateSubDirectory("results"));
				auto a = own(f.dir->StoreCustomString("a.txt", "first"));
				auto b = own(child->StoreCustomString("a.txt", "other"));
				assertTrue(a->GetAbsoluteFileName() != b->GetAbsoluteFileName() && fileBytes(a.get()) != fileBytes(b.get()));
				expectError(LIBMC_ERROR_DIRECTORYALREADYEXISTS, [&]() { own(f.dir->CreateSubDirectory("results")); });
			});
			registerTest("Ownership", "List external and managed files separately and adopt external output", mandatory, [this]() {
				CFileFixture f;
				f.addUnmanaged();
				own(f.dir->StoreCustomString("job.txt", "data"));
				auto files = own(f.dir->RetrieveUnmanagedFiles());
				assertTrue(f.dir->HasUnmanagedFiles() && files->Count() == 1 && files->MoveNext());
				assertTrue(own(f.dir->RetrieveAllFiles())->Count() == 2 && own(f.dir->RetrieveManagedFiles())->Count() == 1);
				auto external = own(files->GetCurrentFile());
				assertTrue(!external->IsManaged() && external->GetSize() == 8);
				external->MakeManaged();
				assertTrue(external->IsManaged() && !f.dir->HasUnmanagedFiles() && own(f.dir->RetrieveManagedFiles())->Count() == 2);
			});
			registerTest("ListSnapshot", "Clone the working file list independently of later registrations", mandatory, [this]() {
				CFileFixture f;
				auto a = own(f.dir->StoreCustomString("a", "1"));
				auto list = own(f.dir->RetrieveManagedFiles());
				expectSDKError(LIBMCENV_ERROR_INVALIDITERATOR, [&]() { own(list->GetCurrentFile()); });
				auto copy = own(list->Clone());
				own(f.dir->StoreCustomString("b", "2"));
				assertTrue(copy->Count() == 1 && copy->MoveNext() && list->MoveNext());
				auto item = own(copy->GetCurrent());
				auto file = dynamic_cast<LibMCEnv::Impl::IWorkingFile*>(item.get());
				assertTrue(file && file->GetAbsoluteFileName() == a->GetAbsoluteFileName() && !list->MoveNext());
			});
			registerTest("Cleanup", "Remove managed data and deactivate the directory", mandatory, [this]() {
				CFileFixture f;
				auto file = own(f.dir->StoreCustomString("a.txt", "test"));
				assertTrue(f.dir->IsActive());
				assertTrue(f.dir->CleanUp() && !file->FileExists() && !f.dir->IsActive());
				expectError(LIBMC_ERROR_WORKINGDIRECTORYHASBEENCLEANED, [&]() { own(f.dir->StoreCustomString("b.txt", "new")); });
			});
			registerTest("BufferSize", "Reject zero and excessively large writer buffers before allocation", mandatory, [this]() {
				CFileFixture f;
				expectError(LIBMC_ERROR_INVALIDWRITEBUFFERSIZE, [&]() { own(f.dir->AddBufferedWriter("small.txt", 0)); });
				expectError(LIBMC_ERROR_INVALIDWRITEBUFFERSIZE, [&]() { own(f.dir->AddBufferedWriter("large.txt", 1048577)); });
				assertTrue(own(f.dir->RetrieveAllFiles())->Count() == 0);
			});
			registerTest("WriterIdentity", "Report the same path on the writer and its finished file", mandatory, [this]() {
				CFileFixture f;
				auto writer = own(f.dir->AddBufferedWriter("output.txt", 1));
				writer->WriteString("abc");
				auto file = own(writer->Finish());
				assertTrue(writer->GetFileName() == "output.txt" && writer->GetAbsoluteFileName() == file->GetAbsoluteFileName());
				assertTrue(file->IsManaged() && file->GetSize() == 3);
			});
			registerTest("BufferedSize", "Include pending bytes before and after each flush", mandatory, [this]() {
				CFileFixture f;
				auto writer = own(f.dir->AddBufferedWriter("output.txt", 1));
				writer->WriteString("abc");
				assertTrue(writer->GetSize() == 3);
				writer->FlushBuffer();
				writer->WriteLine("x", false);
				assertTrue(writer->GetSize() == 6 && own(writer->Finish())->GetSize() == 6 && writer->GetSize() == 6);
			});
			registerTest("BufferBoundary", "Cross multiple one KiB blocks in a single write and append a tail", mandatory, [this]() {
				CFileFixture f;
				auto writer = own(f.dir->AddBufferedWriter("output.txt", 1));
				auto data = pattern(3077);
				writer->WriteData(1023, data.data());
				writer->WriteData(2054, data.data() + 1023);
				auto file = own(writer->Finish());
				assertTrue(fileBytes(file.get()) == data && writer->GetSize() == data.size());
			});
			registerTest("RepeatedFlush", "Repeated empty flushes neither lose nor duplicate bytes", mandatory, [this]() {
				CFileFixture f;
				auto writer = own(f.dir->AddBufferedWriter("output.txt", 1));
				writer->WriteString("a");
				writer->FlushBuffer();
				writer->FlushBuffer();
				writer->WriteString("b");
				assertTrue(finishText(writer.get()) == "ab");
			});
			registerTest("LineEndings", "Preserve Unix and Windows separators including blank lines", mandatory, [this]() {
				CFileFixture f;
				auto writer = own(f.dir->AddBufferedWriter("output.txt", 1));
				writer->WriteLine("a", true);
				writer->WriteLine("", false);
				writer->WriteLine("b", false);
				assertTrue(finishText(writer.get()) == "a\n\r\nb\r\n");
			});
			registerTest("FixedDecimals", "Honor requested fractional precision and trailing zeros", mandatory, [this]() {
				CFileFixture f;
				auto writer = own(f.dir->AddBufferedWriter("output.txt", 1));
				writer->WriteFixedFloat(1.25, 4);
				writer->WriteString(",");
				writer->WriteFixedFloat(-2.375, 2);
				assertTrue(finishText(writer.get()) == "1.2500,-2.38");
			});
			registerTest("FixedLines", "Respect precision and line endings together", mandatory, [this]() {
				CFileFixture f;
				auto writer = own(f.dir->AddBufferedWriter("output.txt", 1));
				writer->WriteFixedFloatLine(12.125, 3, true);
				writer->WriteFixedFloatLine(6.75, 0, false);
				assertTrue(finishText(writer.get()) == "12.125\n7\r\n");
			});
			registerTest("TemporaryWriter", "Create a managed temporary output from a buffered writer", mandatory, [this]() {
				CFileFixture f;
				auto writer = own(f.dir->AddBufferedWriterTempFile("csv", 1));
				writer->WriteLine("a,b", true);
				assertTrue(std::filesystem::path(writer->GetFileName()).extension() == ".csv");
				assertTrue(finishText(writer.get()) == "a,b\n");
			});
			registerTest("WriterLifetime", "Flush a partial block when the last SDK writer handle goes out of scope", mandatory, [this]() {
				CFileFixture f;
				{
					auto writer = own(f.dir->AddBufferedWriter("tail.bin", 1));
					writer->WriteString("tail");
				}
				auto files = own(f.dir->RetrieveManagedFiles());
				assertTrue(files->MoveNext() && own(files->GetCurrentFile())->GetSize() == 4);
			});
		}
	};

	class CTemporaryStreamsTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TemporaryStreams"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ReaderIdentity", "Read the name size UUID and MIME type from a completed stream", mandatory, [this]() {
				CEnvironmentFixture f;
				auto reader = sampleReader(f);
				assertTrue(reader->GetName() == "input.bin" && reader->GetMIMEType() == "application/octet-stream");
				assertTrue(reader->GetSize() == 5 && reader->GetUUID() != Utils::createEmptyUUID());
			});
			registerTest("WriterIdentity", "Keep stream metadata consistent across automatic finalization", mandatory, [this]() {
				CEnvironmentFixture f;
				auto writer = own(f.state.CreateTemporaryStream("data.bin", "application/octet-stream"));
				writer->WriteString("abc");
				assertTrue(!writer->IsFinished() && writer->GetSize() == 3);
				auto reader = own(writer->GetStreamReader());
				assertTrue(writer->IsFinished() && reader->GetUUID() == writer->GetUUID());
				assertTrue(reader->GetName() == writer->GetName() && reader->GetMIMEType() == writer->GetMIMEType());
			});
			registerTest("Overwrite", "Seeking backwards overwrites selected bytes without truncating the tail", mandatory, [this]() {
				CEnvironmentFixture f;
				auto writer = own(f.state.CreateTemporaryStream("data.bin", "application/octet-stream"));
				writer->WriteString("ABCDE");
				writer->Seek(1);
				writer->WriteString("xy");
				assertTrue(writer->GetWritePosition() == 3 && writer->GetSize() == 5);
				assertTrue(streamBytes(own(writer->GetStreamReader()).get()) == Bytes({'A','x','y','D','E'}));
			});
			registerTest("WriteLines", "Write one LF per line including an empty line", mandatory, [this]() {
				CEnvironmentFixture f;
				auto writer = own(f.state.CreateTemporaryStream("data.bin", "application/octet-stream"));
				writer->WriteLine("a");
				writer->WriteLine("");
				writer->WriteString("");
				assertTrue(streamBytes(own(writer->GetStreamReader()).get()) == Bytes({'a','\n','\n'}));
			});
			registerTest("ReadProbe", "Query a partial read length without advancing the cursor", mandatory, [this]() {
				CEnvironmentFixture f;
				auto reader = sampleReader(f);
				reader->Seek(2);
				uint64_t needed = 0;
				reader->ReadData(3, 0, &needed, nullptr);
				assertTrue(needed == 3 && reader->GetReadPosition() == 2);
			});
			registerTest("PartialRead", "Return consecutive slices across embedded zero bytes", mandatory, [this]() {
				CEnvironmentFixture f;
				auto reader = sampleReader(f);
				Bytes data(5);
				reader->ReadData(2, 2, nullptr, data.data());
				reader->ReadData(3, 3, nullptr, data.data() + 2);
				assertTrue(data == Bytes({1, 0, 3, 255, 5}) && reader->GetReadPosition() == 5);
			});
			registerTest("EndOfStream", "Allow seeking to the end and refuse to read beyond it", mandatory, [this]() {
				CEnvironmentFixture f;
				auto reader = sampleReader(f);
				reader->Seek(reader->GetSize());
				uint8_t guard = 7;
				expectSDKError(LIBMCENV_ERROR_STREAMREADEXCEEDSSTREAMSIZE, [&]() { reader->ReadData(1, 1, nullptr, &guard); });
				assertTrue(reader->GetReadPosition() == 5 && guard == 7);
			});
			registerTest("InvalidSeek", "Leave the previous cursor intact after a seek past the end", mandatory, [this]() {
				CEnvironmentFixture f;
				auto reader = sampleReader(f);
				reader->Seek(2);
				expectSDKError(LIBMCENV_ERROR_INVALIDSTREAMSEEKPOSITION, [&]() { reader->Seek(6); });
				assertTrue(reader->GetReadPosition() == 2);
			});
			registerTest("ReadSize", "Reject zero and excessively large read requests", mandatory, [this]() {
				CEnvironmentFixture f;
				auto reader = sampleReader(f);
				expectSDKError(LIBMCENV_ERROR_INVALIDSTREAMREADSIZE, [&]() { reader->ReadData(0, 0, nullptr, nullptr); });
				expectSDKError(LIBMCENV_ERROR_INVALIDSTREAMREADSIZE, [&]() { reader->ReadData(UINT64_MAX, 0, nullptr, nullptr); });
			});
			registerTest("ShortBuffer", "Return the required read size and preserve the cursor on failure", mandatory, [this]() {
				CEnvironmentFixture f;
				auto reader = sampleReader(f);
				reader->Seek(1);
				uint8_t guard = 19;
				uint64_t needed = 0;
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { reader->ReadData(4, 1, &needed, &guard); });
				assertTrue(guard == 19 && needed == 4 && reader->GetReadPosition() == 1);
			});
			registerTest("ReadAll", "A full read starts at zero regardless of the previous seek", mandatory, [this]() {
				CEnvironmentFixture f;
				auto reader = sampleReader(f);
				reader->Seek(4);
				assertTrue(streamBytes(reader.get()) == Bytes({1, 0, 3, 255, 5}) && reader->GetReadPosition() == 5);
			});
			registerTest("IndependentReaders", "Maintain independent cursors for two readers on the same stream", mandatory, [this]() {
				CEnvironmentFixture f;
				auto reader = sampleReader(f);
				auto second = own(f.state.LoadStream(reader->GetUUID(), true));
				reader->Seek(3);
				uint8_t value = 0;
				second->ReadData(1, 1, nullptr, &value);
				assertTrue(value == 1 && second->GetReadPosition() == 1 && reader->GetReadPosition() == 3);
			});
			registerTest("Copy", "Copy the entire source into the current destination position", mandatory, [this]() {
				CEnvironmentFixture f;
				auto writer = own(f.state.CreateTemporaryStream("data.bin", "application/octet-stream"));
				auto reader = sampleReader(f);
				reader->Seek(4);
				writer->WriteString(">");
				writer->CopyFrom(reader.get());
				assertTrue(writer->GetWritePosition() == 6 && reader->GetReadPosition() == 5);
				assertTrue(streamBytes(own(writer->GetStreamReader()).get()) == Bytes({'>', 1, 0, 3, 255, 5}));
			});
			registerTest("ChunkedCopy", "Copy more than one MiB without losing the partial final block", mandatory, [this]() {
				CEnvironmentFixture f;
				auto writer = own(f.state.CreateTemporaryStream("data.bin", "application/octet-stream"));
				auto data = pattern(1048593);
				auto reader = sampleReader(f, data);
				writer->CopyFrom(reader.get());
				assertTrue(streamBytes(own(writer->GetStreamReader()).get()) == data);
			});
			registerTest("MissingSource", "Reject a null copy source without changing the destination", mandatory, [this]() {
				CEnvironmentFixture f;
				auto writer = own(f.state.CreateTemporaryStream("data.bin", "application/octet-stream"));
				writer->WriteString("x");
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { writer->CopyFrom(nullptr); });
				assertTrue(writer->GetWritePosition() == 1);
				writer->Finish();
			});
			registerTest("Discard", "Discard removes the partial stream from the storage inventory", mandatory, [this]() {
				CEnvironmentFixture f;
				auto writer = own(f.state.CreateTemporaryStream("data.bin", "application/octet-stream"));
				writer->WriteString("tmp");
				auto id = writer->GetUUID();
				dynamic_cast<LibMCEnv::Impl::CTempStreamWriter&>(*writer).Discard();
				assertTrue(!f.state.LoadStream(id, false));
				expectSDKError(LIBMCENV_ERROR_STORAGESTREAMNOTFOUND, [&]() { own(f.state.LoadStream(id, true)); });
			});
			registerTest("FinishedSize", "Keep the committed byte count available after finalization", mandatory, [this]() {
				CEnvironmentFixture f;
				auto writer = own(f.state.CreateTemporaryStream("data.bin", "application/octet-stream"));
				writer->WriteString("abcd");
				writer->Finish();
				assertTrue(writer->GetSize() == 4 && writer->IsFinished());
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { dynamic_cast<LibMCEnv::Impl::CTempStreamWriter&>(*writer).Discard(); });
			});
			registerTest("Reopen", "Read the original bytes with a fresh SQLite context", mandatory, [this]() {
				CTemporaryDatabase db;
				std::string id;
				{
					CEnvironmentFixture first(db);
					id = sampleReader(first)->GetUUID();
				}
				CEnvironmentFixture next(db);
				auto reader = own(next.state.LoadStream(id, true));
				assertTrue(streamBytes(reader.get()) == Bytes({1, 0, 3, 255, 5}));
			});
		}
	};

	class CZIPWriterTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ZIPWriter"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("StaleEntry", "An old handle cannot finish the next entry", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				entry->WriteString("a");
				auto next = own(zip->CreateZIPEntry("next"));
				expectSDKError(LIBMCENV_ERROR_ZIPSTREAMALREADYFINISHED, [&]() { entry->Finish(); });
				next->WriteString("b");
				zip->Finish();
				assertTrue(own(f.state.OpenZIPStream(zip->GetUUID()))->ReadEntryAsString("next", 2) == "b");
			});
			registerTest("Name", "Require a nonempty archive name", mandatory, [this]() {
				CEnvironmentFixture f;
				expectSDKError(LIBMCENV_ERROR_EMPTYJOURNALSTREAMNAME, [&]() { own(f.state.CreateZIPStream("")); });
			});
			registerTest("ArchiveIdentity", "Expose the archive UUID and ZIP MIME type", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				assertTrue(zip->GetName() == "bundle.zip" && zip->GetMIMEType() == "application/zip");
				assertTrue(zip->GetUUID() != Utils::createEmptyUUID() && !zip->IsFinished());
				zip->Discard();
			});
			registerTest("EntryMetadata", "Return the current entry name and uncompressed size", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				entry->WriteLine("ABC");
				assertTrue(entry->GetName() == "root.txt" && entry->GetUUID() == zip->GetUUID());
				assertTrue(entry->GetSize() == 4 && entry->GetWritePosition() == 4 && !entry->IsFinished());
				zip->Finish();
			});
			registerTest("Restrictions", "Reject seeking reading and null sources for a sequential entry", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				expectSDKError(LIBMCENV_ERROR_CANNOTSEEKZIPSTREAM, [&]() { entry->Seek(0); });
				expectSDKError(LIBMCENV_ERROR_CANNOTREADFROMZIPSTREAM, [&]() { own(entry->GetStreamReader()); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { entry->CopyFrom(nullptr); });
				zip->Discard();
			});
			registerTest("TextEntries", "Open the generated archive and read text entries by name", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				entry->WriteLine("first");
				auto next = own(zip->CreateZIPEntry("second.txt"));
				next->WriteString("second");
				zip->Finish();
				auto reader = own(f.state.OpenZIPStream(zip->GetUUID()));
				assertTrue(reader->GetEntryCount() == 2 && reader->ReadEntryAsString("root.txt", 32) == "first\n");
				assertTrue(reader->GetEntrySizeByName("second.txt") == 6 && reader->ReadEntryHead("second.txt", 3) == "sec");
			});
			registerTest("ImplicitClose", "Starting a second entry closes only the first entry", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				entry->WriteString("one");
				auto next = own(zip->CreateZIPEntry("two"));
				assertTrue(entry->IsFinished() && !next->IsFinished() && !zip->IsFinished());
				next->WriteString("two");
				zip->Finish();
			});
			registerTest("ExplicitClose", "Finishing an entry leaves the outer archive writable", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				entry->WriteString("one");
				entry->Finish();
				assertTrue(entry->IsFinished() && !zip->IsFinished());
				own(zip->CreateZIPEntry("second"))->WriteString("two");
				zip->Finish();
				assertTrue(own(f.state.OpenZIPStream(zip->GetUUID()))->GetEntryCount() == 2);
			});
			registerTest("ReadAfterFinish", "Opening a stream reader on a finished ZIP does not finalize it twice", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				entry->WriteString("content");
				zip->Finish();
				auto reader = own(zip->GetStreamReader());
				assertTrue(reader->GetSize() == zip->GetSize() && reader->GetUUID() == zip->GetUUID());
				assertTrue(streamBytes(reader.get()) == streamBytes(own(zip->GetStreamReader()).get()));
			});
			registerTest("AutoFinish", "Request a raw archive reader before closing the current entry", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				entry->WriteString("value");
				auto reader = own(zip->GetStreamReader());
				auto bytes = streamBytes(reader.get());
				assertTrue(zip->IsFinished() && bytes.size() > 4 && bytes[0] == 'P' && bytes[1] == 'K');
				assertTrue(reader->GetMIMEType() == "application/zip");
			});
			registerTest("CopySource", "Archive a stream from its beginning after seeking the source", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto reader = sampleReader(f, Bytes{'A','B','C'});
				reader->Seek(1);
				zip->CreateZIPEntryFromStream("data.txt", reader.get());
				zip->Finish();
				auto archive = own(f.state.OpenZIPStream(zip->GetUUID()));
				assertTrue(archive->ReadEntryAsString("data.txt", 10) == "ABC");
			});
			registerTest("CopyBlocks", "Preserve the size and exact binary content across a chunk boundary", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				auto data = pattern(1048585);
				auto source = sampleReader(f, data);
				entry->CopyFrom(source.get());
				zip->Finish();
				auto archive = own(f.state.OpenZIPStream(zip->GetUUID()));
				assertTrue(archive->GetEntrySizeByName("root.txt") == data.size());
				auto read = archive->ReadEntryAsString("root.txt", data.size());
				assertTrue(Bytes(read.begin(), read.end()) == data);
			});
			registerTest("InvalidCopy", "A null stream must not close the active entry", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				entry->WriteString("a");
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { zip->CreateZIPEntryFromStream("other.txt", nullptr); });
				entry->WriteString("b");
				zip->Finish();
				assertTrue(own(f.state.OpenZIPStream(zip->GetUUID()))->ReadEntryAsString("root.txt", 10) == "ab");
			});
			registerTest("DiscardArchive", "Discard an in-progress archive and verify it is unavailable", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				entry->WriteString("data");
				auto id = zip->GetUUID();
				zip->Discard();
				assertTrue(!f.state.LoadStream(id, false));
			});
			registerTest("RejectDiscard", "Keep the completed archive intact after a discard attempt", mandatory, [this]() {
				CEnvironmentFixture f;
				auto zip = own(f.state.CreateZIPStream("bundle.zip"));
				auto entry = own(zip->CreateZIPEntry("root.txt"));
				entry->WriteString("data");
				zip->Finish();
				expectSDKError(LIBMCENV_ERROR_ZIPSTREAMALREADYFINISHED, [&]() { zip->Discard(); });
				assertTrue(own(f.state.OpenZIPStream(zip->GetUUID()))->HasEntry("root.txt"));
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerFileIOTests()
{
	registerTestGroup(std::make_shared<CWorkingFilesTests>());
	registerTestGroup(std::make_shared<CTemporaryStreamsTests>());
	registerTestGroup(std::make_shared<CZIPWriterTests>());
}
