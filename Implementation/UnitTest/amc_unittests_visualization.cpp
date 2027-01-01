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

#include "libmc_apirequesthandler.hpp"
#include "amc_api_handler_meshgeometry.hpp"
#include "amc_api_handler_meshedges.hpp"
#include "amc_api_handler_pointcloud.hpp"
#include "amc_api_handler_pointchanneldata.hpp"
#include "amc_api_handler_image.hpp"
#include "amc_api_handler_dataseries.hpp"
#include "amc_meshentity.hpp"
#include "amc_meshhandler.hpp"
#include "amc_scatterplot.hpp"
#include "amc_ui_handler.hpp"
#include "libmcenv_imagedata.hpp"
#include "libmcenv_meshobject.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <set>

namespace AMCUnitTest {
	namespace {
		using Floats = std::vector<float>;
		using Point = std::array<float, 3>;
		using Segment = std::pair<Point, Point>;
		using Segments = std::set<Segment>;
		constexpr auto rgb = LibMCEnv::eImagePixelFormat::RGB24bit;
		const Point a = {-2, 0, 0}, b = {2, 0, 0}, c = {2, 3, 0}, d = {-2, 3, 0};

		Bytes bytes(const AMC::PAPIResponse& response)
		{
			if (!response->getStreamSize())
				return {};
			return Bytes(response->getStreamData(), response->getStreamData() + response->getStreamSize());
		}

		Floats floats(const AMC::PAPIResponse& response)
		{
			if (response->getContentType() != "application/binary" || response->getStreamSize() % sizeof(float))
				throw std::runtime_error("Expected a binary float array");
			Floats values(response->getStreamSize() / sizeof(float));
			if (!values.empty())
				std::memcpy(values.data(), response->getStreamData(), response->getStreamSize());
			return values;
		}

		std::string textBody(const AMC::PAPIResponse& response)
		{
			auto data = bytes(response);
			return std::string(data.begin(), data.end());
		}

		std::string upperID(std::string id)
		{
			for (auto& ch : id)
				if (ch >= 'a' && ch <= 'f')
					ch -= 'a' - 'A';
			return id;
		}

		// Compare undirected edges without relying on the mesh's internal traversal order.
		Segment segment(Point first, Point second)
		{
			return first < second ? Segment(first, second) : Segment(second, first);
		}

		Segments segments(const AMC::PAPIResponse& response)
		{
			auto values = floats(response);
			if (values.size() % 6)
				throw std::runtime_error("Incomplete edge in mesh response");
			Segments result;
			for (size_t i = 0; i < values.size(); i += 6) {
				auto edge = segment({values[i], values[i + 1], values[i + 2]},
					{values[i + 3], values[i + 4], values[i + 5]});
				if (edge.first == edge.second || !result.insert(edge).second)
					throw std::runtime_error("Degenerate or duplicate edge in mesh response");
			}
			return result;
		}

		std::vector<double> column(const rapidjson::Value& doc, const char* name)
		{
			const auto& values = field(doc, name, rapidjson::kArrayType);
			std::vector<double> result;
			for (const auto& value : values.GetArray()) {
				if (!value.IsNumber())
					throw std::runtime_error("Expected a numeric channel entry");
				result.push_back(value.GetDouble());
			}
			return result;
		}

		struct CVisualFixture : CEnvironmentFixture {
			AMC::PAPIAuth authentication(bool authorized)
			{
				return std::make_shared<AMC::CAPIAuth>(Utils::createUUID(), std::string(64, 'a'), user, authorized, nullptr);
			}

			auto open(const std::string& path)
			{
				return std::make_unique<LibMC::Impl::CAPIRequestHandler>(api(), "/api/" + path, Request::rtGet,
					authentication(true), system()->getLoggerInstance());
			}

			AMC::PAPIResponse get(const std::string& path, bool authorized = true)
			{
				auto auth = authentication(authorized);
				AMC::CAPIFormFields fields;
				auto response = api()->handleRequest("api/" + path, Request::rtGet, nullptr, 0, fields, auth, nullptr);
				if (!response || response->getHTTPCode() != 200)
					throw std::runtime_error(path + " failed " + (response ? textBody(response) : "without a response"));
				return response;
			}

			uint32_t error(const std::string& path, uint32_t status = 400, Request method = Request::rtGet, bool authorized = true)
			{
				return numberField(request(method, "api/" + path, "", status, authorized), "errorcode");
			}

			std::string mesh(const std::vector<Lib3MF::sPosition>& vertices, const std::vector<Lib3MF::sTriangle>& triangles)
			{
				auto entity = std::make_shared<AMC::CMeshEntity>(Utils::createUUID(), "sample");
				if (!triangles.empty()) {
					auto model3MF = system()->toolpathHandler()->getLib3MFWrapper()->CreateModel();
					auto source = model3MF->AddMeshObject();
					source->SetGeometry(vertices, triangles);
					entity->loadFrom3MF(source.get());
				}
				LibMCEnv::Impl::CMeshObject object(system()->getMeshHandlerInstance(), entity);
				return own(object.MakePersistent(false))->GetUUID();
			}

			std::string panel()
			{
				return mesh({{{-2,0,0}}, {{2,0,0}}, {{2,3,0}}, {{-2,3,0}}}, {{{0,1,2}}, {{0,2,3}}});
			}

			std::string solid()
			{
				return mesh({{{0,0,0}}, {{2,0,0}}, {{0,3,0}}, {{0,0,4}}},
					{{{0,2,1}}, {{0,1,3}}, {{0,3,2}}, {{1,2,3}}});
			}

			std::string folded(float height)
			{
				return mesh({{{-2,0,0}}, {{2,0,0}}, {{0,1,0}}, {{0,-1,height}}}, {{{0,1,2}}, {{1,0,3}}});
			}

			auto plot(bool withChannels = true, bool transform = false)
			{
				auto table = own(state.CreateDataTable());
				table->AddColumn("x", "Position", LibMCEnv::eDataTableColumnType::DoubleColumn);
				table->AddColumn("y", "Reading", LibMCEnv::eDataTableColumnType::Int32Column);
				const double x[] = {1.5, -2, 4};
				const int32_t y[] = {3, 8, -1};
				table->SetDoubleColumnValues("x", 3, x);
				table->SetInt32ColumnValues("y", 3, y);
				auto axes = own(table->CreateScatterPlotOptions());
				axes->SetXAxisColumn("x", transform ? -2 : 1, transform ? 1 : 0);
				axes->SetYAxisColumn("y", transform ? 0.5 : 1, transform ? -1 : 0);
				if (withChannels) {
					axes->AddDataChannel("signal", "x", -2, 4, 0xff);
					axes->AddDataChannel("signal", "y", 2, 1, 0xff00);
					axes->AddDataChannel("extra", "y", 1, 0, 0);
				}
				return own(table->CalculateScatterPlot(axes.get()));
			}

			auto series()
			{
				auto data = own(state.CreateDataSeries("temperature"));
				const LibMCEnv::sTimeStreamEntry entries[] = {{125000, 1.5}, {1500000, -2}, {3000000, 0}};
				data->SetAllEntries(3, entries);
				return data;
			}

			std::string image(bool jpeg = false)
			{
				auto source = own(state.CreateEmptyImage(3, 2, 96, 96, rgb));
				auto writer = own(state.CreateTemporaryStream(jpeg ? "test.jpg" : "test.png", jpeg ? "image/jpeg" : "image/png"));
				if (jpeg)
					own(source->CreateJPEGImage(nullptr))->WriteToStream(writer.get());
				else
					own(source->CreatePNGImage(nullptr))->WriteToStream(writer.get());
				writer->Finish();
				return writer->GetUUID();
			}
		};
	}

	class CMeshGeometryAPITests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "MeshGeometryAPI"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("TriangleLayout", "Return three XYZ vertices for a single face", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.mesh({{{1,2,3}}, {{4,2,3}}, {{1,6,3}}}, {{{0,1,2}}});
				assertTrue(floats(f.get("meshgeometry/" + id)) == Floats({1,2,3, 4,2,3, 1,6,3}));
			});
			registerTest("FaceWinding", "Keep reversed face winding intact", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.mesh({{{0,0,0}}, {{1,0,0}}, {{0,1,0}}}, {{{0,2,1}}});
				assertTrue(floats(f.get("meshgeometry/" + id)) == Floats({0,0,0, 0,1,0, 1,0,0}));
			});
			registerTest("SignedCoordinates", "Retain negative and fractional coordinates in each dimension", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.mesh({{{-1.5f,0,-0.5f}}, {{0,-2.5f,1}}, {{1,1,0.25f}}}, {{{0,1,2}}});
				assertTrue(floats(f.get("meshgeometry/" + id)) == Floats({-1.5f,0,-0.5f, 0,-2.5f,1, 1,1,0.25f}));
			});
			registerTest("UnusedVertex", "Exclude vertices unreferenced by any face", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.mesh({{{0,0,0}}, {{1,0,0}}, {{0,1,0}}, {{100,100,100}}}, {{{0,1,2}}});
				auto values = floats(f.get("meshgeometry/" + id));
				assertTrue(values.size() == 9 && std::find(values.begin(), values.end(), 100) == values.end());
			});
			registerTest("ClosedSolid", "Emit four triangles and preserve out-of-plane coordinates", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.solid();
				auto data = floats(f.get("meshgeometry/" + id));
				assertTrue(data.size() == 36 && std::count(data.begin(), data.end(), 4.0f) == 3);
			});
			registerTest("EmptyMesh", "Return an empty binary body for a published mesh without faces", mandatory, [this]() {
				CVisualFixture f;
				auto result = f.get("meshgeometry/" + f.mesh({}, {}));
				assertTrue(floats(result).empty() && result->getStreamData() == nullptr);
			});
			registerTest("Disconnected", "Keep disconnected triangles in one response", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.mesh({{{0,0,0}}, {{1,0,0}}, {{0,1,0}}, {{7,8,9}}, {{8,8,9}}, {{7,9,9}}}, {{{0,1,2}}, {{3,4,5}}});
				auto data = floats(f.get("meshgeometry/" + id));
				assertTrue(data.size() == 18 && data[9] == 7 && data[10] == 8 && data[11] == 9);
			});
			registerTest("BufferLayout", "Return unframed 32-bit coordinates without a download filename", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				auto response = f.get(path);
				assertTrue(response->getStreamSize() == 72 && response->getContentType() == "application/binary");
				assertTrue(response->getContentDispositionName().empty());
			});
			registerTest("NormalizeID", "Resolve uppercase UUIDs to the registered mesh", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				assertTrue(bytes(f.get("meshgeometry/" + upperID(id))) == bytes(f.get(path)));
			});
			registerTest("IndependentMeshes", "Resolve each mesh by its own ID", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				auto other = f.solid();
				assertTrue(floats(f.get("meshgeometry/" + other)).size() == 36 && floats(f.get(path)).size() == 18);
			});
			registerTest("Unloaded", "Stop serving a mesh after the SDK unloads it", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				f.system()->getMeshHandlerInstance()->unloadMeshEntity(id);
				assertTrue(f.error(path, 404) == LIBMC_ERROR_URLNOTFOUND);
			});
			registerTest("ShortID", "Reject incomplete identifiers", mandatory, [this]() {
				CVisualFixture f;
				assertTrue(f.error("meshgeometry/1234") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("MalformedID", "Require canonical UUID separator positions", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				id[8] = '_';
				assertTrue(f.error("meshgeometry/" + id) == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("TrailingBytes", "Reject additional characters appended to a valid UUID", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				assertTrue(f.error(path + "x") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("GetOnly", "Reject writes to an existing geometry resource", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				assertTrue(f.error(path, 400, Request::rtPost) == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("SessionRequired", "Require an authorized request for triangle data", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				assertTrue(f.error(path, 403, Request::rtGet, false) == LIBMC_ERROR_SESSIONNOTAUTHORIZED);
			});
			registerTest("ResponseLifetime", "Keep serialized bytes accessible after mesh removal", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				auto result = f.get(path);
				f.system()->getMeshHandlerInstance()->unloadMeshEntity(id);
				auto values = floats(result);
				assertTrue(values.size() == 18 && values.front() == -2 && values.back() == 0);
			});
			registerTest("PanelOrder", "Serialize both triangles in face and vertex order", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				assertTrue(floats(f.get(path)) == Floats({-2,0,0, 2,0,0, 2,3,0, -2,0,0, 2,3,0, -2,3,0}));
			});
			registerTest("MissingMesh", "Report a missing mesh as a missing resource", mandatory, [this]() {
				CVisualFixture f;
				assertTrue(f.error("meshgeometry/" + Utils::createUUID(), 404) == LIBMC_ERROR_URLNOTFOUND);
			});
			registerTest("ExtraPath", "Reject additional path segments after the mesh ID", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				assertTrue(f.error(path + "/extra") == LIBMC_ERROR_INVALIDPARAM);
			});
		}
	};

	class CMeshEdgesAPITests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "MeshEdgesAPI"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ExactSize", "Exclude the flat seam from the allocated byte count", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshedges/" + id;
				assertTrue(f.get(path)->getStreamSize() == 4 * 6 * sizeof(float));
			});
			registerTest("SingleTriangle", "Keep all three exposed edges of a single triangle", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.mesh({{{-2,0,0}}, {{2,0,0}}, {{2,3,0}}}, {{{0,1,2}}});
				assertTrue(segments(f.get("meshedges/" + id)) == Segments({segment(a,b), segment(b,c), segment(a,c)}));
			});
			registerTest("FlatSeam", "Do not serialize a coplanar internal diagonal", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshedges/" + id;
				assertTrue(segments(f.get(path)).count(segment(a,c)) == 0);
			});
			registerTest("SharpFold", "Include a shared edge when the angle exceeds the display threshold", mandatory, [this]() {
				CVisualFixture f;
				auto data = segments(f.get("meshedges/" + f.folded(2)));
				assertTrue(data.size() == 5 && data.count(segment(a,b)) == 1);
			});
			registerTest("ShallowFold", "Exclude a crease below 45 degrees without padding", mandatory, [this]() {
				CVisualFixture f;
				auto data = segments(f.get("meshedges/" + f.folded(0.5f)));
				assertTrue(data.size() == 4 && !data.count(segment(a,b)));
			});
			registerTest("Threshold", "Keep the visibility threshold strictly above 45 degrees", mandatory, [this]() {
				CVisualFixture f;
				auto data = segments(f.get("meshedges/" + f.folded(1)));
				assertTrue(data.size() == 4 && !data.count(segment(a,b)));
			});
			registerTest("VerticalEdges", "Preserve Z on an edge normal to the XY plane", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.solid();
				auto data = segments(f.get("meshedges/" + id));
				assertTrue(data.count(segment({0,0,0}, {0,0,4})) == 1);
			});
			registerTest("EmptyEdges", "Represent an empty mesh with zero edge floats", mandatory, [this]() {
				CVisualFixture f;
				assertTrue(floats(f.get("meshedges/" + f.mesh({}, {}))).empty());
			});
			registerTest("Reload", "Read the same edge geometry after a repeated request", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshedges/" + id;
				assertTrue(bytes(f.get(path)) == bytes(f.get("meshedges/" + upperID(id))));
			});
			registerTest("Missing", "Return a missing resource for an unregistered edge UUID", mandatory, [this]() {
				CVisualFixture f;
				assertTrue(f.error("meshedges/" + Utils::createUUID(), 404) == LIBMC_ERROR_URLNOTFOUND);
			});
			registerTest("AfterUnload", "Preserve an old edge snapshot and reject a new request after unload", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshedges/" + id;
				auto old = f.get(path);
				f.system()->getMeshHandlerInstance()->unloadMeshEntity(id);
				assertTrue(segments(old).size() == 4 && f.error(path, 404) == LIBMC_ERROR_URLNOTFOUND);
			});
			registerTest("NoID", "Reject a missing edge resource identifier", mandatory, [this]() {
				CVisualFixture f;
				assertTrue(f.error("meshedges") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("NoSuffix", "Reject unsupported edge export paths", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshedges/" + id;
				assertTrue(f.error(path + "/csv") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("WrongMethod", "Reject non-GET requests for edge data", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshedges/" + id;
				assertTrue(f.error(path, 400, Request::rtPut) == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("SessionRequired", "Require a valid user session for mesh edges", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshedges/" + id;
				assertTrue(f.error(path, 403, Request::rtGet, false) == LIBMC_ERROR_SESSIONNOTAUTHORIZED);
			});
			registerTest("PanelBoundary", "Return four open boundary edges without a flat diagonal or padding", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshedges/" + id;
				assertTrue(segments(f.get(path)) == Segments({segment(a,b), segment(b,c), segment(c,d), segment(d,a)}));
			});
			registerTest("SolidEdges", "Report six sharp edges for a tetrahedron", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.solid();
				assertTrue(segments(f.get("meshedges/" + id)).size() == 6);
			});
		}
	};

	class CPointCloudAPITests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "PointCloudAPI"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("FloatPairCount", "Publish exactly two binary floats per SDK point", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				auto result = f.get(path);
				assertTrue(result->getContentType() == "application/binary" && result->getContentDispositionName().empty());
				assertTrue(result->getStreamSize() == plot->GetPointCount() * 2 * sizeof(float));
			});
			registerTest("TransformedAxes", "Apply scales and offsets once before binary serialization", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot(false, true);
				assertTrue(floats(f.get("pointcloud/" + plot->GetUUID())) == Floats({-2,0.5f, 5,3, -7,-1.5f}));
			});
			registerTest("CSVMetadata", "Use a normalized download filename for mixed-case requests", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				auto result = f.get("pointcloud/" + upperID(id) + "/CsV");
				assertTrue(result->getContentType() == "text/csv" && result->getContentDispositionName() == "pointcloud_" + id + ".csv");
			});
			registerTest("NoChannelCSV", "Omit channel columns when the source has none", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot(false);
				assertTrue(textBody(f.get("pointcloud/" + plot->GetUUID() + "/csv")) == "x,y\n1.5,3\n-2,8\n4,-1\n");
			});
			registerTest("SparseCSV", "Preserve row alignment when a column has fewer values than the cloud", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				auto stored = f.system()->getToolpathHandlerInstance()->restoreScatterplot(id, true);
				stored->getChannelEntries().clear();
				stored->getChannelEntries()["aux"]["v"] = {12};
				assertTrue(textBody(f.get(path + "/csv")) == "x,y,aux_v\n1.5,3,12\n-2,8,\n4,-1,\n");
			});
			registerTest("QuotedCSV", "Escape commas and quotes in a CSV column heading", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				auto stored = f.system()->getToolpathHandlerInstance()->restoreScatterplot(id, true);
				stored->getChannelEntries()["aux"]["v,\"x\""] = {1,2,3};
				assertTrue(textBody(f.get(path + "/csv")).find("\"aux_v,\"\"x\"\"\"") != std::string::npos);
			});
			registerTest("ParquetMetadata", "Set the Parquet media type and download name", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				auto result = f.get(path + "/PARQUET");
				assertTrue(result->getContentType() == "application/vnd.apache.parquet");
				assertTrue(result->getContentDispositionName() == "pointcloud_" + id + ".parquet");
			});
			registerTest("ParquetPayload", "Check Parquet framing, channel schema and plot identity", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				auto data = textBody(f.get(path + "/parquet"));
				assertTrue(data.size() > 12 && data.substr(0, 4) == "PAR1" && data.substr(data.size() - 4) == "PAR1");
				assertTrue(data.find("signal_x") != std::string::npos && data.find("extra_y") != std::string::npos);
				assertTrue(data.find("amcf.scatterplot.uuid") != std::string::npos && data.find(id) != std::string::npos);
			});
			registerTest("ReleasedBinary", "Reflect the cleared SDK plot with an empty binary payload", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				plot->Release();
				assertTrue(floats(f.get(path)).empty());
			});
			registerTest("ReleasedCSV", "Keep only coordinate headings after releasing point data", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				plot->Release();
				assertTrue(textBody(f.get(path + "/csv")) == "x,y\n");
			});
			registerTest("MissingPlot", "Return 404 for an unknown plot in all supported formats", mandatory, [this]() {
				CVisualFixture f;
				auto path = "pointcloud/" + Utils::createUUID();
				for (auto suffix : {"", "/csv", "/parquet"})
					assertTrue(f.error(path + suffix, 404) == LIBMC_ERROR_URLNOTFOUND);
			});
			registerTest("UnknownExport", "Reject an unsupported point export type", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				assertTrue(f.error(path + "/xlsx") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("MalformedExport", "Reject empty and nested export segments", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				assertTrue(f.error(path + "/") == LIBMC_ERROR_INVALIDPARAM);
				assertTrue(f.error(path + "/csv/extra") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("MissingSeparator", "Require a slash between the UUID and the export format", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				assertTrue(f.error(path + "csv") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("WrongMethod", "Reject non-GET exports", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				assertTrue(f.error(path + "/csv", 400, Request::rtPost) == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("SessionRequired", "Authorize raw and exported plots consistently", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				for (auto suffix : {"", "/csv", "/parquet"})
					assertTrue(f.error(path + suffix, 403, Request::rtGet, false) == LIBMC_ERROR_SESSIONNOTAUTHORIZED);
			});
			registerTest("Snapshot", "Keep a completed response independent of a later release", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				auto first = f.get(path);
				plot->Release();
				assertTrue(floats(first) == Floats({1.5f,3, -2,8, 4,-1}));
			});
			registerTest("Coordinates", "Return ordered pairs of single precision coordinates", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				assertTrue(floats(f.get(path)) == Floats({1.5f,3, -2,8, 4,-1}));
			});
			registerTest("ChannelCSV", "Export all named columns with their scaled values", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				assertTrue(textBody(f.get(path + "/csv")) == "x,y,extra_y,signal_x,signal_y\n1.5,3,3,1,7\n-2,8,8,8,17\n4,-1,-1,-4,-1\n");
			});
		}
	};

	class CPointChannelAPITests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "PointChannelAPI"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("InfiniteColumn", "Omit an infinite value without shifting indices or losing the other column", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				auto stored = f.system()->getToolpathHandlerInstance()->restoreScatterplot(id, true);
				stored->getChannelEntries()["signal"]["y"].back() = -std::numeric_limits<double>::infinity();
				auto doc = f.request(Request::rtGet, "api/" + path + "signal");
				assertTrue(column(doc, "x") == std::vector<double>({1,8,-4}) && !doc.HasMember("y"));
			});
			registerTest("ReservedKeys", "Protect protocol metadata from colliding column names", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				auto stored = f.system()->getToolpathHandlerInstance()->restoreScatterplot(id, true);
				for (auto key : {"version", "protocol"})
					stored->getChannelEntries()["signal"][key] = {1,2,3};
				auto doc = f.request(Request::rtGet, "api/" + path + "signal");
				assertTrue(doc.MemberCount() == 4 && textField(doc, "version") == "2.0.0");
				assertTrue(textField(doc, "protocol") == "com.autodesk.machinecontrol.status");
			});
			registerTest("JSONHeader", "Return the status protocol and version in JSON", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				auto doc = f.request(Request::rtGet, "api/" + path + "signal");
				assertTrue(f.get(path + "signal")->getContentType() == "application/json");
				assertTrue(textField(doc, "protocol") == "com.autodesk.machinecontrol.status" && textField(doc, "version") == "2.0.0");
			});
			registerTest("ChannelIsolation", "Select only the requested channel and its columns", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				auto doc = f.request(Request::rtGet, "api/" + path + "extra");
				assertTrue(!doc.HasMember("x") && column(doc, "y") == std::vector<double>({3,8,-1}));
			});
			registerTest("ColumnLengths", "Align each channel column with the SDK point count", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				auto doc = f.request(Request::rtGet, "api/" + path + "signal");
				assertTrue(column(doc, "x").size() == plot->GetPointCount() && column(doc, "y").size() == plot->GetPointCount());
			});
			registerTest("ExactChannelName", "Keep channel names case sensitive", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				auto doc = f.request(Request::rtGet, "api/" + path + "SIGNAL");
				assertTrue(doc.MemberCount() == 2 && !doc.HasMember("x"));
			});
			registerTest("UnknownChannel", "Return protocol metadata only when a plot lacks the requested channel", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				auto doc = f.request(Request::rtGet, "api/" + path + "absent");
				assertTrue(doc.MemberCount() == 2 && doc.HasMember("version") && doc.HasMember("protocol"));
			});
			registerTest("UnknownCloud", "Distinguish a missing plot from an absent column", mandatory, [this]() {
				CVisualFixture f;
				assertTrue(f.error("pointchanneldata/" + Utils::createUUID() + "/signal", 404) == LIBMC_ERROR_URLNOTFOUND);
			});
			registerTest("NoChannel", "Require a channel name after the plot UUID", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				assertTrue(f.error("pointchanneldata/" + id) == LIBMC_ERROR_INVALIDPARAM);
				assertTrue(f.error("pointchanneldata/" + id + "/") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("SingleSegment", "Reject a path suffix hidden inside a channel name", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				assertTrue(f.error(path + "signal/other") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("BadSeparator", "Reject a channel appended without its separator", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				assertTrue(f.error("pointchanneldata/" + id + "_signal") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("UppercaseUUID", "Normalize the plot UUID without changing the channel key", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto doc = f.request(Request::rtGet, "api/pointchanneldata/" + upperID(id) + "/signal");
				assertTrue(column(doc, "y") == std::vector<double>({7,17,-1}));
			});
			registerTest("ReleasedPlot", "Drop stale columns when the SDK releases a scatterplot", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				plot->Release();
				auto doc = f.request(Request::rtGet, "api/" + path + "signal");
				assertTrue(doc.MemberCount() == 2 && !doc.HasMember("x") && !doc.HasMember("y"));
			});
			registerTest("DoublePrecision", "Preserve values that cannot be represented by float32", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				auto stored = f.system()->getToolpathHandlerInstance()->restoreScatterplot(id, true);
				stored->getChannelEntries()["signal"]["z"] = {16777217, -0.125, 0};
				auto doc = f.request(Request::rtGet, "api/" + path + "signal");
				assertTrue(column(doc, "z") == std::vector<double>({16777217, -0.125, 0}));
			});
			registerTest("NonFinite", "Keep valid columns readable if one series contains non-finite values", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				auto stored = f.system()->getToolpathHandlerInstance()->restoreScatterplot(id, true);
				stored->getChannelEntries()["signal"]["x"] = {1, std::numeric_limits<double>::quiet_NaN(), 2};
				auto doc = f.request(Request::rtGet, "api/" + path + "signal");
				assertTrue(column(doc, "y") == std::vector<double>({7,17,-1}) && !doc.HasMember("x"));
			});
			registerTest("NoWrite", "Reject attempts to post point channel data", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				assertTrue(f.error(path + "signal", 400, Request::rtPost) == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("SessionRequired", "Require a session before returning a channel", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				assertTrue(f.error(path + "signal", 403, Request::rtGet, false) == LIBMC_ERROR_SESSIONNOTAUTHORIZED);
			});
			registerTest("ChannelValues", "Serialize both transformed columns in point order", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				auto doc = f.request(Request::rtGet, "api/" + path + "signal");
				assertTrue(column(doc, "x") == std::vector<double>({1,8,-4}));
				assertTrue(column(doc, "y") == std::vector<double>({7,17,-1}));
			});
		}
	};

	class CImageAPITests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ImageAPI"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("PNGType", "Preserve the PNG media type without an attachment filename", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image();
				auto path = "image/" + id;
				auto result = f.get(path);
				assertTrue(result->getContentType() == "image/png" && result->getContentDispositionName().empty());
			});
			registerTest("StoredJPEG", "Deliver exactly the JPEG bytes produced by the SDK", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image(true);
				auto path = "image/" + id;
				auto result = f.get(path);
				Bytes expected;
				f.storage->RetrieveStream(id)->GetContent(expected);
				assertTrue(result->getContentType() == "image/jpeg" && !expected.empty() && bytes(result) == expected);
			});
			registerTest("DecodePNG", "Decode the retrieved PNG and verify pixel dimensions", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image();
				auto path = "image/" + id;
				auto data = bytes(f.get(path));
				auto image = own(LibMCEnv::Impl::CImageData::createFromPNG(data.data(), data.size(), 96, 96, rgb));
				uint32_t width = 0, height = 0;
				image->GetSizeInPixels(width, height);
				assertTrue(width == 3 && height == 2);
			});
			registerTest("DecodeJPEG", "Decode the returned JPEG as a three-channel image", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image(true);
				auto path = "image/" + id;
				auto data = bytes(f.get(path));
				auto image = own(LibMCEnv::Impl::CImageData::createFromJPEG(data.data(), data.size(), 96, 96, rgb));
				uint32_t width = 0, height = 0;
				image->GetSizeInPixels(width, height);
				assertTrue(width == 3 && height == 2);
			});
			registerTest("PublicRead", "Render images without an authorized user session", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image();
				auto path = "image/" + id;
				assertTrue(bytes(f.get(path, false)) == bytes(f.get(path)));
			});
			registerTest("PublicPolicy", "Do not create a session to serve an image", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image();
				auto path = "image/" + id;
				bool required = true, create = true;
				f.api()->checkAuthorizationMode("/api/" + path, Request::rtGet, required, create);
				assertTrue(!required && !create);
			});
			registerTest("NormalizedID", "Resolve uppercase stored image identifiers", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image(true);
				auto path = "image/" + id;
				assertTrue(bytes(f.get("image/" + upperID(id))) == bytes(f.get(path)));
			});
			registerTest("InvalidStreamType", "Do not serve arbitrary stored streams through the image route", mandatory, [this]() {
				CVisualFixture f;
				auto writer = own(f.state.CreateTemporaryStream("test.bin", "application/octet-stream"));
				writer->WriteData(3, reinterpret_cast<const uint8_t*>("abc"));
				writer->Finish();
				assertTrue(f.error("image/" + writer->GetUUID(), 404) == LIBMC_ERROR_URLNOTFOUND);
			});
			registerTest("IncompleteImage", "Do not serve data before a partial upload is validated", mandatory, [this]() {
				CVisualFixture f;
				auto id = Utils::createUUID();
				f.storage->BeginPartialStream(id, "image.png", "image/png", 512, f.user->getUUID(), 1700000000000000ULL);
				assertTrue(f.error("image/" + id, 404) == LIBMC_ERROR_URLNOTFOUND);
			});
			registerTest("DeletedImage", "Invalidate future reads without changing the last response", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image();
				auto path = "image/" + id;
				auto result = f.get(path);
				auto original = bytes(result);
				f.storage->DeleteStream(id);
				assertTrue(!original.empty() && bytes(result) == original && f.error(path, 404) == LIBMC_ERROR_URLNOTFOUND);
			});
			registerTest("MissingID", "Reject an empty image resource path", mandatory, [this]() {
				CVisualFixture f;
				assertTrue(f.error("image/") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("MalformedID", "Reject invalid characters in a full length image identifier", mandatory, [this]() {
				CVisualFixture f;
				assertTrue(f.error("image/" + std::string(36, 'z')) == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("ExtraPath", "Reject an image UUID with a trailing path segment", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image();
				auto path = "image/" + id;
				assertTrue(f.error(path + "/other.png") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("GetOnly", "Reject writes to the public image endpoint", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image();
				auto path = "image/" + id;
				assertTrue(f.error(path, 400, Request::rtPost, false) == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("IndependentStreams", "Keep PNG and JPEG data and content types separate", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image();
				auto path = "image/" + id;
				auto jpeg = f.get("image/" + f.image(true));
				auto png = f.get(path);
				assertTrue(bytes(jpeg) != bytes(png) && jpeg->getContentType() == "image/jpeg" && png->getContentType() == "image/png");
			});
			registerTest("StoredPNG", "Serve a PNG from the SDK stream registry byte for byte", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image();
				auto path = "image/" + id;
				Bytes expected;
				f.storage->RetrieveStream(id)->GetContent(expected);
				assertTrue(!expected.empty() && bytes(f.get(path)) == expected);
			});
			registerTest("UnknownImage", "Return a missing resource response for an unknown image", mandatory, [this]() {
				CVisualFixture f;
				assertTrue(f.error("image/" + Utils::createUUID(), 404) == LIBMC_ERROR_URLNOTFOUND);
			});
		}
	};

	class CDataSeriesAPITests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "DataSeriesAPI"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("EmptySeries", "Return an empty binary payload before the first sample", mandatory, [this]() {
				CVisualFixture f;
				auto series = own(f.state.CreateDataSeries("temperature"));
				auto result = f.get("dataseries/" + series->GetUUID());
				assertTrue(floats(result).empty() && result->getStreamData() == nullptr);
			});
			registerTest("ResponseSize", "Use two single precision values per time sample without a header", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				auto result = f.get(path);
				assertTrue(result->getStreamSize() == 24 && result->getContentType() == "application/binary");
				assertTrue(result->getContentDispositionName().empty());
			});
			registerTest("ZeroTime", "Keep a sample at the time origin", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				LibMCEnv::sTimeStreamEntry value{0, -0.5};
				series->SetAllEntries(1, &value);
				assertTrue(floats(f.get(path)) == Floats({0,-0.5f}));
			});
			registerTest("MicrosecondPrecision", "Convert a single microsecond to fractional seconds", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				LibMCEnv::sTimeStreamEntry value{1, 0.125};
				series->SetAllEntries(1, &value);
				assertTrue(floats(f.get(path)) == Floats({1.0e-6f,0.125f}));
			});
			registerTest("LongSession", "Preserve timestamps beyond the 32-bit microsecond range", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				LibMCEnv::sTimeStreamEntry value{5000000000ULL, 2.5};
				series->SetAllEntries(1, &value);
				assertTrue(floats(f.get(path)) == Floats({5000,2.5f}));
			});
			registerTest("ManySamples", "Return every pair across a large response boundary", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				std::vector<LibMCEnv::sTimeStreamEntry> values(4097);
				for (size_t i = 0; i < values.size(); ++i)
					values[i] = {i * 1000000ULL, -static_cast<double>(i)};
				series->SetAllEntries(values.size(), values.data());
				auto data = floats(f.get(path));
				assertTrue(data.size() == values.size() * 2);
				for (size_t i = 0; i < values.size(); ++i)
					assertTrue(data[2*i] == static_cast<float>(i) && data[2*i+1] == -static_cast<float>(i));
			});
			registerTest("Replace", "Replace a series with a shorter payload without trailing values", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				auto first = f.get(path);
				LibMCEnv::sTimeStreamEntry sample{2000000, 7};
				series->SetAllEntries(1, &sample);
				assertTrue(floats(f.get(path)) == Floats({2,7}) && floats(first).size() == 6);
			});
			registerTest("Clear", "Return no stale samples after clearing a data series", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				series->Clear();
				assertTrue(floats(f.get(path)).empty());
			});
			registerTest("RejectedUpdate", "Preserve all published bytes when timestamps fail validation", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				auto first = bytes(f.get(path));
				LibMCEnv::sTimeStreamEntry bad[] = {{20,1}, {19,2}};
				expectSDKError(LIBMCENV_ERROR_DATASERIESTIMESTAMPSNOTINCREMENTING, [&]() { series->SetAllEntries(2, bad); });
				assertTrue(bytes(f.get(path)) == first);
			});
			registerTest("Isolation", "Keep a second series independent of mutations to the first", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				auto second = own(f.state.CreateDataSeries("power"));
				auto other = "dataseries/" + second->GetUUID();
				assertTrue(floats(f.get(other)).empty() && floats(f.get(path)).size() == 6);
			});
			registerTest("Release", "Stop serving a released series while preserving prior snapshots", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				auto first = f.get(path);
				f.state.ReleaseDataSeries(id);
				assertTrue(f.error(path, 404) == LIBMC_ERROR_URLNOTFOUND && floats(first).size() == 6);
			});
			registerTest("Missing", "Distinguish a missing series from an existing empty series", mandatory, [this]() {
				CVisualFixture f;
				assertTrue(f.error("dataseries/" + Utils::createUUID(), 404) == LIBMC_ERROR_URLNOTFOUND);
			});
			registerTest("NormalizedID", "Normalize uppercase series IDs", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				assertTrue(bytes(f.get(path)) == bytes(f.get("dataseries/" + upperID(id))));
			});
			registerTest("UnsupportedSuffix", "Reject additional path components for a binary time series", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				assertTrue(f.error(path + "/csv") == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("ShortID", "Reject a truncated data series UUID", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				assertTrue(f.error(path.substr(0, path.size() - 1)) == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("WrongMethod", "Reject non-GET operations on a data series", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				assertTrue(f.error(path, 400, Request::rtPost) == LIBMC_ERROR_INVALIDPARAM);
			});
			registerTest("SessionRequired", "Authorize requests before returning chart data", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				assertTrue(f.error(path, 403, Request::rtGet, false) == LIBMC_ERROR_SESSIONNOTAUTHORIZED);
			});
			registerTest("SampleOrder", "Interleave seconds and signed sample values in chronological order", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				assertTrue(floats(f.get(path)) == Floats({0.125f,1.5f, 1.5f,-2, 3,0}));
			});
		}
	};

	class CVisualizationIntegrationTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "VisualizationIntegration"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ImageThroughContext", "Read a public image through the LibMC request interface in two calls", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.image();
				auto path = "image/" + id;
				auto request = own(f.context.CreateAPIRequestHandler("/api/" + path, "GET", ""));
				uint32_t status = 0;
				std::string type;
				request->Handle(0, nullptr, type, status);
				uint64_t needed = 0;
				request->GetResultData(0, &needed, nullptr);
				Bytes data(needed);
				request->GetResultData(data.size(), nullptr, data.data());
				assertTrue(status == 200 && type == "image/png" && data == bytes(f.get(path)));
			});
			registerTest("ProtectedRoutes", "Require context authorization for every protected visualization endpoint", mandatory, [this]() {
				CVisualFixture f;
				for (const std::string route : {"meshgeometry", "meshedges", "dataseries", "pointcloud", "pointchanneldata"}) {
					auto path = "/api/" + route + "/" + Utils::createUUID();
					expectError(LIBMC_ERROR_INVALIDAUTHORIZATION, [&]() { own(f.context.CreateAPIRequestHandler(path, "GET", "")); });
				}
			});
			registerTest("SDKMeshResponse", "Read serialized triangles through the LibMC buffer API", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				auto request = f.open(path);
				uint32_t status = 0;
				std::string type;
				request->Handle(0, nullptr, type, status);
				uint64_t needed = 0;
				request->GetResultData(0, &needed, nullptr);
				Bytes data(needed);
				request->GetResultData(data.size(), nullptr, data.data());
				assertTrue(status == 200 && type == "application/binary" && data == bytes(f.get(path)));
			});
			registerTest("ShortBuffer", "Report required edge bytes and leave a short destination unchanged", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshedges/" + id;
				auto request = f.open(path);
				uint32_t status = 0;
				std::string type;
				request->Handle(0, nullptr, type, status);
				uint64_t needed = 0;
				Bytes data(3, 42);
				expectError(LIBMC_ERROR_BUFFERTOOSMALL, [&]() { request->GetResultData(data.size(), &needed, data.data()); });
				assertTrue(needed == 96 && data == Bytes(3, 42));
				data.resize(needed);
				request->GetResultData(data.size(), nullptr, data.data());
				assertTrue(data == bytes(f.get(path)));
			});
			registerTest("ChartSnapshot", "A completed chart request survives clearing the source series", mandatory, [this]() {
				CVisualFixture f;
				auto series = f.series();
				auto id = series->GetUUID();
				auto path = "dataseries/" + id;
				auto request = f.open(path);
				auto expected = bytes(f.get(path));
				uint32_t status = 0;
				std::string type;
				request->Handle(0, nullptr, type, status);
				series->Clear();
				Bytes data(expected.size());
				request->GetResultData(data.size(), nullptr, data.data());
				assertTrue(data == expected && floats(f.get(path)).empty());
			});
			registerTest("CSVDownload", "Propagate CSV download metadata through the request wrapper", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				auto request = f.open(path + "/csv");
				uint32_t status = 0;
				std::string type;
				request->Handle(0, nullptr, type, status);
				uint64_t needed = 0;
				request->GetResultData(0, &needed, nullptr);
				Bytes data(needed);
				request->GetResultData(data.size(), nullptr, data.data());
				assertTrue(status == 200 && type == "text/csv" && data == bytes(f.get(path + "/csv")));
				assertTrue(request->GetContentDispositionName() == "pointcloud_" + id + ".csv");
			});
			registerTest("ParquetDownload", "Read the full Parquet response through the LibMC request interface", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				auto request = f.open(path + "/parquet");
				uint32_t status = 0;
				std::string type;
				request->Handle(0, nullptr, type, status);
				uint64_t needed = 0;
				request->GetResultData(0, &needed, nullptr);
				Bytes data(needed);
				request->GetResultData(data.size(), nullptr, data.data());
				assertTrue(status == 200 && type == "application/vnd.apache.parquet");
				assertTrue(request->GetContentDispositionName() == "pointcloud_" + id + ".parquet");
				assertTrue(data.size() > 12 && std::string(data.end() - 4, data.end()) == "PAR1");
			});
			registerTest("PointAlignment", "Keep channel samples aligned to the corresponding binary point", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointchanneldata/" + id + "/";
				auto doc = f.request(Request::rtGet, "api/" + path + "signal");
				auto points = floats(f.get("pointcloud/" + id));
				auto x = column(doc, "x");
				auto y = column(doc, "y");
				assertTrue(points.size() == 2 * x.size() && y.size() == x.size() && !x.empty());
				for (size_t i = 0; i < x.size(); ++i)
					assertTrue(x[i] == -2 * points[i*2] + 4 && y[i] == 2 * points[i*2+1] + 1);
			});
			registerTest("ResourceIsolation", "Reject IDs used with an unrelated resource type", mandatory, [this]() {
				CVisualFixture f;
				auto id = f.panel();
				auto path = "meshgeometry/" + id;
				assertTrue(f.error("dataseries/" + id, 404) == LIBMC_ERROR_URLNOTFOUND);
				assertTrue(f.error("pointcloud/" + id, 404) == LIBMC_ERROR_URLNOTFOUND);
				assertTrue(f.error("image/" + id, 404) == LIBMC_ERROR_URLNOTFOUND);
				assertTrue(floats(f.get(path)).size() == 18);
			});
			registerTest("ExportIsolation", "Exporting a plot leaves the binary representation unchanged", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				auto before = bytes(f.get(path));
				f.get(path + "/parquet");
				f.get(path + "/csv");
				assertTrue(bytes(f.get(path)) == before);
			});
			registerTest("RequestLifecycle", "Enforce request ordering and preserve a completed response", mandatory, [this]() {
				CVisualFixture f;
				auto plot = f.plot();
				auto id = plot->GetUUID();
				auto path = "pointcloud/" + id;
				auto request = f.open(path);
				expectError(LIBMC_ERROR_APIREQUESTNOTHANDLED, [&]() { request->GetContentDispositionName(); });
				uint32_t status = 0;
				std::string type;
				request->Handle(0, nullptr, type, status);
				expectError(LIBMC_ERROR_APIREQUESTALREADYHANDLED, [&]() { request->Handle(0, nullptr, type, status); });
				assertTrue(status == 200 && request->GetContentDispositionName().empty());
			});
			registerTest("NoRequestBody", "Visualization reads require neither a form nor a body", mandatory, [this]() {
				CVisualFixture f;
				for (const std::string route : {"meshgeometry", "meshedges", "image", "dataseries", "pointcloud", "pointchanneldata"}) {
					auto request = f.open(route + "/" + Utils::createUUID());
					uint32_t count = 1;
					assertTrue(!request->ExpectsRawBody() && !request->ExpectsFormData(count) && count == 0);
				}
			});
			registerTest("MissingSystemState", "Reject null system state before looking up the client hash", mandatory, [this]() {
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { AMC::CAPIHandler_MeshGeometry(nullptr); });
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { AMC::CAPIHandler_MeshEdges(nullptr); });
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { AMC::CAPIHandler_PointCloud(nullptr); });
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { AMC::CAPIHandler_PointChannelData(nullptr); });
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { AMC::CAPIHandler_Image(nullptr); });
				expectError(LIBMC_ERROR_INVALIDPARAM, [&]() { AMC::CAPIHandler_DataSeries(nullptr); });
			});
			registerTest("PackageResource", "Match core resource bytes and declared media type", mandatory, [this]() {
				CVisualFixture f;
				auto assets = f.system()->uiHandler()->getCoreResourcePackage();
				auto entry = assets->getEntry(0);
				Bytes expected;
				assets->readEntry(entry->getName(), expected);
				auto result = f.get("image/" + entry->getUUID(), false);
				assertTrue(!expected.empty() && bytes(result) == expected && result->getContentType() == entry->getContentType());
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerVisualizationTests()
{
	registerTestGroup(std::make_shared<CMeshGeometryAPITests>());
	registerTestGroup(std::make_shared<CMeshEdgesAPITests>());
	registerTestGroup(std::make_shared<CPointCloudAPITests>());
	registerTestGroup(std::make_shared<CPointChannelAPITests>());
	registerTestGroup(std::make_shared<CImageAPITests>());
	registerTestGroup(std::make_shared<CDataSeriesAPITests>());
	registerTestGroup(std::make_shared<CVisualizationIntegrationTests>());
}
