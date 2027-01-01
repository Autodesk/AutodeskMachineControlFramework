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
#include "amc_meshentity.hpp"
#include "amc_meshhandler.hpp"
#include "amc_meshutils.hpp"
#include "libmcenv_meshobject.hpp"
#include "libmcenv_modeldatacomponentinstance.hpp"
#include "libmcenv_boundingbox3d.hpp"

namespace AMCUnitTest {
	namespace {
		enum class Shape { Tetrahedron, Cube, OpenCube, FlippedFace, Disconnected, NonManifold };

		struct CGeometry : CConfiguredAPI {
			Lib3MF::PWrapper wrapper = system()->toolpathHandler()->getLib3MFWrapper();
			Lib3MF::PModel model3MF = wrapper->CreateModel();
			AMC::PMeshHandler meshes = system()->getMeshHandlerInstance();
			Lib3MF::PMeshObject source = model3MF->AddMeshObject();
			AMC::PMeshEntity entity = std::make_shared<AMC::CMeshEntity>(Utils::createUUID(), "sample");
			LibMCEnv::Impl::CMeshObject mesh{meshes, entity};

			explicit CGeometry(Shape shape = Shape::Tetrahedron)
			{
				std::vector<Lib3MF::sPosition> vertices = { {{0,0,0}}, {{2,0,0}}, {{0,3,0}}, {{0,0,4}} };
				std::vector<Lib3MF::sTriangle> faces = { {{0,2,1}}, {{0,1,3}}, {{0,3,2}}, {{1,2,3}} };
				if (shape == Shape::Cube || shape == Shape::OpenCube) {
					vertices = { {{0,0,0}}, {{1,0,0}}, {{1,1,0}}, {{0,1,0}}, {{0,0,1}}, {{1,0,1}}, {{1,1,1}}, {{0,1,1}} };
					faces = { {{0,2,1}}, {{0,3,2}}, {{0,1,5}}, {{0,5,4}}, {{1,2,6}}, {{1,6,5}},
						{{2,3,7}}, {{2,7,6}}, {{3,0,4}}, {{3,4,7}}, {{4,5,6}}, {{4,6,7}} };
					if (shape == Shape::OpenCube)
						faces.resize(10);
				}
				if (shape == Shape::FlippedFace)
					faces[0] = {{0,1,2}};
				if (shape == Shape::NonManifold) {
					vertices.push_back({{0,-1,0}});
					faces.push_back({{0,1,4}});
				}
				if (shape == Shape::Disconnected) {
					for (auto vertex : std::vector<Lib3MF::sPosition>(vertices)) {
						vertex.m_Coordinates[0] += 10;
						vertices.push_back(vertex);
					}
					for (auto face : std::vector<Lib3MF::sTriangle>(faces)) {
						for (auto& index : face.m_Indices)
							index += 4;
						faces.push_back(face);
					}
				}
				source->SetName("sample");
				source->SetGeometry(vertices, faces);
				entity->loadFrom3MF(source.get());
			}

			Lib3MF::sTransform shift(float x = 0, float y = 0, float z = 0)
			{
				auto transform = wrapper->GetIdentityTransform();
				transform.m_Fields[3][0] = x;
				transform.m_Fields[3][1] = y;
				transform.m_Fields[3][2] = z;
				return transform;
			}

			std::unique_ptr<LibMCEnv::Impl::CModelDataComponentInstance> root()
			{
				return std::make_unique<LibMCEnv::Impl::CModelDataComponentInstance>(model3MF, meshes);
			}

			std::unique_ptr<LibMCEnv::Impl::IModelDataMeshInstance> solid()
			{
				model3MF->AddBuildItem(source.get(), shift(2, -3, 5));
				return own(root()->GetSolidMesh(0));
			}

			void assembly(const Lib3MF::sTransform& placement)
			{
				auto inner = model3MF->AddComponentsObject();
				inner->SetName("holder");
				inner->AddComponent(source.get(), shift(1, 0, 0));
				auto outer = model3MF->AddComponentsObject();
				outer->SetName("assembly");
				outer->AddComponent(inner.get(), shift(2, 3, 0));
				model3MF->AddBuildItem(outer.get(), placement);
			}
		};

		bool nearPoint(const LibMCEnv::sFloatPosition3D& point, double x, double y, double z)
		{
			return std::abs(point.m_Coordinates[0] - x) < 1e-6 && std::abs(point.m_Coordinates[1] - y) < 1e-6 &&
				std::abs(point.m_Coordinates[2] - z) < 1e-6;
		}
	}

	class CMeshGeometryTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "MeshGeometry"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("ReloadMesh", "Replace topology when reloading a mesh entity", mandatory, [this]() {
				CGeometry f;
				f.entity->loadFrom3MF(f.source.get());
				assertTrue(f.entity->getEdgeCount() == 6 && f.mesh.IsWatertight());
			});
			registerTest("ReloadTriangleSet", "Replace closed topology with the three boundary edges of one triangle", mandatory, [this]() {
				CGeometry f;
				f.source->AddTriangleSet("base", "Base")->AddTriangle(0);
				f.entity->loadTriangleSetFrom3MF(f.source.get(), "base");
				assertTrue(f.entity->getEdgeCount() == 3 && !f.mesh.IsWatertight());
				for (size_t id = 1; id <= 3; ++id) {
					auto& edge = f.entity->getEdge(id);
					assertTrue(edge.m_nValence == 1 && edge.m_nAngleInDegrees == 0);
				}
			});
			registerTest("Tetrahedron", "A closed tetrahedron has six edges and consistent winding", mandatory, [this]() {
				CGeometry f;
				assertTrue(f.mesh.GetVertexCount() == 4 && f.mesh.GetTriangleCount() == 4 && f.entity->getEdgeCount() == 6);
				assertTrue(f.mesh.IsManifold() && f.mesh.IsOriented() && f.mesh.IsWatertight());
			});
			registerTest("Cube", "A triangulated cube includes six face diagonals", mandatory, [this]() {
				CGeometry f(Shape::Cube);
				assertTrue(f.mesh.GetVertexCount() == 8 && f.mesh.GetTriangleCount() == 12 && f.entity->getEdgeCount() == 18);
				assertTrue(f.mesh.IsWatertight());
			});
			registerTest("OpenCube", "Removing the top face leaves four boundary edges", mandatory, [this]() {
				CGeometry f(Shape::OpenCube);
				unsigned boundary = 0;
				for (size_t id = 1; id <= f.entity->getEdgeCount(); ++id)
					if (f.entity->getEdge(id).m_nValence == 1)
						++boundary;
				assertTrue(boundary == 4 && !f.mesh.IsManifold() && !f.mesh.IsWatertight() && f.mesh.IsOriented());
			});
			registerTest("FlippedFace", "Reversing one triangle breaks orientation without changing valence", mandatory, [this]() {
				CGeometry f(Shape::FlippedFace);
				assertTrue(f.mesh.IsManifold() && !f.mesh.IsOriented() && !f.mesh.IsWatertight());
			});
			registerTest("NonManifold", "A third triangle sharing an edge breaks manifold topology", mandatory, [this]() {
				CGeometry f(Shape::NonManifold);
				assertTrue(!f.mesh.IsManifold() && !f.mesh.IsOriented() && !f.mesh.IsWatertight());
			});
			registerTest("Disconnected", "Two closed shells remain separate and consistently oriented", mandatory, [this]() {
				CGeometry f(Shape::Disconnected);
				assertTrue(f.mesh.GetVertexCount() == 8 && f.entity->getEdgeCount() == 12 && f.mesh.IsWatertight());
				for (size_t i = 1; i <= 12; ++i) {
					auto& edge = f.entity->getEdge(i);
					assertTrue((edge.m_nNodeIDs[0] <= 4) == (edge.m_nNodeIDs[1] <= 4));
				}
			});
			registerTest("EmptyMesh", "An empty mesh has no surface", mandatory, [this]() {
				auto entity = std::make_shared<AMC::CMeshEntity>(Utils::createUUID(), "empty");
				LibMCEnv::Impl::CMeshObject mesh(std::make_shared<AMC::CMeshHandler>(), entity);
				assertTrue(mesh.GetVertexCount() == 0 && !mesh.IsManifold() && !mesh.IsOriented() && !mesh.IsWatertight());
			});
			registerTest("VertexLookup", "Read one-based vertex IDs and coordinates", mandatory, [this]() {
				CGeometry f;
				double x, y, z;
				assertTrue(f.mesh.VertexExists(4) && f.mesh.GetMaxVertexID() == 4 && f.mesh.GetVertex(4, x, y, z));
				assertTrue(x == 0 && y == 0 && z == 4);
			});
			registerTest("InvalidVertex", "Reject zero and past-end vertex IDs and clear coordinates", mandatory, [this]() {
				CGeometry f;
				for (auto id : {0u, 5u}) {
					double x = 1, y = 2, z = 3;
					assertTrue(!f.mesh.VertexExists(id) && !f.mesh.GetVertex(id, x, y, z));
					assertTrue(x == 0 && y == 0 && z == 0);
				}
			});
			registerTest("TriangleLookup", "Preserve vertex order while converting 3MF indices to SDK IDs", mandatory, [this]() {
				CGeometry f;
				uint32_t a, b, c;
				assertTrue(f.mesh.TriangeExists(1) && f.mesh.GetMaxTriangleID() == 4 && f.mesh.GetTriangle(1, a, b, c));
				assertTrue(a == 1 && b == 3 && c == 2);
			});
			registerTest("InvalidTriangle", "Reject invalid triangle IDs without leaving stale vertex IDs", mandatory, [this]() {
				CGeometry f;
				for (auto id : {0u, 5u}) {
					uint32_t a = 1, b = 2, c = 3;
					assertTrue(!f.mesh.TriangeExists(id) && !f.mesh.GetTriangle(id, a, b, c));
					assertTrue(a == 0 && b == 0 && c == 0);
				}
			});
			registerTest("EdgeNodes", "Every tetrahedron edge joins two different vertices and two faces", mandatory, [this]() {
				CGeometry f;
				for (size_t i = 1; i <= 6; ++i) {
					AMC::sMeshEntityNode a, b;
					f.entity->getEdgeNodes(i, a, b);
					auto& edge = f.entity->getEdge(i);
					assertTrue(a.m_nNodeID < b.m_nNodeID && edge.m_nEdgeID == i);
					assertTrue(edge.m_nValence == 2 && edge.m_nFaceIDs[0] != edge.m_nFaceIDs[1]);
				}
			});
			registerTest("FaceNodes", "Resolve the first face to its three original coordinates", mandatory, [this]() {
				CGeometry f;
				AMC::sMeshEntityNode a, b, c;
				f.entity->getFaceNodes(1, a, b, c);
				assertTrue(a.m_nNodeID == 1 && b.m_fCoordinates[1] == 3 && c.m_fCoordinates[0] == 2);
			});
			registerTest("IndexErrors", "Distinguish invalid core vertex, edge and face references", mandatory, [this]() {
				CGeometry f;
				expectError(LIBMC_ERROR_INVALIDMESHNODEID, [&]() { f.entity->getNode(0); });
				expectError(LIBMC_ERROR_INVALIDMESHEDGEID, [&]() { f.entity->getEdge(7); });
				expectError(LIBMC_ERROR_INVALIDMESHFACEID, [&]() { f.entity->getFace(5); });
			});
			registerTest("RegisterMesh", "Promotion preserves the mesh identity and topology", mandatory, [this]() {
				CGeometry f;
				assertTrue(!f.mesh.IsPersistent() && !f.meshes->hasMeshEntity(f.mesh.GetUUID()));
				auto handle = own(f.mesh.MakePersistent(false));
				assertTrue(f.mesh.IsPersistent() && handle->GetUUID() == f.entity->getUUID() && handle->GetName() == "sample");
				assertTrue(!handle->IsBoundToLoginSession() && handle->GetTriangleCount() == 4);
			});
			registerTest("RepeatPromotion", "Repeated promotion reuses the same entity", mandatory, [this]() {
				CGeometry f;
				auto first = own(f.mesh.MakePersistent(false));
				auto second = own(f.mesh.MakePersistent(false));
				assertTrue(first->GetUUID() == second->GetUUID() && f.meshes->findMeshEntity(first->GetUUID(), true) == f.entity);
			});
			registerTest("Unload", "An unloaded persistent handle fails on subsequent access", mandatory, [this]() {
				CGeometry f;
				auto handle = own(f.mesh.MakePersistent(false));
				f.meshes->unloadMeshEntity(handle->GetUUID());
				expectSDKError(LIBMCENV_ERROR_MESHISNOTREGISTERED, [&]() { handle->GetVertexCount(); });
			});
			registerTest("MissingMesh", "Reject persistent references to unknown IDs", mandatory, [this]() {
				CGeometry f;
				expectSDKError(LIBMCENV_ERROR_MESHISNOTREGISTERED, [&]() { LibMCEnv::Impl::CMeshObject mesh(f.meshes, Utils::createUUID()); });
			});
			registerTest("DuplicateRegistration", "Keep the original entity when registration fails", mandatory, [this]() {
				CGeometry f;
				f.meshes->registerEntity(f.entity);
				expectError(LIBMC_ERROR_MESHENTITYALREADYLOADED, [&]() { f.meshes->registerEntity(f.entity); });
				assertTrue(f.meshes->findMeshEntity(f.mesh.GetUUID(), true) == f.entity);
			});
			registerTest("MemoryAccounting", "Account for mesh storage only while registered", mandatory, [this]() {
				CGeometry f;
				auto before = f.meshes->getMeshEntityMemoryUsageInBytes();
				f.meshes->registerEntity(f.entity);
				assertTrue(f.meshes->getMeshEntityMemoryUsageInBytes() == before + f.entity->getMemoryUsageInBytes());
				f.meshes->unloadAllEntities();
				assertTrue(f.meshes->getMeshEntityMemoryUsageInBytes() == 0);
			});
			registerTest("CopiedMesh", "A copied model mesh outlives its instance without registration", mandatory, [this]() {
				CGeometry f;
				auto copy = own(f.solid()->CreateCopiedMesh());
				assertTrue(copy->GetTriangleCount() == 4 && copy->GetName() == "sample" && !copy->IsPersistent());
			});
			registerTest("MissingTriangleSet", "Reject a missing named face selection", mandatory, [this]() {
				CGeometry f;
				auto solid = f.solid();
				assertFalse(solid->HasTriangleSet("base"));
				expectSDKError(LIBMCENV_ERROR_TRIANGLESETNOTFOUND, [&]() { own(solid->CreateTriangleSetOfMesh("base")); });
			});
			registerTest("TriangleSet", "Extract a selected pair of faces while retaining vertex IDs", mandatory, [this]() {
				CGeometry f;
				auto set = f.source->AddTriangleSet("base", "Base");
				set->AddTriangle(0);
				set->AddTriangle(1);
				auto solid = f.solid();
				assertTrue(solid->HasTriangleSet("base"));
				auto copy = own(solid->CreateTriangleSetOfMesh("base"));
				assertTrue(copy->GetTriangleCount() == 2 && copy->GetVertexCount() == 4 && !copy->IsWatertight());
			});
			registerTest("VertexIDs", "Query and fill the VertexIDs buffer for the cube", mandatory, [this]() {
				CGeometry f(Shape::Cube);
				uint64_t needed = 0;
				f.mesh.GetVertexIDs(0, &needed, nullptr);
				assertTrue(needed == 8);
				std::vector<uint32_t> values(needed);
				f.mesh.GetVertexIDs(values.size(), nullptr, values.data());
				for (size_t i = 0; i < values.size(); ++i)
					assertTrue(values[i] == i + 1);
			});
			registerTest("ShortVertexIDs", "Report the required VertexIDs capacity before rejecting a short buffer", mandatory, [this]() {
				CGeometry f;
				uint64_t needed = 0;
				uint32_t value{};
				expectError(LIBMC_ERROR_BUFFERTOOSMALL, [&]() { f.mesh.GetVertexIDs(1, &needed, &value); });
				assertTrue(needed == 4);
			});
			registerTest("TriangleIDs", "Query and fill the TriangleIDs buffer for the cube", mandatory, [this]() {
				CGeometry f(Shape::Cube);
				uint64_t needed = 0;
				f.mesh.GetTriangleIDs(0, &needed, nullptr);
				assertTrue(needed == 12);
				std::vector<uint32_t> values(needed);
				f.mesh.GetTriangleIDs(values.size(), nullptr, values.data());
				for (size_t i = 0; i < values.size(); ++i)
					assertTrue(values[i] == i + 1);
			});
			registerTest("ShortTriangleIDs", "Report the required TriangleIDs capacity before rejecting a short buffer", mandatory, [this]() {
				CGeometry f;
				uint64_t needed = 0;
				uint32_t value{};
				expectError(LIBMC_ERROR_BUFFERTOOSMALL, [&]() { f.mesh.GetTriangleIDs(1, &needed, &value); });
				assertTrue(needed == 4);
			});
			registerTest("AllVertices", "Query and fill the AllVertices buffer for the cube", mandatory, [this]() {
				CGeometry f(Shape::Cube);
				uint64_t needed = 0;
				f.mesh.GetAllVertices(0, &needed, nullptr);
				assertTrue(needed == 8);
				std::vector<LibMCEnv::sMeshVertex3D> values(needed);
				f.mesh.GetAllVertices(values.size(), nullptr, values.data());
				for (size_t i = 0; i < values.size(); ++i)
					assertTrue(values[i].m_VertexID == i + 1 && values[i].m_Coordinates[2] == (i >= 4 ? 1 : 0));
			});
			registerTest("ShortAllVertices", "Report the required AllVertices capacity before rejecting a short buffer", mandatory, [this]() {
				CGeometry f;
				uint64_t needed = 0;
				LibMCEnv::sMeshVertex3D value{};
				expectError(LIBMC_ERROR_BUFFERTOOSMALL, [&]() { f.mesh.GetAllVertices(1, &needed, &value); });
				assertTrue(needed == 4);
			});
			registerTest("AllTriangles", "Query and fill the AllTriangles buffer for the cube", mandatory, [this]() {
				CGeometry f(Shape::Cube);
				uint64_t needed = 0;
				f.mesh.GetAllTriangles(0, &needed, nullptr);
				assertTrue(needed == 12);
				std::vector<LibMCEnv::sMeshTriangle3D> values(needed);
				f.mesh.GetAllTriangles(values.size(), nullptr, values.data());
				for (size_t i = 0; i < values.size(); ++i)
					assertTrue(values[i].m_TriangleID == i + 1 && values[i].m_Vertices[0] == f.entity->getFace(i + 1).m_nNodeIDs[0]);
			});
			registerTest("ShortAllTriangles", "Report the required AllTriangles capacity before rejecting a short buffer", mandatory, [this]() {
				CGeometry f;
				uint64_t needed = 0;
				LibMCEnv::sMeshTriangle3D value{};
				expectError(LIBMC_ERROR_BUFFERTOOSMALL, [&]() { f.mesh.GetAllTriangles(1, &needed, &value); });
				assertTrue(needed == 4);
			});
		}
	};

	class CModelGeometryTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ModelGeometry"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("SinglePlacement", "Apply the build item translation exactly once", mandatory, [this]() {
				CGeometry f;
				auto solid = f.solid();
				auto absolute = solid->GetAbsoluteTransform();
				assertTrue(absolute.m_Translation[0] == 2 && absolute.m_Translation[1] == -3 && absolute.m_Translation[2] == 5);
			});
			registerTest("NestedPlacement", "Accumulate transforms from the entire component hierarchy", mandatory, [this]() {
				CGeometry f;
				f.assembly(f.shift(10, -5, 2));
				auto outer = own(f.root()->GetSubComponent(0));
				auto inner = own(outer->GetSubComponent(0));
				auto solid = own(inner->GetSolidMesh(0));
				auto world = solid->GetAbsoluteTransform();
				assertTrue(world.m_Translation[0] == 13 && world.m_Translation[1] == -2 && world.m_Translation[2] == 2);
			});
			registerTest("EmptyModel", "An empty model has no children and an empty volume", mandatory, [this]() {
				CGeometry f;
				auto root = f.root();
				assertTrue(root->GetSubComponentCount() == 0 && root->GetSolidCount() == 0 && root->GetSupportCount() == 0);
				assertTrue(own(root->CalculateBoundingBox())->IsEmpty());
			});
			registerTest("Identity", "An untransformed mesh keeps its identity matrix", mandatory, [this]() {
				CGeometry f;
				f.model3MF->AddBuildItem(f.source.get(), f.shift());
				auto transform = own(f.root()->GetSolidMesh(0))->GetAbsoluteTransform();
				for (unsigned i = 0; i < 3; ++i) {
					assertTrue(transform.m_Translation[i] == 0);
					for (unsigned j = 0; j < 3; ++j)
						assertTrue(transform.m_Matrix[i][j] == (i == j ? 1 : 0));
				}
			});
			registerTest("BuildItem", "Use the part number and build item UUID for a single item", mandatory, [this]() {
				CGeometry f;
				auto item = f.model3MF->AddBuildItem(f.source.get(), f.shift());
				item->SetPartNumber("fixture");
				auto id = Utils::createUUID();
				item->SetUUID(id);
				LibMCEnv::Impl::CModelDataComponentInstance component(f.model3MF, item, f.meshes);
				assertTrue(component.GetName() == "fixture" && component.GetUUID() == id && component.GetSolidCount() == 1);
			});
			registerTest("ObjectIdentity", "Keep the mesh resource identity across placements", mandatory, [this]() {
				CGeometry f;
				auto id = Utils::createUUID();
				f.source->SetUUID(id);
				auto solid = f.solid();
				assertTrue(solid->GetUUID() == id && solid->GetName() == "sample");
			});
			registerTest("NestedNames", "Resolve the two component levels by name and count", mandatory, [this]() {
				CGeometry f;
				f.assembly(f.shift());
				auto root = f.root();
				assertTrue(root->GetSubComponentCount() == 1 && root->GetSolidCount() == 0);
				auto assembly = own(root->GetSubComponent(0));
				auto holder = own(assembly->GetSubComponent(0));
				assertTrue(assembly->GetName() == "assembly" && holder->GetName() == "holder" && holder->GetSolidCount() == 1);
			});
			registerTest("LocalTransforms", "Preserve local offsets independently of parent transforms", mandatory, [this]() {
				CGeometry f;
				f.assembly(f.shift(10, -5, 2));
				auto outer = own(f.root()->GetSubComponent(0));
				auto inner = own(outer->GetSubComponent(0));
				auto solid = own(inner->GetSolidMesh(0));
				assertTrue(inner->GetLocalTransform().m_Translation[1] == 3 && inner->GetAbsoluteTransform().m_Translation[1] == -2);
				assertTrue(solid->GetLocalTransform().m_Translation[0] == 1 && solid->GetLocalTransform().m_Translation[1] == 0);
			});
			registerTest("NestedScale", "Apply nonuniform parent scaling before world translation", mandatory, [this]() {
				CGeometry f;
				auto scale = f.shift(-1, -2, 0);
				scale.m_Fields[0][0] = 2;
				scale.m_Fields[1][1] = 3;
				f.assembly(scale);
				auto outer = own(f.root()->GetSubComponent(0));
				auto holder = own(outer->GetSubComponent(0));
				auto t = own(holder->GetSolidMesh(0))->GetAbsoluteTransform();
				assertTrue(t.m_Translation[0] == 5 && t.m_Translation[1] == 7 && t.m_Matrix[1][1] == 3);
			});
			registerTest("NestedRotation", "Rotate local translations around Z in 3MF coordinates", mandatory, [this]() {
				CGeometry f;
				auto rotation = f.shift(10, 0, 0);
				rotation.m_Fields[0][0] = rotation.m_Fields[1][1] = 0;
				rotation.m_Fields[0][1] = 1;
				rotation.m_Fields[1][0] = -1;
				f.assembly(rotation);
				auto outer = own(f.root()->GetSubComponent(0));
				auto holder = own(outer->GetSubComponent(0));
				auto t = own(holder->GetSolidMesh(0))->GetAbsoluteTransform();
				assertTrue(t.m_Translation[0] == 7 && t.m_Translation[1] == 3);
				auto bounds = own(f.root()->CalculateBoundingBox());
				auto nested = own(holder->CalculateBoundingBox());
				assertTrue(nearPoint(bounds->GetMinimum(), 4, 3, 0) && nearPoint(bounds->GetMaximum(), 7, 5, 4));
				assertTrue(nearPoint(nested->GetMinimum(), 4, 3, 0) && nearPoint(nested->GetMaximum(), 7, 5, 4));
			});
			registerTest("SupportMesh", "Classify support geometry separately and preserve its placement", mandatory, [this]() {
				CGeometry f;
				f.source->SetType(Lib3MF::eObjectType::Support);
				f.model3MF->AddBuildItem(f.source.get(), f.shift(-5));
				auto root = f.root();
				assertTrue(root->GetSupportCount() == 1 && root->GetSolidCount() == 0);
				auto support = own(root->GetSupportMesh(0));
				assertTrue(support->GetAbsoluteTransform().m_Translation[0] == -5);
			});
			registerTest("SolidSupport", "Treat solid supports as support geometry when computing bounds", mandatory, [this]() {
				CGeometry f;
				f.source->SetType(Lib3MF::eObjectType::SolidSupport);
				f.model3MF->AddBuildItem(f.source.get(), f.shift(0, -4));
				auto root = f.root();
				assertTrue(root->GetSupportCount() == 1 && root->GetSolidCount() == 0);
				auto box = own(root->CalculateBoundingBox());
				assertTrue(nearPoint(box->GetMinimum(), 0, -4, 0) && nearPoint(box->GetMaximum(), 2, -1, 4));
			});
			registerTest("MissingIndices", "Distinguish missing solid, support and component indices", mandatory, [this]() {
				CGeometry f;
				auto root = f.root();
				expectSDKError(LIBMCENV_ERROR_INVALIDSOLIDINDEX, [&]() { own(root->GetSolidMesh(0)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDSUPPORTINDEX, [&]() { own(root->GetSupportMesh(0)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDCOMPONENTINDEX, [&]() { own(root->GetSubComponent(0)); });
			});
			registerTest("MeshBounds", "Measure a mesh in local coordinates independently of its placement", mandatory, [this]() {
				CGeometry f;
				auto box = own(f.solid()->CalculateBoundingBox());
				assertTrue(nearPoint(box->GetMinimum(), 0, 0, 0) && nearPoint(box->GetMaximum(), 2, 3, 4));
			});
			registerTest("PlacedBounds", "Measure translated model bounds in world coordinates", mandatory, [this]() {
				CGeometry f;
				f.model3MF->AddBuildItem(f.source.get(), f.shift(-4, 1, -8));
				auto box = own(f.root()->CalculateBoundingBox());
				assertTrue(nearPoint(box->GetMinimum(), -4, 1, -8) && nearPoint(box->GetMaximum(), -2, 4, -4));
			});
			registerTest("UnionBounds", "Include all placements of the same mesh", mandatory, [this]() {
				CGeometry f;
				f.model3MF->AddBuildItem(f.source.get(), f.shift(-5, 2));
				f.model3MF->AddBuildItem(f.source.get(), f.shift(3, -1));
				auto box = own(f.root()->CalculateBoundingBox());
				assertTrue(nearPoint(box->GetMinimum(), -5, -1, 0) && nearPoint(box->GetMaximum(), 5, 5, 4));
			});
			registerTest("NestedBounds", "Compare aggregate bounds with the deepest component bounds", mandatory, [this]() {
				CGeometry f;
				f.assembly(f.shift(10, -5, 2));
				auto root = f.root();
				auto box = own(root->CalculateBoundingBox());
				auto inner = own(own(root->GetSubComponent(0))->GetSubComponent(0));
				auto child = own(inner->CalculateBoundingBox());
				assertTrue(nearPoint(box->GetMinimum(), 13, -2, 2) && nearPoint(child->GetMaximum(), 15, 1, 6));
			});
			registerTest("EmptyBounds", "Reject coordinate reads before the first point", mandatory, [this]() {
				LibMCEnv::Impl::CBoundingBox3D box;
				assertTrue(box.IsEmpty() && !box.HasMinimumExtents(1));
				expectSDKError(LIBMCENV_ERROR_ATTEMPTEDTOACCESSEMPTYBOUNDINGBOX, [&]() { box.GetMinimum(); });
				expectSDKError(LIBMCENV_ERROR_ATTEMPTEDTOACCESSEMPTYBOUNDINGBOX, [&]() { box.GetMaximum(); });
			});
			registerTest("ClearBounds", "Clearing a box discards previous extrema", mandatory, [this]() {
				LibMCEnv::Impl::CBoundingBox3D box(false, -1, -2, -3, 1, 2, 3);
				box.Clear();
				double x, y, z;
				expectSDKError(LIBMCENV_ERROR_ATTEMPTEDTOACCESSEMPTYBOUNDINGBOX, [&]() { box.GetExtents(x, y, z); });
				box.AddPointCoordinates(4, 5, 6);
				assertTrue(nearPoint(box.GetMinimum(), 4, 5, 6));
			});
			registerTest("ReversedCorners", "Sort the minimum and maximum of each coordinate independently", mandatory, [this]() {
				LibMCEnv::Impl::CBoundingBox3D box;
				box.SetExtent({{5, -2, 1}}, {{2, 8, -9}});
				assertTrue(nearPoint(box.GetMinimum(), 2, -2, -9) && nearPoint(box.GetMaximum(), 5, 8, 1));
			});
			registerTest("NegativeBounds", "A box containing only negative points excludes the origin", mandatory, [this]() {
				LibMCEnv::Impl::CBoundingBox3D box;
				box.AddPointCoordinates(-5, -3, -8);
				box.AddPointCoordinates(-6, -2, -4);
				double x, y, z;
				box.GetMinimumCoordinates(x, y, z);
				assertTrue(x == -6 && y == -3 && z == -8);
				box.GetMaximumCoordinates(x, y, z);
				assertTrue(x == -5 && y == -2 && z == -4);
			});
			registerTest("SmallExtents", "Preserve sub-millimeter spans away from the origin", mandatory, [this]() {
				LibMCEnv::Impl::CBoundingBox3D box;
				box.AddPointCoordinates(10000, 0, 0);
				box.AddPointCoordinates(10000.0001, 0.0002, 0.0003);
				double x, y, z;
				box.GetExtents(x, y, z);
				assertTrue(std::abs(x - 0.0001) < 1e-10 && y == 0.0002 && z == 0.0003);
			});
			registerTest("MinimumExtents", "Check the threshold along all axes including equality", mandatory, [this]() {
				for (unsigned axis = 0; axis < 3; ++axis) {
					LibMCEnv::Impl::CBoundingBox3D box;
					LibMCEnv::sFloatPosition3D high{{5, 5, 5}};
					high.m_Coordinates[axis] = 1;
					box.SetExtent({{0, 0, 0}}, high);
					assertTrue(box.HasMinimumExtents(1) && !box.HasMinimumExtents(1.1));
				}
			});
			registerTest("InvalidThreshold", "Reject nonpositive extent requirements", mandatory, [this]() {
				LibMCEnv::Impl::CBoundingBox3D box(false, 0, 0, 0, 1, 1, 1);
				expectSDKError(LIBMCENV_ERROR_MINIMUMEXTENTSARENOTPOSITIVE, [&]() { box.HasMinimumExtents(0); });
			});
			registerTest("DuplicateBounds", "Mutating a duplicate leaves the original volume unchanged", mandatory, [this]() {
				LibMCEnv::Impl::CBoundingBox3D box(false, 0, 0, 0, 1, 1, 1);
				auto copy = own(box.Duplicate());
				copy->AddPointCoordinates(5, 6, 7);
				assertTrue(nearPoint(box.GetMaximum(), 1, 1, 1) && nearPoint(copy->GetMaximum(), 5, 6, 7));
			});
			registerTest("MergeBounds", "Ignore an empty box and merge extrema of nonempty boxes", mandatory, [this]() {
				LibMCEnv::Impl::CBoundingBox3D box, other;
				box.Merge(&other);
				assertTrue(box.IsEmpty());
				other.SetExtent({{-1, 0, 3}}, {{4, 2, 6}});
				box.AddPoint({{1, -5, 1}});
				box.Merge(&other);
				assertTrue(nearPoint(box.GetMinimum(), -1, -5, 1) && nearPoint(box.GetMaximum(), 4, 2, 6));
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerGeometryTests()
{
	registerTestGroup(std::make_shared<CMeshGeometryTests>());
	registerTestGroup(std::make_shared<CModelGeometryTests>());
}
