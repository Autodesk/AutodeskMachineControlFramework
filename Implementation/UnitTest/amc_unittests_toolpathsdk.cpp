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

namespace AMCUnitTest {

	class CToolpathSDKTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ToolpathSDK"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("LayerHeights", "Compare the three layer heights against the generated 3MF", mandatory, [this]() {
				CEnvironmentFixture f;
				auto build = f.build(3);
				build->LoadToolpath();
				auto path = own(build->CreateToolpathAccessor());
				for (uint32_t i = 0; i < 3; ++i)
					assertTrue(path->GetZValueInUnits(i) == (i + 1) * 1000 && std::abs(path->GetZValueInMM(i) - (i + 1)) < 1e-6);
			});
			registerTest("PartCount", "Keep two transformed build items referencing the same mesh", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.path->GetPartCount() == 2 && f.layer->GetSegmentCount() == 2);
			});
			registerTest("LayerMetadata", "Read the slice index from its own XML tree", mandatory, [this]() {
				CToolpathFixture f;
				auto layer = own(f.path->LoadLayer(2));
				assertTrue(layer->HasUniqueMetaData(f.schema, "slice"));
				auto node = own(layer->FindUniqueMetaData(f.schema, "slice"));
				assertTrue(node->GetAttributeValue("", "index") == "2");
			});
			registerTest("BinaryRecipe", "Read the package attachment by relationship", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.path->GetBinaryMetaDataAsStringBySchema(f.relationship) == "Ti64");
			});
			using Value = LibMCEnv::eToolpathProfileValueType;
			using Modifier = LibMCEnv::eToolpathProfileModificationType;
			using Factor = LibMCEnv::eToolpathProfileModificationFactor;
			registerTest("ProfileIndex", "Resolve the profile identity shared by the two segments", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.path->GetProfileCount() == 1);
				std::string uuid, name;
				f.path->GetProfileInfo(0, uuid, name);
				assertTrue(name == "contour" && uuid == f.layer->GetSegmentProfileUUID(0) && uuid == f.layer->GetSegmentProfileUUID(1));
			});
			registerTest("ProfileAccess", "Read nominal values and a missing-key fallback by profile index", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.path->ProfileHasValue(0, "", "laserpower") && !f.path->ProfileHasValue(0, "", "absent"));
				assertTrue(f.path->GetProfileDoubleValueDef(0, "", "laserpower", 0) == 100 && f.path->GetProfileDoubleValueDef(0, "", "absent", -2) == -2);
			});
			registerTest("ProfileBounds", "Reject a missing profile index", mandatory, [this]() {
				CToolpathFixture f;
				std::string id, name;
				expectError(LIBMC_ERROR_INVALIDTOOLPATHPROFILEINDEX, [&]() { f.path->GetProfileInfo(1, id, name); });
			});
			registerTest("ProfileRange", "Distinguish a linear power range from a constant speed", mandatory, [this]() {
				CToolpathFixture f;
				double low, high;
				assertTrue(f.path->GetProfileTypedValueRange(0, Value::LaserPower, low, high) && low == 50 && high == 150);
				assertTrue(f.path->GetProfileTypedValueRange(0, Value::Speed, low, high) && low == 750 && high == 750);
			});
			registerTest("MissingRange", "Distinguish absent typed values from unsupported custom lookups", mandatory, [this]() {
				CToolpathFixture f;
				double low, high;
				assertFalse(f.path->GetProfileTypedValueRange(0, Value::StartDelay, low, high));
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.path->GetProfileTypedValueRange(0, Value::Custom, low, high); });
			});
			registerTest("ModifierInfo", "Read profile modifier metadata at both accessor levels", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.path->GetProfileModifierCount(0) == 1 && f.layer->GetSegmentProfileModifierCount(1) == 1);
				std::string ns, key;
				Modifier type;
				Factor factor;
				double low, high;
				f.path->GetProfileModifierInfo(0, 0, ns, key, type, factor, low, high);
				assertTrue(ns.empty() && key == "laserpower" && type == Modifier::LinearModification && factor == Factor::FactorF && low == 50 && high == 150);
				key.clear();
				f.layer->GetSegmentProfileModifierInfo(1, 0, ns, key, type, factor, low, high);
				assertTrue(key == "laserpower" && factor == Factor::FactorF && low == 50 && high == 150);
			});
			registerTest("ModifierBounds", "Reject a past-end modifier index", mandatory, [this]() {
				CToolpathFixture f;
				std::string ns, key;
				Modifier type;
				Factor factor;
				double low, high;
				expectError(LIBMC_ERROR_INVALIDTOOLPATHMODIFIERINDEX, [&]() { f.path->GetProfileModifierInfo(0, 1, ns, key, type, factor, low, high); });
			});
			registerTest("LayerSearch", "Search both directions and clamp the upper limit to the last layer", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.path->FindNonEmptyLayer(1, 8, true) == 1 && f.path->FindNonEmptyLayer(0, 8, false) == 2);
			});
			registerTest("EmptySearch", "Report an empty search window beyond the last layer", mandatory, [this]() {
				CToolpathFixture f;
				expectSDKError(LIBMCENV_ERROR_NONONEMPTYLAYERFOUND, [&]() { f.path->FindNonEmptyLayer(3, 5, true); });
			});
			registerTest("ReversedSearch", "Reject reversed layer ranges", mandatory, [this]() {
				CToolpathFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { f.path->FindNonEmptyLayer(2, 1, false); });
			});
			registerTest("HeightUnits", "Report the final layer height in both coordinate systems", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.path->GetBuildHeightInUnits() == 3000 && std::abs(f.path->GetBuildHeightInMM() - 3) < 1e-6);
				assertTrue(f.layer->GetZValue() == 1000 && f.layer->GetUnits() == f.path->GetUnits());
			});
			registerTest("HeightBounds", "Reject the exclusive upper bound for both height APIs", mandatory, [this]() {
				CToolpathFixture f;
				expectSDKError(LIBMCENV_ERROR_INVALIDLAYERINDEX, [&]() { f.path->GetZValueInUnits(3); });
				expectSDKError(LIBMCENV_ERROR_INVALIDLAYERINDEX, [&]() { f.path->GetZValueInMM(3); });
			});
			registerTest("PartMapping", "Resolve local segment part IDs to distinct build items", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.layer->GetSegmentLocalPartID(0) != f.layer->GetSegmentLocalPartID(1));
				auto a = own(f.path->FindPartByUUID(f.layer->GetSegmentPartUUID(0)));
				auto b = own(f.path->FindPartByUUID(f.layer->GetSegmentPartUUID(1)));
				assertTrue(a->GetPartNumber() == "left" && b->GetPartNumber() == "right" && a->GetUUID() != b->GetUUID());
			});
			registerTest("PartBounds", "Reject the exclusive part count and return no match for an unknown UUID", mandatory, [this]() {
				CToolpathFixture f;
				expectError(LIBMC_ERROR_INVALIDINDEX, [&]() { own(f.path->GetPart(f.path->GetPartCount())); });
				assertTrue(f.path->FindPartByUUID(Utils::createUUID()) == nullptr);
			});
			registerTest("DisablePart", "Filter subsequent layer reads while preserving existing snapshots", mandatory, [this]() {
				CToolpathFixture f;
				f.job->DisablePart(f.layer->GetSegmentPartUUID(0));
				auto filtered = own(f.path->LoadLayer(0));
				assertTrue(filtered->GetSegmentCount() == 1 && filtered->SegmentIsHatchSegment(0));
				assertTrue(f.layer->GetSegmentCount() == 2);
				f.job->EnableAllParts();
				assertTrue(own(f.path->LoadLayer(0))->GetSegmentCount() == 2);
			});
			registerTest("DisableBoth", "Suppress geometry from every disabled part", mandatory, [this]() {
				CToolpathFixture f;
				f.job->DisablePart(f.layer->GetSegmentPartUUID(0));
				f.job->DisablePart(f.layer->GetSegmentPartUUID(1));
				assertTrue(own(f.path->LoadLayer(1))->GetSegmentCount() == 0);
			});
			registerTest("SegmentInfo", "Describe line and hatch segments with their point counts", mandatory, [this]() {
				CToolpathFixture f;
				LibMCEnv::eToolpathSegmentType type;
				uint32_t count;
				f.layer->GetSegmentInfo(0, type, count);
				assertTrue(type == LibMCEnv::eToolpathSegmentType::Polyline && count == 3 && f.layer->GetSegmentHatchCount(0) == 0);
				f.layer->GetSegmentInfo(1, type, count);
				assertTrue(type == LibMCEnv::eToolpathSegmentType::Hatch && count == 4 && f.layer->GetSegmentHatchCount(1) == 2);
			});
			registerTest("SegmentBounds", "Reject indices beyond the last segment", mandatory, [this]() {
				CToolpathFixture f;
				expectError(LIBMC_ERROR_INVALIDSEGMENTINDEX, [&]() { f.layer->GetSegmentType(2); });
			});
			registerTest("PolylineCoordinates", "Convert integral polyline coordinates to millimeters", mandatory, [this]() {
				CToolpathFixture f;
				LibMCEnv::sPosition2D points[3];
				LibMCEnv::sFloatPosition2D mm[3];
				f.layer->GetSegmentPolylineData(0, 3, nullptr, points);
				f.layer->GetSegmentPolylineDataInMM(0, 3, nullptr, mm);
				assertTrue(points[1].m_Coordinates[0] == 1000 && points[1].m_Coordinates[1] == 0);
				assertTrue(mm[2].m_Coordinates[0] == 1 && mm[2].m_Coordinates[1] == 1);
			});
			registerTest("HatchCoordinates", "Keep hatch endpoints paired in both coordinate systems", mandatory, [this]() {
				CToolpathFixture f;
				LibMCEnv::sHatch2D lines[2];
				LibMCEnv::sFloatHatch2D mm[2];
				f.layer->GetSegmentHatchData(1, 2, nullptr, lines);
				f.layer->GetSegmentHatchDataInMM(1, 2, nullptr, mm);
				assertTrue(lines[1].m_X1 == 5000 && lines[1].m_X2 == 6000 && lines[1].m_Y1 == 100);
				assertTrue(mm[0].m_X1 == 5 && mm[0].m_X2 == 6 && std::abs(mm[1].m_Y2 - 0.1) < 1e-6);
			});
			registerTest("ShortPolyline", "Report the point count before rejecting undersized buffers", mandatory, [this]() {
				CToolpathFixture f;
				LibMCEnv::sPosition2D point{};
				uint64_t needed = 0;
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { f.layer->GetSegmentPolylineData(0, 1, &needed, &point); });
				assertTrue(needed == 3);
			});
			registerTest("ShortHatch", "Report complete hatches as the unit of buffer size", mandatory, [this]() {
				CToolpathFixture f;
				LibMCEnv::sFloatHatch2D line{};
				uint64_t needed = 0;
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { f.layer->GetSegmentHatchDataInMM(1, 1, &needed, &line); });
				assertTrue(needed == 2);
			});
			registerTest("WrongSegment", "Reject hatch extraction from the contour", mandatory, [this]() {
				CToolpathFixture f;
				expectSDKError(LIBMCENV_ERROR_SEGMENTISNOTOFTYPEHATCH, [&]() { f.layer->GetSegmentHatchData(0, 0, nullptr, nullptr); });
			});
			registerTest("LayerExtents", "Include the contour and hatch region in layer bounds", mandatory, [this]() {
				CToolpathFixture f;
				int32_t a, b, c, d;
				double x, y, u, v;
				f.layer->CalculateExtents(a, b, c, d);
				f.layer->CalculateExtentsInMM(x, y, u, v);
				assertTrue(a == 0 && b == 0 && c == 6000 && d == 1000);
				assertTrue(x == 0 && y == 0 && u == 6 && v == 1);
			});
			registerTest("StringProfile", "Read material text and a fallback for an unknown parameter", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.layer->SegmentProfileHasValue(0, "", "material") && f.layer->GetSegmentProfileValue(0, "", "material") == "steel");
				assertTrue(f.layer->GetSegmentProfileValueDef(1, "", "missing", "none") == "none");
			});
			registerTest("IntegerProfile", "Preserve integer passes and signed defaults", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.layer->GetSegmentProfileIntegerValue(0, "", "passes") == 3);
				assertTrue(f.layer->GetSegmentProfileIntegerValueDef(0, "", "other", -1) == -1);
			});
			registerTest("BooleanProfile", "Distinguish an enabled flag from a missing flag", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.layer->GetSegmentProfileBoolValue(1, "", "active"));
				assertFalse(f.layer->GetSegmentProfileBoolValueDef(1, "", "missing", false));
			});
			registerTest("TypedSpeed", "Use nominal speed when jump speed is absent", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.layer->GetSegmentProfileTypedValue(1, Value::JumpSpeed) == 750);
				assertTrue(f.layer->GetSegmentProfileTypedValueDef(0, Value::StartDelay, -1) == -1);
			});
			registerTest("WaitTimes", "Read independent pre and post waits from the segment", mandatory, [this]() {
				CToolpathFixture f;
				double pre, post;
				f.layer->GetSegmentWaitTimes(0, pre, post);
				assertTrue(pre == 25 && post == 50);
			});
			registerTest("ModificationType", "Resolve typed and named modifiers to the same factor", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.layer->GetSegmentProfileModificationType(0, "", "laserpower") == Modifier::LinearModification);
				assertTrue(f.layer->GetSegmentProfileTypedModificationType(1, Value::LaserPower) == Modifier::LinearModification);
				assertTrue(f.layer->SegmentHasModificationFactors(0, Factor::FactorF) && !f.layer->SegmentHasModificationFactors(0, Factor::FactorG));
			});
			registerTest("PolylinePower", "Evaluate the factor on the closing point of each line", mandatory, [this]() {
				CToolpathFixture f;
				double values[2];
				uint64_t count;
				f.layer->EvaluateTypedPolylineProfileModifier(0, Value::LaserPower, 2, &count, values);
				assertTrue(count == 2 && std::abs(values[0] - 100) < 0.01 && std::abs(values[1] - 150) < 0.01);
			});
			registerTest("HatchPower", "Interpolate both endpoints of each hatch separately", mandatory, [this]() {
				CToolpathFixture f;
				double a[2], b[2];
				uint64_t n, m;
				f.layer->EvaluateTypedHatchProfileModifier(1, Value::LaserPower, 2, &n, a, 2, &m, b);
				assertTrue(n == 2 && m == 2 && std::abs(a[0] - 50) < 0.01 && std::abs(b[0] - 150) < 0.01);
				assertTrue(std::abs(a[1] - 100) < 0.01 && std::abs(b[1] - 50) < 0.01);
			});
			registerTest("NominalSpeed", "Preserve unmodified feed rates across both segment types", mandatory, [this]() {
				CToolpathFixture f;
				double a[2], b[2];
				f.layer->EvaluateTypedHatchProfileModifier(1, Value::Speed, 2, nullptr, a, 2, nullptr, b);
				assertTrue(a[0] == 750 && b[1] == 750);
				f.layer->EvaluateTypedPolylineProfileModifier(0, Value::Speed, 2, nullptr, a);
				assertTrue(a[0] == 750 && a[1] == 750);
			});
			registerTest("ModifierBuffer", "Reject incomplete power arrays", mandatory, [this]() {
				CToolpathFixture f;
				double value;
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { f.layer->EvaluateTypedPolylineProfileModifier(0, Value::LaserPower, 1, nullptr, &value); });
			});
			registerTest("WrongModifierType", "Reject line modifier evaluation on hatch geometry", mandatory, [this]() {
				CToolpathFixture f;
				expectSDKError(LIBMCENV_ERROR_SEGMENTISNOTOFTYPEPOLYLINEORLOOP, [&]() {
					f.layer->EvaluateTypedPolylineProfileModifier(1, Value::Speed, 0, nullptr, nullptr);
				});
			});
			registerTest("IntegerAttributes", "Resolve per-segment channel changes by namespace", mandatory, [this]() {
				CToolpathFixture f;
				auto id = f.layer->FindCustomSegmentAttributeID(f.schema, "channel");
				assertTrue(f.layer->GetSegmentIntegerAttribute(0, id) == 7 && f.layer->GetSegmentIntegerAttribute(1, id) == 9);
			});
			registerTest("DoubleAttributes", "Read a floating attribute using its registered type", mandatory, [this]() {
				CToolpathFixture f;
				uint32_t id;
				LibMCEnv::eToolpathAttributeType type;
				f.layer->FindCustomSegmentAttributeInfo(f.schema, "offset", id, type);
				assertTrue(type == LibMCEnv::eToolpathAttributeType::Double && f.layer->FindCustomSegmentAttributeType(f.schema, "offset") == type);
				assertTrue(f.layer->GetSegmentDoubleAttribute(0, id) == 0.125);
			});
			registerTest("MissingAttribute", "Require the correct namespace to resolve a channel", mandatory, [this]() {
				CToolpathFixture f;
				assertFalse(f.layer->HasCustomSegmentAttribute("other", "channel"));
				expectSDKError(LIBMCENV_ERROR_SEGMENTATTRIBUTENOTFOUND, [&]() { f.layer->FindCustomSegmentAttributeID("other", "channel"); });
			});
			registerTest("AttributeConflict", "Permit repeated registration while rejecting changes of type", mandatory, [this]() {
				CToolpathFixture f;
				f.path->RegisterCustomSegmentAttribute(f.schema, "channel", LibMCEnv::eToolpathAttributeType::Integer);
				expectError(LIBMC_ERROR_AMBIGUOUSSEGMENTATTRIBUTETYPE, [&]() {
					f.path->RegisterCustomSegmentAttribute(f.schema, "channel", LibMCEnv::eToolpathAttributeType::Double);
				});
			});
			registerTest("WrongAttributeType", "Reject a floating-point read of the integer channel", mandatory, [this]() {
				CToolpathFixture f;
				auto id = f.layer->FindCustomSegmentAttributeID(f.schema, "channel");
				expectError(LIBMC_ERROR_INVALIDTOOLPATHATTRIBUTETYPE, [&]() { f.layer->GetSegmentDoubleAttribute(0, id); });
			});
			registerTest("RecipeXML", "Resolve the same recipe by index and by qualified name", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.path->GetMetaDataCount() == 1 && f.path->HasUniqueMetaData(f.schema, "recipe"));
				std::string ns, name;
				f.path->GetMetaDataInfo(0, ns, name);
				assertTrue(ns == f.schema && name == "recipe");
				auto node = own(f.path->FindUniqueMetaData(ns, name));
				assertTrue(node->GetAttributeValue("", "material") == "steel" && own(f.path->GetMetaDataContent(0))->GetName() == name);
			});
			registerTest("SliceXML", "Read only layer metadata from the layer accessor", mandatory, [this]() {
				CToolpathFixture f;
				std::string ns, name;
				f.layer->GetMetaDataInfo(0, ns, name);
				assertTrue(f.layer->GetMetaDataCount() == 1 && ns == f.schema && name == "slice");
				assertTrue(own(f.layer->GetMetaDataContent(0))->GetName() == name && !f.layer->HasUniqueMetaData(ns, "recipe"));
			});
			registerTest("MissingXML", "Distinguish missing XML keys from invalid metadata indices", mandatory, [this]() {
				CToolpathFixture f;
				assertFalse(f.path->HasUniqueMetaData(f.schema, "unknown"));
				expectError(LIBMC_ERROR_METADATANOTFOUND, [&]() { own(f.path->FindUniqueMetaData(f.schema, "unknown")); });
				expectError(LIBMC_ERROR_INVALIDMETADATAINDEX, [&]() { own(f.layer->GetMetaDataContent(1)); });
			});
			registerTest("BinaryPath", "Normalize case and the optional initial path separator", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.path->HasBinaryMetaData("/METADATA/Recipe.dat"));
				assertTrue(f.path->GetBinaryMetaDataAsString("metadata/recipe.dat") == "Ti64");
			});
			registerTest("BinarySchema", "Return identical attachment bytes using either lookup key", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(f.path->HasBinaryMetaDataSchema(f.relationship));
				uint64_t needed = 0;
				f.path->GetBinaryMetaDataBySchema(f.relationship, 0, &needed, nullptr);
				assertTrue(needed == 4);
				Bytes byPath(needed), bySchema(needed);
				f.path->GetBinaryMetaDataBySchema(f.relationship, needed, nullptr, bySchema.data());
				f.path->GetBinaryMetaData("/Metadata/recipe.dat", needed, nullptr, byPath.data());
				assertTrue(bySchema == byPath && byPath == Bytes({'T','i','6','4'}));
			});
			registerTest("BinaryCapacity", "Reject undersized attachment reads without changing the destination", mandatory, [this]() {
				CToolpathFixture f;
				uint8_t data = 42;
				uint64_t needed = 0;
				expectError(LIBMC_ERROR_BUFFERTOOSMALL, [&]() { f.path->GetBinaryMetaData("Metadata/recipe.dat", 1, &needed, &data); });
				assertTrue(needed == 4 && data == 42);
			});
			registerTest("BinaryMissing", "Report unknown paths and relationship names separately", mandatory, [this]() {
				CToolpathFixture f;
				assertTrue(!f.path->HasBinaryMetaData("missing") && !f.path->HasBinaryMetaDataSchema("missing"));
				expectError(LIBMC_ERROR_BINARYMETADATAPATHNOTFOUND, [&]() { f.path->GetBinaryMetaDataAsString("missing"); });
				expectError(LIBMC_ERROR_BINARYMETADATARELATIONSHIPNOTFOUND, [&]() { f.path->GetBinaryMetaDataAsStringBySchema("missing"); });
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerToolpathSDKTests()
{
	registerTestGroup(std::make_shared<CToolpathSDKTests>());
}
