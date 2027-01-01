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


#pragma once

#include "amc_toolpathlayerdata.hpp"

namespace AMCUnitTest {

	inline std::vector<Lib3MF::sPosition2D> toolpathPoints()
	{
		std::vector<Lib3MF::sPosition2D> points(3);
		points[0].m_Coordinates[0] = 0.0f; points[0].m_Coordinates[1] = 0.0f;
		points[1].m_Coordinates[0] = 1000.0f; points[1].m_Coordinates[1] = 0.0f;
		points[2].m_Coordinates[0] = 1000.0f; points[2].m_Coordinates[1] = 1000.0f;
		return points;
	}

	// Use one mesh and one build item. Reader and upload tests default to a single layer.
	template<class ProfileSetup, class SegmentWriter>
	std::vector<uint8_t> writeTestToolpath(Lib3MF::PWrapper wrapper, ProfileSetup setupProfile, SegmentWriter writeSegments, uint32_t layerCount = 1)
	{
		auto pModel = wrapper->CreateModel();
		auto pWriter = pModel->QueryWriter("3mf");

		std::vector<Lib3MF::sPosition> vertices(4);
		vertices[0].m_Coordinates[0] = 0.0f; vertices[0].m_Coordinates[1] = 0.0f; vertices[0].m_Coordinates[2] = 0.0f;
		vertices[1].m_Coordinates[0] = 10.0f; vertices[1].m_Coordinates[1] = 0.0f; vertices[1].m_Coordinates[2] = 0.0f;
		vertices[2].m_Coordinates[0] = 0.0f; vertices[2].m_Coordinates[1] = 10.0f; vertices[2].m_Coordinates[2] = 0.0f;
		vertices[3].m_Coordinates[0] = 0.0f; vertices[3].m_Coordinates[1] = 0.0f; vertices[3].m_Coordinates[2] = 10.0f;
		std::vector<Lib3MF::sTriangle> triangles(4);
		triangles[0].m_Indices[0] = 0; triangles[0].m_Indices[1] = 2; triangles[0].m_Indices[2] = 1;
		triangles[1].m_Indices[0] = 0; triangles[1].m_Indices[1] = 1; triangles[1].m_Indices[2] = 3;
		triangles[2].m_Indices[0] = 1; triangles[2].m_Indices[1] = 2; triangles[2].m_Indices[2] = 3;
		triangles[3].m_Indices[0] = 2; triangles[3].m_Indices[1] = 0; triangles[3].m_Indices[2] = 3;

		auto pMesh = pModel->AddMeshObject();
		pMesh->SetGeometry(vertices, triangles);
		auto pBuildItem = pModel->AddBuildItem(pMesh.get(), wrapper->GetIdentityTransform());

		auto pToolpath = pModel->AddToolpath(0.001);
		auto pProfile = pToolpath->AddProfile("waittimes");
		pProfile->SetParameterDoubleValue("", "laserpower", 100.0);
		pProfile->SetParameterDoubleValue("", "laserspeed", 1000.0);
		setupProfile(pProfile);

		for (uint32_t index = 0; index < layerCount; ++index) {
			auto pLayer = pToolpath->AddLayer(1000 * (index + 1), "/Toolpath/layer" + std::to_string(index) + ".xml", pWriter.get());
			uint32_t nProfileID = pLayer->RegisterProfile(pProfile.get());
			uint32_t nPartID = pLayer->RegisterBuildItem(pBuildItem.get());
			writeSegments(pLayer, nProfileID, nPartID);
			pLayer->Finish();
		}

		std::vector<Lib3MF_uint8> buffer;
		pWriter->WriteToBuffer(buffer);
		return buffer;
	}
}
