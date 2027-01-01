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

#include "amc_operationsequencehandler.hpp"
#include "amc_parameterhandler.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_parametergroup.hpp"
#include "amc_resourcepackage.hpp"
#include "common_importstream_native.hpp"
#include "libmcenv_operationsequencehandler.hpp"
#include "libmcenv_interfaceexception.hpp"

namespace AMCUnitTest {

	namespace {
		using namespace LibMCEnv::Impl;
		using Mode = LibMCEnv::eOperationExpressionMode;
		using Kind = LibMCEnv::eOperationValueKind;
		using Status = LibMCEnv::eOperationSequenceExecutionStatus;
		using Severity = LibMCEnv::eOperationSequenceIssueSeverity;

		template<class T>
		std::unique_ptr<T> handle(T* value)
		{
			if (!value)
				throw std::runtime_error("Missing operation SDK handle");
			return std::unique_ptr<T>(value);
		}

		struct CRecipe {
			AMCCommon::PChrono clock = std::make_shared<AMCCommon::CChrono>();
			AMC::PStateMachineData data = std::make_shared<AMC::CStateMachineData>();
			AMC::PParameterHandler parameters = std::make_shared<AMC::CParameterHandler>("Cell", clock, data->getFrontendChangeCounter());
			AMC::PParameterGroup settings = parameters->addGroup("settings", "Settings");
			AMC::POperationSequenceRegistry registry = std::make_shared<AMC::COperationSequenceRegistry>("cell", data,
				std::make_shared<CRecordingLogger>(clock), nullptr, clock);
			COperationSequenceHandler sdk{registry, true, AMC::CResourcePackage::makeEmpty("setup"), AMC::eOperationSequenceOrigin::Code};
			COperationSequenceHandler reader{registry, false, nullptr, AMC::eOperationSequenceOrigin::Editor};
			std::unique_ptr<IOperationTypeDefinition> type;
			std::unique_ptr<IOperationSequence> sequence;
			std::unique_ptr<IOperation> op;

			CRecipe()
			{
				settings->setJournal(nullptr, "cell");
				settings->addNewIntParameter("feed", "Feed", 4);
				settings->addNewStringParameter("part", "Part", "rotor");
				data->registerParameterHandler("cell", parameters, clock);
				registry->registerState("dispatch", {"move"});
				registry->registerState("move", {"dispatch"});
				registry->registerState("idle", {});
				type = handle(sdk.RegisterOperationType("travel", "move"));
				handle(type->AddIntegerParameter("speed", "Speed", 2, 0, 100));
				handle(type->AddDoubleParameter("height", "Height", 1.5, 0, 10));
				handle(type->AddStringParameter("label", "Label", "part"));
				handle(type->AddBoolParameter("rapid", "Rapid", false));
				auto mode = handle(type->AddEnumParameter("axis", "Axis", "x"));
				mode->AddEnumOption("x", "Horizontal");
				mode->AddEnumOption("y", "Vertical");
				auto points = handle(type->AddItemList("points", "Points", 2));
				handle(points->AddIntegerParameter("index", "Index", 0, 0, 10));
				handle(points->AddDoubleParameter("offset", "Offset", 0, -10, 10));
				handle(points->AddStringParameter("name", "Name", ""));
				handle(points->AddBoolParameter("stop", "Stop", false));
				sequence = handle(sdk.CreateSequence("route"));
				sequence->SetBindingGroup("settings");
				op = handle(sequence->AddOperation("travel"));
			}

			std::unique_ptr<IOperationParameterDefinition> parameter(const std::string& name)
			{
				return handle(type->FindParameter(name, true));
			}

			std::unique_ptr<IOperationSequence> publish()
			{
				return handle(sdk.PublishSequence(sequence.get(), "", false));
			}

			std::unique_ptr<COperationSequenceExecution> start()
			{
				publish();
				return std::make_unique<COperationSequenceExecution>(registry->startExecution("cycle", "route", "", "dispatch"), registry);
			}
		};

		class COperationSDKTests : public CBehaviorTests {
			template<class F>
			void check(const std::string& name, const std::string& description, F action)
			{
				registerTest(name, description, eUnitTestCategory::utMandatoryPass, [action]() {
					CRecipe f;
					action(f);
				});
			}

			template<class F>
			void rejects(const std::string& name, const std::string& description, LibMCEnvResult code, F action)
			{
				check(name, description, [this, code, action](CRecipe& f) {
					try {
						action(f);
					}
					catch (ELibMCEnvInterfaceException& error) {
						assertTrue(error.getErrorCode() == code, "Expected " + std::to_string(code) + ", got " + error.what());
						return;
					}
					assertTrue(false, "Expected SDK error " + std::to_string(code));
				});
			}

			void definitions()
			{
				check("TypeRegistration", "Re-register an identical target without duplicating its catalog entry", [this](CRecipe& f) {
					auto again = handle(f.sdk.RegisterOperationType("travel", "move"));
					assertTrue(f.sdk.GetStateMachineInstance() == "cell" && f.sdk.HasOperationType("travel"));
					assertTrue(again->GetTargetState() == "move" && handle(f.sdk.ListOperationTypes())->Count() == 1);
				});
				rejects("ConflictingTarget", "Reject a different target for an existing type", LIBMCENV_ERROR_OPERATIONTYPEDEFINITIONMISMATCH, [](CRecipe& f) {
					handle(f.sdk.RegisterOperationType("travel", "idle"));
				});
				rejects("MissingTarget", "Require a known target state", LIBMCENV_ERROR_OPERATIONTARGETSTATENOTFOUND, [](CRecipe& f) {
					handle(f.sdk.RegisterOperationType("probe", "missing"));
				});
				rejects("InvalidTypeName", "Reject a malformed type name", LIBMCENV_ERROR_INVALIDOPERATIONTYPENAME, [](CRecipe& f) {
					handle(f.sdk.RegisterOperationType("bad type", "move"));
				});
				rejects("UnknownType", "Strict type lookup reports a missing definition", LIBMCENV_ERROR_OPERATIONTYPENOTFOUND, [](CRecipe& f) {
					handle(f.sdk.FindOperationType("missing", true));
				});
				check("OptionalLookup", "Optional lookups return empty handles", [this](CRecipe& f) {
					assertFalse(f.sdk.HasOperationType("missing") || f.type->HasParameter("missing"));
					assertTrue(!f.sdk.FindOperationType("missing", false) && !f.type->FindParameter("missing", false));
					assertTrue(!f.type->FindItemList("missing", false));
				});
				check("TypeMetadata", "Share display metadata and normalized contexts with readers", [this](CRecipe& f) {
					f.type->SetCategory("Motion");
					f.type->SetDescription("Position head");
					f.type->SetDisplayName("Travel");
					f.type->SetAllowedContexts(" build, setup,build, ,");
					auto t = handle(f.reader.FindOperationType("travel", true));
					assertTrue(t->GetCategory() == "Motion" && t->GetDescription() == "Position head");
					assertTrue(t->GetDisplayName() == "Travel" && t->GetAllowedContexts() == "build,setup");
				});
				check("TypeCatalog", "Enumerate registered types and clone the iterator independently", [this](CRecipe& f) {
					auto types = handle(f.sdk.ListOperationTypes());
					assertTrue(types->MoveNext() && handle(types->GetCurrent())->GetName() == "travel");
					auto copy = handle(types->Clone());
					assertTrue(copy->Count() == 1 && !types->MoveNext());
				});
				rejects("TypeCursor", "Current needs a positioned iterator", LIBMCENV_ERROR_INVALIDITERATOR, [](CRecipe& f) {
					handle(handle(f.sdk.ListOperationTypes())->GetCurrent());
				});
				rejects("MissingIcon", "Verify icon resource names before accepting them", LIBMCENV_ERROR_OPERATIONICONRESOURCENOTFOUND, [](CRecipe& f) {
					f.type->SetIconResource("missing.png");
				});
				rejects("ReaderRegistration", "Deny type registration outside setup", LIBMCENV_ERROR_OPERATIONTYPEREGISTRATIONNOTALLOWED, [](CRecipe& f) {
					handle(f.reader.RegisterOperationType("newtype", "move"));
				});
				rejects("ReaderType", "Deny type metadata writes through a reader", LIBMCENV_ERROR_OPERATIONTYPEREGISTRATIONNOTALLOWED, [](CRecipe& f) {
					handle(f.reader.FindOperationType("travel", true))->SetDescription("edit");
				});
				rejects("ReaderParameter", "Propagate read-only access to parameter handles", LIBMCENV_ERROR_OPERATIONTYPEREGISTRATIONNOTALLOWED, [](CRecipe& f) {
					auto type = handle(f.reader.FindOperationType("travel", true));
					handle(type->FindParameter("label", true))->SetRequired(true);
				});
				rejects("ReaderItem", "Propagate read-only access through item lists", LIBMCENV_ERROR_OPERATIONTYPEREGISTRATIONNOTALLOWED, [](CRecipe& f) {
					auto type = handle(f.reader.FindOperationType("travel", true));
					auto list = handle(type->FindItemList("points", true));
					handle(list->AddBoolParameter("extra", "Extra", false));
				});
				check("ParameterMetadata", "Retain units, numeric limits and required flags", [this](CRecipe& f) {
					auto speed = f.parameter("speed");
					speed->SetDisplayName("Velocity");
					speed->SetDescription("Head speed");
					speed->SetUnit("mm/s");
					speed->SetRequired(true);
					double low, high;
					speed->GetRange(low, high);
					assertTrue(speed->HasRange() && low == 0 && high == 100);
					assertTrue(speed->GetParameterType() == LibMCEnv::eOperationParameterType::Integer && speed->GetDefaultValue() == "2");
					assertTrue(speed->GetDisplayName() == "Velocity" && speed->GetDescription() == "Head speed");
					assertTrue(speed->GetUnit() == "mm/s" && speed->IsRequired());
				});
				check("Parameters", "Enumerate parameters in definition order", [this](CRecipe& f) {
					auto params = handle(f.type->ListParameters());
					assertTrue(params->Count() == 5 && params->MoveNext());
					assertTrue(handle(params->GetCurrent())->GetName() == "speed");
					assertTrue(handle(params->Clone())->Count() == 5);
				});
				check("ItemDefinitions", "Read item limits and nested parameter definitions", [this](CRecipe& f) {
					auto lists = handle(f.type->ListItemLists());
					assertTrue(lists->Count() == 1 && lists->MoveNext());
					auto p = handle(lists->GetCurrent());
					assertTrue(p->GetName() == "points" && p->GetDisplayName() == "Points" && p->GetMaxItemCount() == 2);
					assertTrue(handle(p->ListParameters())->Count() == 4 && handle(lists->Clone())->Count() == 1);
				});
				check("DuplicateParameter", "Reuse identical parameter definitions", [this](CRecipe& f) {
					auto p = handle(f.type->AddIntegerParameter("speed", "Speed", 2, 0, 100));
					assertTrue(p->GetName() == "speed" && handle(f.type->ListParameters())->Count() == 5);
				});
				rejects("ParameterConflict", "Reject incompatible types with the same name", LIBMCENV_ERROR_OPERATIONTYPEDEFINITIONMISMATCH, [](CRecipe& f) {
					handle(f.type->AddBoolParameter("speed", "Speed", true));
				});
				rejects("InvalidParameter", "Reject whitespace in parameter names", LIBMCENV_ERROR_INVALIDOPERATIONPARAMETERNAME, [](CRecipe& f) {
					handle(f.type->AddStringParameter("bad name", "Bad", ""));
				});
				rejects("ReservedParameter", "Protect XML operation attributes", LIBMCENV_ERROR_INVALIDOPERATIONPARAMETERNAME, [](CRecipe& f) {
					handle(f.type->AddStringParameter("uuid", "UUID", ""));
				});
				rejects("MissingParameter", "Report strict parameter lookup failure", LIBMCENV_ERROR_OPERATIONPARAMETERNOTFOUND, [](CRecipe& f) {
					f.parameter("missing");
				});
				rejects("IntegerDefault", "Reject an integer default below its range", LIBMCENV_ERROR_INVALIDOPERATIONPARAMETERDEFAULT, [](CRecipe& f) {
					handle(f.type->AddIntegerParameter("size", "Size", -1, 0, 5));
				});
				rejects("DoubleDefault", "Reject a floating default above its range", LIBMCENV_ERROR_INVALIDOPERATIONPARAMETERDEFAULT, [](CRecipe& f) {
					handle(f.type->AddDoubleParameter("size", "Size", 5.1, 0, 5));
				});
				rejects("StringRange", "Reject a range query on a text field", LIBMCENV_ERROR_OPERATIONPARAMETERHASNORANGE, [](CRecipe& f) {
					double low, high;
					f.parameter("label")->GetRange(low, high);
				});
				rejects("StringFormula", "Forbid formulas on strings", LIBMCENV_ERROR_INVALIDOPERATIONEXPRESSIONMODE, [](CRecipe& f) {
					f.parameter("label")->SetExpressionMode(Mode::Formula);
				});
				check("EnumOptions", "Keep option order and suppress identical options", [this](CRecipe& f) {
					auto axis = f.parameter("axis");
					axis->AddEnumOption("x", "Horizontal");
					std::string value, display;
					axis->GetEnumOption(1, value, display);
					assertTrue(axis->GetEnumOptionCount() == 2 && value == "y" && display == "Vertical");
				});
				rejects("EnumDefault", "Require a nonempty enum default", LIBMCENV_ERROR_INVALIDOPERATIONPARAMETERDEFAULT, [](CRecipe& f) {
					handle(f.type->AddEnumParameter("side", "Side", ""));
				});
				rejects("EnumConflict", "Reject conflicting labels for one option", LIBMCENV_ERROR_OPERATIONTYPEDEFINITIONMISMATCH, [](CRecipe& f) {
					f.parameter("axis")->AddEnumOption("x", "Other");
				});
				rejects("EnumBounds", "Reject the first index past the last option", LIBMCENV_ERROR_INVALIDOPERATIONENUMOPTIONINDEX, [](CRecipe& f) {
					std::string value, display;
					f.parameter("axis")->GetEnumOption(2, value, display);
				});
				rejects("NonEnumOption", "Reject adding options to a boolean", LIBMCENV_ERROR_OPERATIONTYPEDEFINITIONMISMATCH, [](CRecipe& f) {
					f.parameter("rapid")->AddEnumOption("on", "On");
				});
				rejects("ListLimit", "Reject zero capacity", LIBMCENV_ERROR_INVALIDPARAM, [](CRecipe& f) {
					handle(f.type->AddItemList("empty", "Empty", 0));
				});
				rejects("ListConflict", "Reject changed capacity on re-registration", LIBMCENV_ERROR_OPERATIONTYPEDEFINITIONMISMATCH, [](CRecipe& f) {
					handle(f.type->AddItemList("points", "Points", 3));
				});
				rejects("ListCollision", "Prevent shared list and parameter names", LIBMCENV_ERROR_INVALIDOPERATIONPARAMETERNAME, [](CRecipe& f) {
					handle(f.type->AddItemList("speed", "Speed", 1));
				});
				rejects("UnknownList", "Require a known item definition", LIBMCENV_ERROR_OPERATIONITEMLISTNOTFOUND, [](CRecipe& f) {
					handle(f.type->FindItemList("unknown", true));
				});
			}

			void editing()
			{
				check("SequenceMetadata", "Preserve sequence metadata and item values in XML", [this](CRecipe& f) {
					f.sequence->SetDisplayName("A & B");
					f.sequence->SetDescription("Trial <1>");
					f.sequence->SetContext("build");
					f.op->SetEnabled(false);
					f.op->SetComment("A & B");
					f.op->SetRawValue("speed", "20");
					handle(f.op->AddItem("points"))->SetRawValue("name", "a<b");
					auto copy = handle(f.sdk.ParseSequenceFromString(f.sequence->SerializeToXMLString()));
					auto op = handle(copy->GetOperation(0));
					assertTrue(copy->GetDisplayName() == "A & B" && copy->GetDescription() == "Trial <1>");
					assertTrue(copy->GetContext() == "build" && copy->GetBindingGroup() == "settings");
					assertTrue(copy->GetOrigin() == LibMCEnv::eOperationSequenceOrigin::String && copy->GetName() == "route");
					assertTrue(!op->IsEnabled() && op->GetUUID() == f.op->GetUUID() && op->GetComment() == "A & B");
					assertTrue(op->GetRawValue("speed") == "20" && handle(op->GetItem("points", 0))->GetRawValue("name") == "a<b");
				});
				check("DocumentRoundTrip", "Parse the SDK document using an absolute root path", [this](CRecipe& f) {
					auto doc = handle(f.sequence->SerializeToXMLDocument());
					auto parsed = handle(f.sdk.ParseSequenceFromXMLDocument(doc.get(), "/operationsequence/"));
					assertTrue(parsed->GetOrigin() == LibMCEnv::eOperationSequenceOrigin::Document);
					assertTrue(handle(parsed->GetOperation(0))->GetUUID() == f.op->GetUUID());
				});
				rejects("DocumentPath", "Reject an absent document node", LIBMCENV_ERROR_INVALIDOPERATIONSEQUENCEXML, [](CRecipe& f) {
					auto doc = handle(f.sequence->SerializeToXMLDocument());
					handle(f.sdk.ParseSequenceFromXMLDocument(doc.get(), "missing"));
				});
				rejects("MissingResource", "Report missing sequence resources", LIBMCENV_ERROR_RESOURCEENTRYNOTFOUND, [](CRecipe& f) {
					handle(f.sdk.ParseSequenceFromResource("missing.xml"));
				});
				rejects("MissingFactory", "Do not create a sequence from a missing factory resource", LIBMCENV_ERROR_RESOURCEENTRYNOTFOUND, [](CRecipe& f) {
					handle(f.sdk.EnsureSequenceFromResource("setup", "missing.xml"));
				});
				check("LegacyXML", "Read legacy process sequences and generate operation UUIDs", [this](CRecipe& f) {
					auto parsed = handle(f.sdk.ParseSequenceFromString("<processsequence xmlns=\"" AMC_OPERATIONSEQUENCE_LEGACYNAMESPACE
						"\" name=\"old\"><operation type=\"travel\"/></processsequence>"));
					assertTrue(parsed->GetName() == "old" && !handle(parsed->GetOperation(0))->GetUUID().empty());
				});
				rejects("InvalidName", "Reject a malformed sequence identifier", LIBMCENV_ERROR_INVALIDOPERATIONSEQUENCENAME, [](CRecipe& f) {
					handle(f.sdk.CreateSequence("bad name"));
				});
				check("Reorder", "Keep operation identity across inserts and moves", [this](CRecipe& f) {
					auto next = handle(f.sequence->InsertOperation(0, "travel"));
					assertTrue(f.op->GetIndex() == 1 && next->GetIndex() == 0);
					f.sequence->MoveOperation(f.op->GetUUID(), 0);
					assertTrue(handle(f.sequence->FindOperation(next->GetUUID(), true))->GetIndex() == 1);
					f.sequence->RemoveOperation(next->GetUUID());
					assertTrue(f.sequence->GetOperationCount() == 1 && !f.sequence->FindOperation(next->GetUUID(), false));
				});
				rejects("RemovedHandle", "Reject index queries through a detached operation", LIBMCENV_ERROR_OPERATIONNOTFOUND, [](CRecipe& f) {
					f.sequence->RemoveOperation(f.op->GetUUID());
					f.op->GetIndex();
				});
				rejects("InvalidInsert", "Reject insertion past the end", LIBMCENV_ERROR_INVALIDOPERATIONINDEX, [](CRecipe& f) {
					handle(f.sequence->InsertOperation(2, "travel"));
				});
				rejects("InvalidMove", "Do not move beyond the last position", LIBMCENV_ERROR_INVALIDOPERATIONINDEX, [](CRecipe& f) {
					f.sequence->MoveOperation(f.op->GetUUID(), 1);
				});
				rejects("InvalidIndex", "Reject reading the element after the last operation", LIBMCENV_ERROR_INVALIDOPERATIONINDEX, [](CRecipe& f) {
					handle(f.sequence->GetOperation(1));
				});
				rejects("MissingOperation", "Report unknown operation IDs in strict mode", LIBMCENV_ERROR_OPERATIONNOTFOUND, [](CRecipe& f) {
					handle(f.sequence->FindOperation(AMCCommon::CUtils::createUUID(), true));
				});
				check("OperationList", "Traverse operations in user-defined order", [this](CRecipe& f) {
					auto second = handle(f.sequence->AddOperation("travel"));
					auto list = handle(f.sequence->ListOperations());
					assertTrue(list->Count() == 2 && list->MoveNext());
					assertTrue(handle(list->GetCurrent())->GetUUID() == f.op->GetUUID());
					assertTrue(list->MoveNext() && handle(list->GetCurrent())->GetUUID() == second->GetUUID());
					assertTrue(handle(list->Clone())->Count() == 2 && list->MovePrevious());
				});
				check("RawValues", "Distinguish defaults, literals, references and formulas", [this](CRecipe& f) {
					assertTrue(f.op->GetValueKind("speed") == Kind::Default && !f.op->HasValue("speed"));
					f.op->SetRawValue("speed", "7");
					assertTrue(f.op->GetValueKind("speed") == Kind::Literal);
					f.op->SetRawValue("label", "$part");
					assertTrue(f.op->GetValueKind("label") == Kind::Reference);
					f.op->SetRawValue("speed", "$feed + 2");
					assertTrue(f.op->HasValue("speed") && f.op->GetValueKind("speed") == Kind::Formula);
					f.op->ClearValue("speed");
					assertFalse(f.op->HasValue("speed"));
				});
				rejects("ReservedValue", "Do not overwrite operation attributes with raw parameters", LIBMCENV_ERROR_INVALIDOPERATIONPARAMETERNAME, [](CRecipe& f) {
					f.op->SetRawValue("type", "other");
				});
				check("Items", "Retain surviving item values when deleting a preceding item", [this](CRecipe& f) {
					auto a = handle(f.op->AddItem("points"));
					auto b = handle(f.op->AddItem("points"));
					assertTrue(a->GetIndex() == 0 && b->GetIndex() == 1);
					a->SetRawValue("offset", "1.5");
					a->ClearValue("offset");
					assertFalse(a->HasValue("offset"));
					b->SetRawValue("name", "finish");
					f.op->RemoveItem("points", 0);
					assertTrue(f.op->GetItemCount("points") == 1 && handle(f.op->GetItem("points", 0))->GetRawValue("name") == "finish");
				});
				rejects("ItemCapacity", "Do not exceed the declared item limit", LIBMCENV_ERROR_OPERATIONITEMLISTFULL, [](CRecipe& f) {
					handle(f.op->AddItem("points"));
					handle(f.op->AddItem("points"));
					handle(f.op->AddItem("points"));
				});
				rejects("ItemBounds", "Reject reading an absent item", LIBMCENV_ERROR_INVALIDOPERATIONITEMINDEX, [](CRecipe& f) {
					handle(f.op->GetItem("points", 0));
				});
				rejects("ItemRemoval", "Reject removing an absent item", LIBMCENV_ERROR_INVALIDOPERATIONITEMINDEX, [](CRecipe& f) {
					f.op->RemoveItem("points", 0);
				});
				rejects("ItemName", "Reject adding items to an undeclared list", LIBMCENV_ERROR_OPERATIONITEMLISTNOTFOUND, [](CRecipe& f) {
					handle(f.op->AddItem("missing"));
				});
				check("ItemLifetime", "Keep returned items alive across parent handle release", [this](CRecipe& f) {
					auto item = handle(f.op->AddItem("points"));
					item->SetRawValue("index", "5");
					f.op.reset();
					f.sequence.reset();
					assertTrue(item->GetRawValue("index") == "5");
				});

				const std::string duplicate = R"(<operation uuid="12345678-1234-1234-1234-123456789abc" type="travel"/>)";
				auto malformed = [this](const std::string& name, const std::string& xml) {
					rejects(name, "Reject invalid sequence XML in " + name, LIBMCENV_ERROR_INVALIDOPERATIONSEQUENCEXML, [xml](CRecipe& f) {
						handle(f.sdk.ParseSequenceFromString(xml));
					});
				};
				malformed("TruncatedXML", "<operationsequence>");
				malformed("UnknownRoot", "<other/>");
				malformed("UnknownNamespace", R"(<operationsequence xmlns="urn:unsupported"/>)");
				const std::string root = "<operationsequence xmlns=\"" AMC_OPERATIONSEQUENCE_NAMESPACE "\">";
				malformed("UnknownElement", root + "<unknown/></operationsequence>");
				malformed("MissingType", root + "<operation/></operationsequence>");
				malformed("InvalidUUID", root + R"(<operation type="travel" uuid="bad"/></operationsequence>)");
				malformed("DuplicateUUID", root + duplicate + duplicate + "</operationsequence>");
				malformed("InvalidEnabled", root + R"(<operation type="travel" enabled="sometimes"/></operationsequence>)");
				check("ResourceFactory", "Load a packaged recipe and preserve edits when ensuring the default again", [this](CRecipe& f) {
					AMCCommon::CImportStream_Native stream(AMC_TEST_RECIPE_PACKAGE);
					auto package = AMC::CResourcePackage::makeFromStream(&stream, "recipes", "http://schemas.autodesk.com/amc/resourcepackage/2020/07");
					COperationSequenceHandler sdk(f.registry, true, package, AMC::eOperationSequenceOrigin::Code);
					auto draft = handle(sdk.ParseSequenceFromResource("route"));
					assertTrue(handle(draft->GetOperation(0))->GetRawValue("speed") == "17" && !draft->IsPublished());
					auto first = handle(sdk.EnsureSequenceFromResource("route", "route"));
					auto edit = handle(first->CreateWorkingCopy());
					edit->SetDescription("operator");
					handle(sdk.PublishSequence(edit.get(), "", false));
					auto latest = handle(sdk.EnsureSequenceFromResource("route", "route"));
					assertTrue(latest->GetRevision() == 2 && latest->GetDescription() == "operator");
					assertTrue(f.registry->createFactoryDefault("route")->getDescription().empty());
				});
			}

			void validation()
			{
				check("RequiredValue", "Give the operation ID and parameter name for missing required input", [this](CRecipe& f) {
					f.parameter("speed")->SetRequired(true);
					auto result = handle(f.sdk.ValidateSequence(f.sequence.get()));
					assertFalse(result->IsValid());
					assertTrue(result->GetIssueCount() == 1);
					Severity severity;
					std::string id, field, message;
					result->GetIssue(0, severity, id, field, message);
					assertTrue(severity == Severity::Error && id == f.op->GetUUID() && field == "speed" && !message.empty());
					f.op->SetRawValue("speed", "0");
					assertTrue(f.sequence->IsValid() && !result->IsValid());
				});
				check("OptionalValue", "Permit missing optional parameters without reporting issues", [this](CRecipe& f) {
					auto result = handle(f.sequence->GetValidationResult());
					assertTrue(result->IsValid() && result->GetIssueCount() == 0);
				});
				check("UnknownField", "Identify undeclared fields on operations and items", [this](CRecipe& f) {
					f.op->SetRawValue("other", "x");
					handle(f.op->AddItem("points"))->SetRawValue("unknown", "bad");
					assertTrue(handle(f.sequence->GetValidationResult())->GetIssueCount() == 2);
				});
				check("ItemRequired", "Validate mandatory item fields separately", [this](CRecipe& f) {
					auto points = handle(f.type->FindItemList("points", true));
					handle(points->FindParameter("name", true))->SetRequired(true);
					auto item = handle(f.op->AddItem("points"));
					assertFalse(f.sequence->IsValid());
					item->SetRawValue("name", "start");
					assertTrue(f.sequence->IsValid());
				});
				check("LiteralOnly", "Enforce the chosen expression mode", [this](CRecipe& f) {
					auto speed = f.parameter("speed");
					speed->SetExpressionMode(Mode::LiteralOnly);
					assertTrue(speed->GetExpressionMode() == Mode::LiteralOnly);
					f.op->SetRawValue("speed", "$feed");
					assertFalse(f.sequence->IsValid());
					speed->SetExpressionMode(Mode::LiteralOrReference);
					assertTrue(f.sequence->IsValid());
				});
				check("InvalidFormula", "Reject a broken numeric expression", [this](CRecipe& f) {
					f.op->SetRawValue("height", "(2+");
					assertFalse(f.sequence->IsValid());
				});
				check("MissingReference", "Reject unknown text and numeric bindings", [this](CRecipe& f) {
					f.op->SetRawValue("label", "$missing");
					f.op->SetRawValue("speed", "$bad");
					assertTrue(handle(f.sequence->GetValidationResult())->GetIssueCount() == 2);
				});
				check("UnboundFormula", "A referenced numeric parameter needs a group", [this](CRecipe& f) {
					f.sequence->SetBindingGroup("");
					f.op->SetRawValue("speed", "$feed");
					assertFalse(f.sequence->IsValid());
				});
				check("EnumValidation", "Only declared enum options pass validation", [this](CRecipe& f) {
					f.op->SetRawValue("axis", "z");
					assertFalse(f.sequence->IsValid());
					f.op->SetRawValue("axis", "y");
					assertTrue(f.sequence->IsValid());
				});
				check("EnumWithoutOptions", "Report defaults which have no matching enum option", [this](CRecipe& f) {
					handle(f.type->AddEnumParameter("side", "Side", "top"));
					assertFalse(f.sequence->IsValid());
				});
				rejects("IssueBounds", "Require a valid issue index", LIBMCENV_ERROR_INVALIDOPERATIONSEQUENCEISSUEINDEX, [](CRecipe& f) {
					Severity severity;
					std::string id, field, message;
					handle(f.sequence->GetValidationResult())->GetIssue(0, severity, id, field, message);
				});
				check("RangeWarning", "Warn on both range violations and clamp at dispatch", [this](CRecipe& f) {
					f.op->SetRawValue("speed", "110");
					f.op->SetRawValue("height", "-4");
					auto result = handle(f.sequence->GetValidationResult());
					assertTrue(result->IsValid() && result->GetIssueCount() == 2);
					Severity severity;
					std::string id, field, message;
					result->GetIssue(0, severity, id, field, message);
					assertTrue(severity == Severity::Warning && id == f.op->GetUUID());
					auto step = handle(f.start()->DispatchNextOperation());
					assertTrue(step->GetIntegerValue("speed") == 100 && step->GetDoubleValue("height") == 0);
				});
			}

			void publication()
			{
				check("Publication", "Expose revision identity and metadata through the catalog", [this](CRecipe& f) {
					auto user = AMCCommon::CUtils::createUUID();
					auto first = handle(f.sdk.PublishSequence(f.sequence.get(), user, false));
					assertTrue(first->GetUserUUID() == user && !first->GetTimestamp().empty());
					assertTrue(first->IsPublished() && first->GetRevision() == 1 && f.sdk.HasSequence("route"));
					auto list = handle(f.reader.ListSequences());
					assertTrue(list->Count() == 1 && list->MoveNext());
					assertTrue(handle(list->GetCurrent())->GetRevisionUUID() == first->GetRevisionUUID());
					assertTrue(handle(list->Clone())->Count() == 1);
				});
				rejects("PublishedOperation", "Make published operations immutable", LIBMCENV_ERROR_OPERATIONSEQUENCEISPUBLISHED, [](CRecipe& f) {
					handle(f.publish()->GetOperation(0))->SetComment("edit");
				});
				rejects("PublishedItem", "Make published item values immutable", LIBMCENV_ERROR_OPERATIONSEQUENCEISPUBLISHED, [](CRecipe& f) {
					handle(f.op->AddItem("points"));
					auto op = handle(f.publish()->GetOperation(0));
					handle(op->GetItem("points", 0))->SetRawValue("name", "edit");
				});
				rejects("Republish", "Require an editable copy even with overwrite", LIBMCENV_ERROR_OPERATIONSEQUENCEISPUBLISHED, [](CRecipe& f) {
					auto first = f.publish();
					handle(f.sdk.PublishSequence(first.get(), "", true));
				});
				rejects("PublishInvalid", "Reject unknown enum options at publication", LIBMCENV_ERROR_OPERATIONSEQUENCEVALIDATIONFAILED, [](CRecipe& f) {
					f.op->SetRawValue("axis", "z");
					f.publish();
				});
				check("WorkingCopy", "Keep item changes isolated until publication", [this](CRecipe& f) {
					handle(f.op->AddItem("points"))->SetRawValue("index", "1");
					auto original = f.publish();
					auto draft = handle(handle(f.reader.GetSequence("route"))->CreateWorkingCopy());
					assertTrue(!draft->IsPublished() && draft->GetRevision() == 1);
					auto changed = handle(draft->GetOperation(0));
					handle(changed->GetItem("points", 0))->SetRawValue("index", "2");
					auto first = handle(original->GetOperation(0));
					assertTrue(handle(first->GetItem("points", 0))->GetRawValue("index") == "1");
					auto second = handle(f.reader.PublishSequence(draft.get(), "", false));
					assertTrue(second->GetOrigin() == LibMCEnv::eOperationSequenceOrigin::Editor && second->GetRevision() == 2);
				});
				check("History", "Resolve historical sequence identity by name and UUID", [this](CRecipe& f) {
					auto first = f.publish();
					auto next = handle(first->CreateWorkingCopy());
					next->SetDescription("revision two");
					auto second = handle(f.sdk.PublishSequence(next.get(), "", false));
					auto revisions = handle(f.sdk.ListSequenceRevisions("route"));
					assertTrue(revisions->Count() == 2 && revisions->MoveNext());
					assertTrue(handle(revisions->GetCurrent())->GetRevision() == 2);
					assertTrue(handle(f.sdk.GetSequenceRevision("route", 1))->GetRevisionUUID() == first->GetRevisionUUID());
					assertTrue(handle(f.sdk.FindSequenceRevisionByUUID(second->GetRevisionUUID(), true))->GetDescription() == "revision two");
				});
				rejects("StalePublish", "Reject a stale base revision", LIBMCENV_ERROR_OPERATIONSEQUENCEREVISIONCONFLICT, [](CRecipe& f) {
					f.publish();
					f.publish();
				});
				check("Overwrite", "Allow an explicit overwrite while preserving the previous revision", [this](CRecipe& f) {
					auto first = f.publish();
					f.sequence->SetDescription("override");
					auto next = handle(f.sdk.PublishSequence(f.sequence.get(), "", true));
					assertTrue(next->GetRevision() == 2 && first->GetDescription().empty());
				});
				rejects("MissingRevision", "Report a missing revision", LIBMCENV_ERROR_OPERATIONSEQUENCENOTFOUND, [](CRecipe& f) {
					f.publish();
					handle(f.sdk.GetSequenceRevision("route", 2));
				});
				check("RevisionLookup", "Optional revision lookup can miss", [this](CRecipe& f) {
					f.publish();
					assertTrue(!f.sdk.FindSequenceRevisionByUUID(AMCCommon::CUtils::createUUID(), false));
				});
				rejects("MissingSequence", "Report unknown names", LIBMCENV_ERROR_OPERATIONSEQUENCENOTFOUND, [](CRecipe& f) {
					handle(f.sdk.GetSequence("absent"));
				});
				rejects("MissingHistory", "Reject revision listing for unknown names", LIBMCENV_ERROR_OPERATIONSEQUENCENOTFOUND, [](CRecipe& f) {
					handle(f.sdk.ListSequenceRevisions("absent"));
				});
			}

			void execution()
			{
				check("Dispatcher", "Verify transitions in both directions", [this](CRecipe& f) {
					f.sdk.ValidateDispatcherTransitions("dispatch");
					assertTrue(f.registry->hasTransition("move", "dispatch"));
				});
				rejects("DispatcherMissing", "Detect absent return and forward transitions", LIBMCENV_ERROR_OPERATIONDISPATCHERTRANSITIONMISSING, [](CRecipe& f) {
					f.sdk.ValidateDispatcherTransitions("idle");
				});
				check("StatusGroup", "Mirror dispatch values and one-based operation progress", [this](CRecipe& f) {
					f.settings->addNewIntParameter("currentoperation", "Step", 0);
					f.settings->addNewStringParameter("currentsequence", "Sequence", "");
					f.settings->addNewIntParameter("opspeed", "Speed", 0);
					f.sdk.SetStatusParameterGroup("settings", "op");
					auto run = f.start();
					handle(run->DispatchNextOperation());
					assertTrue(f.settings->getIntParameterValueByName("currentoperation") == 1);
					assertTrue(f.settings->getParameterValueByName("currentsequence") == "route");
					assertTrue(f.settings->getIntParameterValueByName("opspeed") == 2);
				});
				rejects("UnknownStatusGroup", "Reject missing status parameter groups", LIBMCENV_ERROR_PARAMETERGROUPNOTFOUND, [](CRecipe& f) {
					f.sdk.SetStatusParameterGroup("missing", "op");
				});
				check("DispatchMetadata", "Carry the execution identity and target through dispatch", [this](CRecipe& f) {
					f.op->SetComment("approach");
					auto run = f.start();
					assertTrue(run->GetName() == "cycle" && run->GetReturnState() == "dispatch" && run->GetBindingGroup() == "settings");
					auto step = handle(run->DispatchNextOperation());
					assertTrue(step->GetUUID() == f.op->GetUUID() && step->GetTypeName() == "travel" && step->GetIndex() == 0);
					assertTrue(step->GetExecutionName() == "cycle" && step->GetSequenceName() == "route" && step->GetRevision() == 1);
					assertTrue(step->GetTargetState() == "move" && step->GetReturnState() == "dispatch" && step->GetComment() == "approach");
				});
				check("DispatchDefaults", "Resolve typed defaults without marking them explicit", [this](CRecipe& f) {
					auto step = handle(f.start()->DispatchNextOperation());
					assertFalse(step->HasExplicitValue("speed"));
					assertTrue(step->GetStringValue("axis") == "x" && step->GetIntegerValue("speed") == 2);
					assertTrue(step->GetDoubleValue("height") == 1.5 && !step->GetBoolValue("rapid"));
				});
				check("DispatchItems", "Resolve typed point list values", [this](CRecipe& f) {
					auto item = handle(f.op->AddItem("points"));
					item->SetRawValue("index", "3");
					item->SetRawValue("name", "home");
					item->SetRawValue("offset", "-1.5");
					item->SetRawValue("stop", "true");
					auto step = handle(f.start()->DispatchNextOperation());
					assertTrue(step->GetItemCount("points") == 1 && step->GetItemStringValue("points", 0, "name") == "home");
					assertTrue(step->GetItemIntegerValue("points", 0, "index") == 3 && step->GetItemDoubleValue("points", 0, "offset") == -1.5);
					assertTrue(step->GetItemBoolValue("points", 0, "stop"));
				});
				rejects("DispatchBounds", "Reject reading beyond the last point", LIBMCENV_ERROR_INVALIDOPERATIONITEMINDEX, [](CRecipe& f) {
					handle(f.start()->DispatchNextOperation())->GetItemStringValue("points", 0, "name");
				});
				rejects("DispatchType", "Reject a numeric read of a string", LIBMCENV_ERROR_OPERATIONVALUETYPEMISMATCH, [](CRecipe& f) {
					handle(f.start()->DispatchNextOperation())->GetIntegerValue("label");
				});
				rejects("DispatchUnknown", "Reject reading an undefined field", LIBMCENV_ERROR_OPERATIONPARAMETERNOTFOUND, [](CRecipe& f) {
					handle(f.start()->DispatchNextOperation())->GetStringValue("unknown");
				});
				check("Reevaluation", "Reevaluate live bindings without mutating dispatched snapshots", [this](CRecipe& f) {
					f.op->SetRawValue("speed", "$feed + 2");
					f.op->SetRawValue("height", "$feed");
					f.op->SetRawValue("label", "$part");
					auto step = handle(f.start()->DispatchNextOperation());
					assertTrue(step->HasExplicitValue("speed") && step->GetStringValue("label") == "rotor");
					f.settings->setIntParameterValueByName("feed", 6);
					assertTrue(step->GetIntegerValue("speed") == 6 && step->ReevaluateIntegerValue("speed") == 8);
					assertTrue(step->GetDoubleValue("height") == 4 && step->ReevaluateDoubleValue("height") == 6);
				});
				check("SkipDisabled", "Skip disabled operations and report completion repeatedly", [this](CRecipe& f) {
					f.op->SetEnabled(false);
					auto second = handle(f.sequence->AddOperation("travel"));
					auto run = f.start();
					assertTrue(handle(run->DispatchNextOperation())->GetUUID() == second->GetUUID());
					assertTrue(run->GetNextOperationIndex() == 2 && !run->DispatchNextOperation());
					assertTrue(run->GetStatus() == Status::Completed && !run->DispatchNextOperation());
				});
				check("Restart", "Restart a failed step from the beginning with another iteration", [this](CRecipe& f) {
					auto run = f.start();
					auto count = run->GetIterationCount();
					handle(run->DispatchNextOperation())->MarkFailed("limit");
					assertTrue(run->GetStatus() == Status::Failed);
					run->Restart();
					assertTrue(run->GetIterationCount() == count + 1 && run->GetStatus() == Status::Running);
					assertTrue(handle(run->DispatchNextOperation())->GetIndex() == 0);
				});
				rejects("Abort", "Reject dispatch after cancellation", LIBMCENV_ERROR_OPERATIONSEQUENCEEXECUTIONNOTRUNNING, [](CRecipe& f) {
					auto run = f.start();
					run->Abort("cancelled");
					handle(run->DispatchNextOperation());
				});
				check("Replacement", "Abort the old execution when reusing its name", [this](CRecipe& f) {
					auto run = f.start();
					auto replacement = f.registry->startExecution("cycle", "route", "", "dispatch");
					assertTrue(run->GetStatus() == Status::Aborted && f.registry->findExecution("cycle", true) == replacement);
				});
				check("ExecutionRevision", "Keep an active run on its starting revision", [this](CRecipe& f) {
					auto run = f.start();
					auto draft = handle(handle(run->GetSequence())->CreateWorkingCopy());
					handle(draft->GetOperation(0))->SetRawValue("speed", "9");
					auto newer = handle(f.sdk.PublishSequence(draft.get(), "", false));
					auto step = handle(run->DispatchNextOperation());
					assertTrue(newer->GetRevision() == 2 && step->GetRevision() == 1 && step->GetIntegerValue("speed") == 2);
				});
				rejects("InvalidBinding", "Reject rebinding to an unknown group", LIBMCENV_ERROR_PARAMETERGROUPNOTFOUND, [](CRecipe& f) {
					f.start()->SetBindingGroup("missing");
				});
			}

		public:
			std::string getTestGroupName() override { return "OperationSDK"; }

			void registerTests() override
			{
				definitions();
				editing();
				validation();
				publication();
				execution();
			}
		};
	}
}

void AMCUnitTest::CUnitTests::registerOperationSDKTests()
{
	registerTestGroup(std::make_shared<COperationSDKTests>());
}
