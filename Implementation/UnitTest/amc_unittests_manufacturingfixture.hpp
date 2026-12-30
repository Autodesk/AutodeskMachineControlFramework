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

#pragma once

#include "amc_unittests_environmentfixture.hpp"

namespace AMCUnitTest {

	// A single build item is not enough to detect profiles or geometry leaking across parts.
	struct CManufacturingFixture : CEnvironmentFixture {
		using CEnvironmentFixture::CEnvironmentFixture;

		static constexpr const char* schema = "https://example.org/amcf/test";
		static constexpr const char* relationship = "https://example.org/amcf/recipe";

		Bytes reference3MF()
		{
			auto wrapper = system()->toolpathHandler()->getLib3MFWrapper();
			auto model3MF = wrapper->CreateModel();
			auto writer = model3MF->QueryWriter("3mf");
			writer->RegisterCustomNamespace("test", schema);
			std::vector<Lib3MF::sPosition> vertices = { {{0,0,0}}, {{2,0,0}}, {{0,3,0}}, {{0,0,4}} };
			std::vector<Lib3MF::sTriangle> triangles = { {{0,2,1}}, {{0,1,3}}, {{0,3,2}}, {{1,2,3}} };
			auto mesh = model3MF->AddMeshObject();
			mesh->SetGeometry(vertices, triangles);
			auto placement = wrapper->GetIdentityTransform();
			auto left = model3MF->AddBuildItem(mesh.get(), placement);
			left->SetPartNumber("left");
			placement.m_Fields[3][0] = 5;
			auto right = model3MF->AddBuildItem(mesh.get(), placement);
			right->SetPartNumber("right");

			auto path = model3MF->AddToolpath(0.001);
			auto profile = path->AddProfile("contour");
			profile->SetParameterDoubleValue("", "laserpower", 100);
			profile->SetParameterDoubleValue("", "laserspeed", 750);
			profile->SetParameterIntegerValue("", "passes", 3);
			profile->SetParameterBoolValue("", "active", true);
			profile->SetParameterValue("", "material", "steel");
			profile->SetParameterDoubleValue("", "prewaittime", 25);
			profile->SetParameterDoubleValue("", "postwaittime", 50);
			profile->AddModifier("", "laserpower", Lib3MF::eToolpathProfileModificationType::LinearModification,
				Lib3MF::eToolpathProfileModificationFactor::FactorF, 50, 150);
			path->RegisterCustomIntegerSegmentAttribute(schema, "channel");
			path->RegisterCustomDoubleSegmentAttribute(schema, "offset");
			path->AddCustomData(schema, "recipe")->GetRootNode()->AddAttribute("material", "steel");
			model3MF->AddCustomContentType("dat", "application/octet-stream");
			model3MF->AddAttachment("/Metadata/recipe.dat", relationship)->ReadFromBuffer(Bytes{'T','i','6','4'});

			std::vector<Lib3MF::sHatch2D> hatches(2);
			for (unsigned i = 0; i < 2; ++i) {
				hatches[i].m_Point1Coordinates[0] = 5;
				hatches[i].m_Point1Coordinates[1] = 0.1 * i;
				hatches[i].m_Point2Coordinates[0] = 6;
				hatches[i].m_Point2Coordinates[1] = 0.1 * i;
			}
			for (unsigned i = 0; i < 3; ++i) {
				auto layer = path->AddLayer(1000 * (i + 1), "/Toolpath/layer" + std::to_string(i) + ".xml", writer.get());
				auto id = layer->RegisterProfile(profile.get());
				auto a = layer->RegisterBuildItem(left.get());
				auto b = layer->RegisterBuildItem(right.get());
				layer->AddCustomData(schema, "slice")->GetRootNode()->AddIntegerAttribute("index", i);
				layer->SetSegmentAttribute(schema, "channel", "7");
				layer->SetSegmentAttribute(schema, "offset", "0.125");
				std::vector<double> factors = {0, 0.5, 1};
				std::vector<Lib3MF::sPosition2D> contour = { {{0,0}}, {{1,0}}, {{1,1}} };
				layer->WritePolylineInModelUnitsWithLinearFactors(id, a, contour,
					Lib3MF::eToolpathProfileModificationFactor::FactorF, factors, factors);
				layer->SetSegmentAttribute(schema, "channel", "9");
				std::vector<double> start = {0, 0.5}, end = {1, 0};
				layer->WriteHatchDataInModelUnitsWithLinearFactors(id, b, hatches, start, end);
				layer->Finish();
			}
			Bytes bytes;
			writer->WriteToBuffer(bytes);
			return bytes;
		}

		std::unique_ptr<LibMCEnv::Impl::IBuild> uploadJob(const Bytes& data)
		{
			system()->toolpathHandler()->registerAttachmentRelationsToRead(relationship);
			auto response = finish(upload(data, "build"), data, "build");
			return own(state.GetBuildJob(textField(response, "contextuuid")));
		}
	};

	struct CToolpathFixture : CManufacturingFixture {
		std::unique_ptr<LibMCEnv::Impl::IBuild> job = uploadJob(reference3MF());
		std::unique_ptr<LibMCEnv::Impl::IToolpathAccessor> path;
		std::unique_ptr<LibMCEnv::Impl::IToolpathLayer> layer;

		CToolpathFixture()
		{
			job->LoadToolpath();
			path = own(job->CreateToolpathAccessor());
			path->RegisterCustomSegmentAttribute(schema, "channel", LibMCEnv::eToolpathAttributeType::Integer);
			path->RegisterCustomSegmentAttribute(schema, "offset", LibMCEnv::eToolpathAttributeType::Double);
			layer = own(path->LoadLayer(0));
		}
	};
}
