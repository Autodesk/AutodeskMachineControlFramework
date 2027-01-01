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

#include "amc_toolpathhandler.hpp"
#include "amc_scatterplot.hpp"
#include "libmcenv_imagedata.hpp"
#include <limits>

namespace AMCUnitTest {
	namespace {
		using Column = LibMCEnv::eDataTableColumnType;
		using Table = LibMCEnv::Impl::IDataTable;
		using Plot = LibMCEnv::Impl::IScatterPlot;

		auto sampleTable(CEnvironmentFixture& f)
		{
			auto table = own(f.state.CreateDataTable());
			table->AddColumn("x", "Position", Column::DoubleColumn);
			table->AddColumn("y", "Reading", Column::Int32Column);
			const double x[] = {1.5, -2, 4};
			const int32_t y[] = {3, 8, -1};
			table->SetDoubleColumnValues("x", 3, x);
			table->SetInt32ColumnValues("y", 3, y);
			return table;
		}

		std::string exportCSV(CEnvironmentFixture& f, Table* table, LibMCEnv::Impl::IDataTableCSVWriteOptions* options = nullptr)
		{
			auto writer = own(f.state.CreateTemporaryStream("measurements.csv", "text/csv"));
			table->WriteCSVToStream(writer.get(), options);
			auto reader = own(writer->GetStreamReader());
			Bytes bytes(reader->GetSize());
			reader->ReadAllData(bytes.size(), nullptr, bytes.data());
			return std::string(bytes.begin(), bytes.end());
		}

		auto roundTrip(CEnvironmentFixture& f, Table* table)
		{
			auto writer = own(f.state.CreateTemporaryStream("measurements.bin", "application/amcf-datatable"));
			auto options = own(table->CreateWriteOptions());
			table->WriteDataToStream(writer.get(), options.get());
			auto reader = own(writer->GetStreamReader());
			auto loaded = own(f.state.CreateDataTable());
			loaded->LoadFromStream(reader.get());
			return loaded;
		}

		auto axesFor(Table* table)
		{
			auto axes = own(table->CreateScatterPlotOptions());
			axes->SetXAxisColumn("x", 1, 0);
			axes->SetYAxisColumn("y", 1, 0);
			return axes;
		}

		bool point(Plot* plot, uint32_t index, double x, double y)
		{
			double actualX = 0, actualY = 0;
			plot->GetPointPosition(index, actualX, actualY);
			return actualX == x && actualY == y;
		}

		bool bounds(Plot* plot, double minX, double minY, double maxX, double maxY)
		{
			double a = 0, b = 0, c = 0, d = 0;
			plot->GetBoundaries(a, b, c, d);
			return a == minX && b == minY && c == maxX && d == maxY;
		}

		AMC::PScatterplot storedPlot(CEnvironmentFixture& f, Plot* plot)
		{
			return f.system()->getToolpathHandlerInstance()->restoreScatterplot(plot->GetUUID(), true);
		}
	}

	class CTableCSVTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TableCSV"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("Default", "Use a semicolon and three decimal places by default", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto options = own(table->CreateCSVWriteOptions());
				assertTrue(options->GetSeparator() == ";");
				assertTrue(exportCSV(f, table.get()) == "Position;Reading\n1.500;3\n-2.000;8\n4.000;-1\n");
			});
			registerTest("Custom", "Apply a custom separator to both header and data rows", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto options = own(table->CreateCSVWriteOptions());
				options->SetSeparator("|");
				assertTrue(exportCSV(f, table.get(), options.get()) == "Position|Reading\n1.500|3\n-2.000|8\n4.000|-1\n");
			});
			registerTest("IndependentOptions", "Keep options local to a single export", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto options = own(table->CreateCSVWriteOptions());
				options->SetSeparator(",");
				auto next = own(table->CreateCSVWriteOptions());
				assertTrue(next->GetSeparator() == ";" && options->GetSeparator() == ",");
			});
			registerTest("SeparatorLength", "Reject empty and multicharacter separators", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto options = own(table->CreateCSVWriteOptions());
				expectSDKError(LIBMCENV_ERROR_INVALIDCSVSEPARATOR, [&]() { options->SetSeparator(""); });
				expectSDKError(LIBMCENV_ERROR_INVALIDCSVSEPARATOR, [&]() { options->SetSeparator("::"); });
				assertTrue(options->GetSeparator() == ";");
			});
			registerTest("SeparatorControl", "Reject control and non ASCII bytes without changing the last valid choice", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto options = own(table->CreateCSVWriteOptions());
				options->SetSeparator(",");
				expectSDKError(LIBMCENV_ERROR_INVALIDCSVSEPARATOR, [&]() { options->SetSeparator("\n"); });
				expectSDKError(LIBMCENV_ERROR_INVALIDCSVSEPARATOR, [&]() { options->SetSeparator("\x7f"); });
				expectSDKError(LIBMCENV_ERROR_INVALIDCSVSEPARATOR, [&]() { options->SetSeparator("\x80"); });
				assertTrue(options->GetSeparator() == ",");
			});
			registerTest("QuotedHeader", "Escape separators and double quotes in column descriptions", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("v", "Force; \"N\"", Column::DoubleColumn);
				assertTrue(exportCSV(f, table.get()) == "\"Force; \"\"N\"\"\"\n");
			});
			registerTest("CustomHeader", "Escape the configured separator and preserve a literal semicolon", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("x", "Position, mm", Column::DoubleColumn);
				table->AddColumn("y", "Force; N", Column::DoubleColumn);
				auto options = own(table->CreateCSVWriteOptions());
				options->SetSeparator(",");
				assertTrue(exportCSV(f, table.get(), options.get()) == "\"Position, mm\",Force; N\n");
			});
			registerTest("HeaderBreak", "Quote line breaks inside a header field", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("v", "Line\r\nbreak", Column::DoubleColumn);
				assertTrue(exportCSV(f, table.get()) == "\"Line\r\nbreak\"\n");
			});
			registerTest("HeaderOnly", "Write column descriptions when there are no rows", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("x", "X", Column::DoubleColumn);
				table->AddColumn("y", "Y", Column::BoolColumn);
				assertTrue(exportCSV(f, table.get()) == "X;Y\n");
			});
			registerTest("MissingCells", "Pad a shorter integer column with zeros", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				const int32_t y[] = {7};
				table->SetInt32ColumnValues("y", 1, y);
				assertTrue(exportCSV(f, table.get()) == "Position;Reading\n1.500;7\n-2.000;0\n4.000;0\n");
			});
			registerTest("SignedLimits", "Export signed minima without negating the minimum signed integer", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("a", "A", Column::Int32Column);
				table->AddColumn("b", "B", Column::Int64Column);
				const int32_t a[] = {(std::numeric_limits<int32_t>::min)(), 0};
				const int64_t b[] = {(std::numeric_limits<int64_t>::min)(), -1};
				table->SetInt32ColumnValues("a", 2, a);
				table->SetInt64ColumnValues("b", 2, b);
				assertTrue(exportCSV(f, table.get()) == "A;B\n-2147483648;-9223372036854775808\n0;-1\n");
			});
			registerTest("UnsignedLimits", "Preserve every decimal digit of unsigned integers and timestamps", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("u", "U", Column::Uint64Column);
				table->AddColumn("t", "T", Column::TimestampColumn);
				const uint64_t v[] = {(std::numeric_limits<uint64_t>::max)()};
				table->SetUint64ColumnValues("u", 1, v);
				table->SetTimestampColumnValues("t", 1, v);
				assertTrue(exportCSV(f, table.get()) == "U;T\n18446744073709551615;18446744073709551615\n");
			});
			registerTest("Rounding", "Carry a fractional digit into the integer part and retain leading zeros", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("v", "V", Column::DoubleColumn);
				const double values[] = {0.003, -3.9999, 0, 0.125};
				table->SetDoubleColumnValues("v", 4, values);
				assertTrue(exportCSV(f, table.get()) == "V\n0.003\n-4.000\n0.000\n0.125\n");
			});
			registerTest("ChunkBoundary", "Verify every row across the 4096 row export boundary", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("v", "V", Column::Uint32Column);
				std::vector<uint32_t> values(4097);
				std::string expected = "V\n";
				for (uint32_t i = 0; i < values.size(); ++i) {
					values[i] = i;
					expected += std::to_string(i) + "\n";
				}
				table->SetUint32ColumnValues("v", values.size(), values.data());
				assertTrue(exportCSV(f, table.get()) == expected);
			});
			registerTest("NullWriter", "Require a destination for both serialization methods", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { table->WriteCSVToStream(nullptr, nullptr); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { table->WriteDataToStream(nullptr, nullptr); });
			});
		}
	};

	class CTableRowsTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TableRows"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("RemoveLongest", "Recompute both row counts when removing the longest column", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				const int32_t y[] = {7};
				table->SetInt32ColumnValues("y", 1, y);
				table->RemoveColumn("x");
				assertTrue(table->GetRowCount64() == 1 && table->GetRowCount() == 1);
				assertTrue(exportCSV(f, table.get()) == "Reading\n7\n");
			});
			registerTest("RemoveLast", "Remove all rows and reuse a previous identifier", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				table->RemoveColumn("x");
				table->RemoveColumn("y");
				table->AddColumn("y", "Flag", Column::BoolColumn);
				assertTrue(table->GetRowCount64() == 0 && table->GetColumnType(0) == Column::BoolColumn);
			});
			registerTest("ReplaceLongest", "Adjust row count after shrinking the last long column", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				const int32_t y[] = {7};
				table->SetInt32ColumnValues("y", 1, y);
				const double x[] = {2,3};
				table->SetDoubleColumnValues("x", 2, x);
				assertTrue(table->GetRowCount() == 2 && table->GetColumnCount() == 2);
			});
			registerTest("PaddedRead", "Fill exactly the missing rows and leave caller padding intact", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				const int32_t y[] = {7};
				table->SetInt32ColumnValues("y", 1, y);
				int32_t values[] = {-1,-1,-1,-1};
				uint64_t needed = 0;
				table->GetInt32ColumnValues("y", 4, &needed, values);
				assertTrue(needed == 3 && values[0] == 7 && values[1] == 0 && values[2] == 0 && values[3] == -1);
			});
			registerTest("ShortRead", "Reject a short read before writing to the destination", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				double values[] = {5,6};
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { table->GetDoubleColumnValues("x", 2, nullptr, values); });
				assertTrue(values[0] == 5 && values[1] == 6);
			});
			registerTest("UnknownColumn", "Reject missing columns on metadata read and removal", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				std::string description;
				Column type{};
				expectSDKError(LIBMCENV_ERROR_COLUMNIDENTIFIERNOTFOUND, [&]() { table->GetColumnInformation("missing", description, type); });
				expectSDKError(LIBMCENV_ERROR_COLUMNIDENTIFIERNOTFOUND, [&]() { table->RemoveColumn("missing"); });
				assertTrue(table->GetColumnCount() == 2);
			});
			registerTest("ColumnIndex", "Reject invalid indices on all metadata accessors", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				expectSDKError(LIBMCENV_ERROR_INVALIDCOLUMNINDEX, [&]() { table->GetColumnType(2); });
				expectSDKError(LIBMCENV_ERROR_INVALIDCOLUMNINDEX, [&]() { table->GetColumnDescription(2); });
				expectSDKError(LIBMCENV_ERROR_INVALIDCOLUMNINDEX, [&]() { table->GetColumnIdentifier(2); });
			});
			registerTest("InvalidIdentifiers", "Reject empty and malformed column names before registration", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				expectSDKError(LIBMCENV_ERROR_COLUMNIDENTIFIEREMPTY, [&]() { table->AddColumn("", "A", Column::Int32Column); });
				expectSDKError(LIBMCENV_ERROR_INVALIDCOLUMNIDENTIFIER, [&]() { table->AddColumn("bad name", "A", Column::DoubleColumn); });
				assertTrue(table->GetColumnCount() == 0);
			});
			registerTest("MismatchedTypes", "Reject mismatched typed getters and setters without modifying the table", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				const int64_t v[] = {123};
				expectSDKError(LIBMCENV_ERROR_COLUMNISNOTOFTYPEINT64, [&]() { table->SetInt64ColumnValues("y", 1, v); });
				expectSDKError(LIBMCENV_ERROR_COLUMNISNOTOFTYPEFLOAT, [&]() { table->GetFloatColumnValues("x", 0, nullptr, nullptr); });
				expectSDKError(LIBMCENV_ERROR_COLUMNISNOTOFTYPETIMESTAMP, [&]() { table->GetTimestampColumnValues("y", 0, nullptr, nullptr); });
				assertTrue(table->GetRowCount() == 3);
			});
			registerTest("NullInput", "Reject missing values for nonempty columns", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				expectSDKError(LIBMCENV_ERROR_COLUMNBUFFERISNULL, [&]() { table->SetDoubleColumnValues("x", 2, nullptr); });
				expectSDKError(LIBMCENV_ERROR_COLUMNBUFFERISNULL, [&]() { table->SetInt32ColumnValues("y", 1, nullptr); });
			});
			registerTest("BinaryMetadata", "Round trip column order type and description through temporary storage", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto loaded = roundTrip(f, table.get());
				std::string description;
				Column type{};
				loaded->GetColumnInformation("y", description, type);
				assertTrue(description == "Reading" && type == Column::Int32Column);
				assertTrue(loaded->GetColumnIdentifier(0) == "x" && loaded->GetColumnIdentifier(1) == "y");
				assertTrue(exportCSV(f, loaded.get()) == exportCSV(f, table.get()));
			});
			registerTest("BinaryUnequalRows", "Preserve individual column lengths through serialization", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				const int32_t y[] = {7};
				table->SetInt32ColumnValues("y", 1, y);
				auto loaded = roundTrip(f, table.get());
				assertTrue(loaded->GetRowCount64() == 3);
				loaded->RemoveColumn("x");
				assertTrue(loaded->GetRowCount64() == 1);
			});
			registerTest("ClearAndReuse", "Clear column metadata and row state before reusing the table", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				table->Clear();
				assertTrue(table->GetColumnCount() == 0 && table->GetRowCount() == 0 && !table->HasColumn("x"));
				table->AddColumn("x", "New", Column::Uint64Column);
				assertTrue(table->GetColumnType(0) == Column::Uint64Column);
			});
		}
	};

	class CTableScatterTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TableScatter"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ColumnLifetime", "Copy a borrowed column and retain its values after the source handle closes", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("a", "x", 1, 0, 0);
				axes->AddDataChannel("b", "y", 2, 1, 0);
				auto channels = own(axes->ListDataChannels());
				assertTrue(channels->MoveNext());
				auto channel = own(channels->GetCurrentScatterPlotDataChannel());
				auto columns = own(channel->ListScatterPlotDataColumns());
				assertTrue(columns->MoveNext() && channels->MoveNext());
				auto target = own(channels->GetCurrentScatterPlotDataChannel());
				{
					auto source = own(columns->GetCurrentScatterPlotDataColumn());
					target->AddScatterPlotDataColumn(source.get());
				}
				auto copied = own(target->ListScatterPlotDataColumns());
				assertTrue(copied->MoveNext() && own(copied->GetCurrentScatterPlotDataColumn())->GetColumnIdentifier() == "x");
				assertTrue(copied->MoveNext() && !copied->MoveNext());
			});
			registerTest("Defaults", "Initialize axes without identifiers and with identity transforms", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = own(table->CreateScatterPlotOptions());
				assertTrue(axes->GetXAxisColumn().empty() && axes->GetYAxisColumn().empty());
				assertTrue(axes->GetXAxisScaling() == 1 && axes->GetYAxisScaling() == 1);
				assertTrue(axes->GetXAxisOffset() == 0 && axes->GetYAxisOffset() == 0);
			});
			registerTest("MissingOptions", "Reject null options", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(table->CalculateScatterPlot(nullptr)); });
			});
			registerTest("MissingAxis", "Require both identifiers before calculating a plot", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = own(table->CreateScatterPlotOptions());
				expectSDKError(LIBMCENV_ERROR_NOXAXISCOLUMNGIVEN, [&]() { own(table->CalculateScatterPlot(axes.get())); });
				axes->SetXAxisColumn("x", 1, 0);
				expectSDKError(LIBMCENV_ERROR_NOYAXISCOLUMNGIVEN, [&]() { own(table->CalculateScatterPlot(axes.get())); });
			});
			registerTest("UnknownAxis", "Reject unknown column identifiers", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				axes->SetYAxisColumn("missing", 1, 0);
				expectSDKError(LIBMCENV_ERROR_COLUMNIDENTIFIERNOTFOUND, [&]() { own(table->CalculateScatterPlot(axes.get())); });
			});
			registerTest("MixedAxes", "Use double and signed integer values in insertion order", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(plot->GetPointCount() == 3 && point(plot.get(), 0, 1.5, 3));
				assertTrue(point(plot.get(), 1, -2, 8) && point(plot.get(), 2, 4, -1));
				assertTrue(bounds(plot.get(), -2, -1, 4, 8));
			});
			registerTest("Transforms", "Apply negative scale and offset before computing boundaries", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				axes->SetXAxisColumn("x", -2, 1);
				axes->SetYAxisColumn("y", 0.5, -1);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(point(plot.get(), 0, -2, 0.5) && point(plot.get(), 2, -7, -1.5));
				assertTrue(bounds(plot.get(), -7, -1.5, 5, 3));
			});
			registerTest("ConstantAxis", "Allow a constant axis and a repeated source column", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				axes->SetXAxisColumn("y", 0, 7);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(bounds(plot.get(), 7, -1, 7, 8));
			});
			registerTest("Empty", "Return zero bounds for an empty table with axes", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("x", "X", Column::FloatColumn);
				table->AddColumn("y", "Y", Column::BoolColumn);
				auto axes = axesFor(table.get());
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(plot->GetPointCount() == 0 && bounds(plot.get(), 0, 0, 0, 0));
			});
			registerTest("MissingCoordinates", "Fill absent coordinates with zero", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				const int32_t y[] = {7};
				table->SetInt32ColumnValues("y", 1, y);
				auto axes = axesFor(table.get());
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(point(plot.get(), 0, 1.5, 7) && point(plot.get(), 2, 4, 0));
			});
			registerTest("PointIndex", "Reject a point beyond the last row", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				expectSDKError(LIBMCENV_ERROR_INVALIDSCATTERPLOTPOINTINDEX, [&]() { point(plot.get(), 3, 0, 0); });
			});
			registerTest("Snapshot", "Keep calculated positions independent of later table edits", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				table->Clear();
				assertTrue(point(plot.get(), 1, -2, 8) && plot->GetPointCount() == 3);
			});
			registerTest("DistinctInstances", "Keep separately calculated plots independent after release", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				auto second = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(plot->GetUUID() != second->GetUUID());
				plot->Release();
				assertTrue(plot->GetPointCount() == 0 && second->GetPointCount() == 3);
			});
			registerTest("ReleasedBounds", "Clear bounds and points together on release", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				plot->Release();
				plot->Release();
				assertTrue(bounds(plot.get(), 0, 0, 0, 0));
				expectSDKError(LIBMCENV_ERROR_INVALIDSCATTERPLOTPOINTINDEX, [&]() { point(plot.get(), 0, 0, 0); });
			});
			registerTest("EmptyChannels", "Return an empty iterator before adding any channels", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				auto channels = own(axes->ListDataChannels());
				expectSDKError(LIBMCENV_ERROR_INVALIDITERATOR, [&]() { own(channels->GetCurrentScatterPlotDataChannel()); });
				assertTrue(!channels->MoveNext());
			});
			registerTest("ChannelMetadata", "Expose identifiers scaling and offsets on individual channel columns", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("signal", "x", -2, 4, 0xff);
				axes->AddDataChannel("signal", "y", 2, 1, 0xff00);
				auto channels = own(axes->ListDataChannels());
				assertTrue(channels->MoveNext());
				auto channel = own(channels->GetCurrentScatterPlotDataChannel());
				auto columns = own(channel->ListScatterPlotDataColumns());
				assertTrue(channel->GetChannelIdentifier() == "signal");
				expectSDKError(LIBMCENV_ERROR_INVALIDITERATOR, [&]() { own(columns->GetCurrentScatterPlotDataColumn()); });
				assertTrue(columns->MoveNext());
				auto first = own(columns->GetCurrentScatterPlotDataColumn());
				assertTrue(first->GetColumnIdentifier() == "x" && first->GetScaleFactor() == -2 && first->GetOffsetFactor() == 4);
				assertTrue(columns->MoveNext());
				auto second = own(columns->GetCurrentScatterPlotDataColumn());
				assertTrue(second->GetColumnIdentifier() == "y" && second->GetScaleFactor() == 2 && second->GetOffsetFactor() == 1);
				assertTrue(!columns->MoveNext() && !channels->MoveNext());
			});
			registerTest("ChannelSnapshot", "Keep an iterator stable after adding another channel", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("signal", "x", -2, 4, 0xff);
				axes->AddDataChannel("signal", "y", 2, 1, 0xff00);
				auto channels = own(axes->ListDataChannels());
				axes->AddDataChannel("extra", "y", 1, 0, 0);
				assertTrue(channels->MoveNext() && !channels->MoveNext());
				auto latest = own(axes->ListDataChannels());
				assertTrue(latest->MoveNext() && latest->MoveNext() && !latest->MoveNext());
			});
			registerTest("DuplicateColumn", "Reject a duplicate channel column and preserve the original", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("signal", "x", -2, 4, 0xff);
				axes->AddDataChannel("signal", "y", 2, 1, 0xff00);
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { axes->AddDataChannel("signal", "x", 1, 0, 0); });
				auto channels = own(axes->ListDataChannels());
				assertTrue(channels->MoveNext());
				auto channel = own(channels->GetCurrentScatterPlotDataChannel());
				auto columns = own(channel->ListScatterPlotDataColumns());
				assertTrue(columns->MoveNext() && own(columns->GetCurrentScatterPlotDataColumn())->GetScaleFactor() == -2);
			});
			registerTest("StoredChannels", "Store each transformed channel column under the plot UUID", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("signal", "x", -2, 4, 0xff);
				axes->AddDataChannel("signal", "y", 2, 1, 0xff00);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				auto stored = storedPlot(f, plot.get());
				const auto& data = stored->getChannelEntries().at("signal");
				assertTrue(data.at("x") == std::vector<double>({1,8,-4}));
				assertTrue(data.at("y") == std::vector<double>({7,17,-1}));
			});
			registerTest("ReleasedChannels", "Drop stored channel samples together with positions", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("signal", "x", -2, 4, 0xff);
				axes->AddDataChannel("signal", "y", 2, 1, 0xff00);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				auto stored = storedPlot(f, plot.get());
				plot->Release();
				assertTrue(stored->isEmpty() && stored->getChannelEntries().empty());
			});
			registerTest("Uint32Axis", "Map Uint32 and Int64 values to coordinates and channel data", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("x", "X", Column::Uint32Column);
				table->AddColumn("y", "Y", Column::Int64Column);
				const uint32_t x[] = {42};
				const int64_t y[] = {-5};
				table->SetUint32ColumnValues("x", 1, x);
				table->SetInt64ColumnValues("y", 1, y);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("values", "x", 2, 1, 0);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(point(plot.get(), 0, 42, -5));
				auto stored = storedPlot(f, plot.get());
				assertTrue(stored->getChannelEntries().at("values").at("x").at(0) == 2.0 * 42 + 1);
			});
			registerTest("Int64Axis", "Map Int64 and Uint32 values to coordinates and channel data", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("x", "X", Column::Int64Column);
				table->AddColumn("y", "Y", Column::Uint32Column);
				const int64_t x[] = {-5};
				const uint32_t y[] = {42};
				table->SetInt64ColumnValues("x", 1, x);
				table->SetUint32ColumnValues("y", 1, y);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("values", "x", 2, 1, 0);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(point(plot.get(), 0, -5, 42));
				auto stored = storedPlot(f, plot.get());
				assertTrue(stored->getChannelEntries().at("values").at("x").at(0) == 2.0 * -5 + 1);
			});
			registerTest("Uint64Axis", "Map Uint64 and Float values to coordinates and channel data", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("x", "X", Column::Uint64Column);
				table->AddColumn("y", "Y", Column::FloatColumn);
				const uint64_t x[] = {12345678900};
				const float y[] = {0.25f};
				table->SetUint64ColumnValues("x", 1, x);
				table->SetFloatColumnValues("y", 1, y);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("values", "x", 2, 1, 0);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(point(plot.get(), 0, 12345678900, 0.25f));
				auto stored = storedPlot(f, plot.get());
				assertTrue(stored->getChannelEntries().at("values").at("x").at(0) == 2.0 * 12345678900 + 1);
			});
			registerTest("FloatAxis", "Map Float and Uint64 values to coordinates and channel data", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("x", "X", Column::FloatColumn);
				table->AddColumn("y", "Y", Column::Uint64Column);
				const float x[] = {0.25f};
				const uint64_t y[] = {12345678900};
				table->SetFloatColumnValues("x", 1, x);
				table->SetUint64ColumnValues("y", 1, y);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("values", "x", 2, 1, 0);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(point(plot.get(), 0, 0.25f, 12345678900));
				auto stored = storedPlot(f, plot.get());
				assertTrue(stored->getChannelEntries().at("values").at("x").at(0) == 2.0 * 0.25f + 1);
			});
			registerTest("BoolAxis", "Map Bool and Timestamp values to coordinates and channel data", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("x", "X", Column::BoolColumn);
				table->AddColumn("y", "Y", Column::TimestampColumn);
				const uint8_t x[] = {1};
				const uint64_t y[] = {2000000};
				table->SetBoolColumnValues("x", 1, x);
				table->SetTimestampColumnValues("y", 1, y);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("values", "x", 2, 1, 0);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(point(plot.get(), 0, 1, 2000000));
				auto stored = storedPlot(f, plot.get());
				assertTrue(stored->getChannelEntries().at("values").at("x").at(0) == 2.0 * 1 + 1);
			});
			registerTest("TimestampAxis", "Map Timestamp and Bool values to coordinates and channel data", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("x", "X", Column::TimestampColumn);
				table->AddColumn("y", "Y", Column::BoolColumn);
				const uint64_t x[] = {2000000};
				const uint8_t y[] = {1};
				table->SetTimestampColumnValues("x", 1, x);
				table->SetBoolColumnValues("y", 1, y);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("values", "x", 2, 1, 0);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(point(plot.get(), 0, 2000000, 1));
				auto stored = storedPlot(f, plot.get());
				assertTrue(stored->getChannelEntries().at("values").at("x").at(0) == 2.0 * 2000000 + 1);
			});
			registerTest("Int32Axis", "Map Int32 and Double values to coordinates and channel data", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("x", "X", Column::Int32Column);
				table->AddColumn("y", "Y", Column::DoubleColumn);
				const int32_t x[] = {-2};
				const double y[] = {-1.5};
				table->SetInt32ColumnValues("x", 1, x);
				table->SetDoubleColumnValues("y", 1, y);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("values", "x", 2, 1, 0);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(point(plot.get(), 0, -2, -1.5));
				auto stored = storedPlot(f, plot.get());
				assertTrue(stored->getChannelEntries().at("values").at("x").at(0) == 2.0 * -2 + 1);
			});
			registerTest("DoubleAxis", "Map Double and Int32 values to coordinates and channel data", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = own(f.state.CreateDataTable());
				table->AddColumn("x", "X", Column::DoubleColumn);
				table->AddColumn("y", "Y", Column::Int32Column);
				const double x[] = {-1.5};
				const int32_t y[] = {-2};
				table->SetDoubleColumnValues("x", 1, x);
				table->SetInt32ColumnValues("y", 1, y);
				auto axes = axesFor(table.get());
				axes->AddDataChannel("values", "x", 2, 1, 0);
				auto plot = own(table->CalculateScatterPlot(axes.get()));
				assertTrue(point(plot.get(), 0, -1.5, -2));
				auto stored = storedPlot(f, plot.get());
				assertTrue(stored->getChannelEntries().at("values").at("x").at(0) == 2.0 * -1.5 + 1);
			});
		}
	};

	class CExportPipelineTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ExportPipeline"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("BinaryReopen", "Recover table metadata and measurements after reopening storage", mandatory, [this]() {
				CTemporaryDatabase db;
				std::string id;
				{
					CEnvironmentFixture producer(db);
					auto writer = own(producer.state.CreateTemporaryStream("data.bin", "application/amcf-datatable"));
					auto table = sampleTable(producer);
					table->WriteDataToStream(writer.get(), nullptr);
					writer->Finish();
					id = writer->GetUUID();
				}
				CEnvironmentFixture f(db);
				auto reader = own(f.state.LoadStream(id, true));
				auto table = own(f.state.CreateDataTable());
				table->LoadFromStream(reader.get());
				assertTrue(exportCSV(f, table.get()) == "Position;Reading\n1.500;3\n-2.000;8\n4.000;-1\n");
			});
			registerTest("ArchiveReopen", "Reopen CSV and PNG entries after destroying all writer handles", mandatory, [this]() {
				CTemporaryDatabase db;
				std::string id;
				{
					CEnvironmentFixture producer(db);
					auto zip = own(producer.state.CreateZIPStream("report.zip"));
					auto csv = own(zip->CreateZIPEntry("samples.csv"));
					sampleTable(producer)->WriteCSVToStream(csv.get(), nullptr);
					csv->Finish();
					auto image = own(LibMCEnv::Impl::CImageData::createEmpty(2, 1, 96, 96, LibMCEnv::eImagePixelFormat::RGB24bit));
					image->SetPixel(0, 0, 0x123456);
					auto entry = own(zip->CreateZIPEntry("image.png"));
					own(image->CreatePNGImage(nullptr))->WriteToStream(entry.get());
					zip->Finish();
					id = zip->GetUUID();
				}
				CEnvironmentFixture f(db);
				auto archive = own(f.state.OpenZIPStream(id));
				assertTrue(archive->GetEntryCount() == 2);
				assertTrue(archive->ReadEntryAsString("samples.csv", 256) == "Position;Reading\n1.500;3\n-2.000;8\n4.000;-1\n");
				auto png = archive->ReadEntryAsString("image.png", 4096);
				auto image = own(LibMCEnv::Impl::CImageData::createFromPNG(reinterpret_cast<const uint8_t*>(png.data()),
					png.size(), 96, 96, LibMCEnv::eImagePixelFormat::RGB24bit));
				assertTrue(image->GetPixel(0, 0) == 0x123456 && image->GetPixel(1, 0) == 0xffffff);
			});
			registerTest("ReloadPlot", "Calculate transformed channel samples from a binary table copy", mandatory, [this]() {
				CEnvironmentFixture f;
				auto table = sampleTable(f);
				auto loaded = roundTrip(f, table.get());
				table->Clear();
				auto axes = axesFor(loaded.get());
				axes->AddDataChannel("level", "y", -1, 3, 0);
				auto plot = own(loaded->CalculateScatterPlot(axes.get()));
				assertTrue(bounds(plot.get(), -2, -1, 4, 8));
				auto stored = storedPlot(f, plot.get());
				assertTrue(stored->getChannelEntries().at("level").at("y") == std::vector<double>({0,-5,4}));
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerTableExportTests()
{
	registerTestGroup(std::make_shared<CTableCSVTests>());
	registerTestGroup(std::make_shared<CTableRowsTests>());
	registerTestGroup(std::make_shared<CTableScatterTests>());
	registerTestGroup(std::make_shared<CExportPipelineTests>());
}
