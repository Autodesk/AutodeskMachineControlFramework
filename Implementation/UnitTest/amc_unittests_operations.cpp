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
#include "libmcenv_operationsequence.hpp"
#include "libmcenv_interfaceexception.hpp"

#include <future>

namespace AMCUnitTest {

	using Origin = AMC::eOperationSequenceOrigin;

	struct COperationFixture {
		AMCCommon::PChrono clock = std::make_shared<AMCCommon::CChrono>();
		std::shared_ptr<CRecordingLogger> logger = std::make_shared<CRecordingLogger>(clock);
		AMC::PStateMachineData data = std::make_shared<AMC::CStateMachineData>();
		LibMCData::PDataModel model;
		LibMCData::POperationSequenceStore store;
		AMC::POperationSequenceRegistry registry;

		explicit COperationFixture(LibMCData::PDataModel dataModel = nullptr)
			: model(dataModel), store(model ? model->CreateOperationSequenceStore() : nullptr)
		{
			auto parameters = std::make_shared<AMC::CParameterHandler>("Controller", clock, data->getFrontendChangeCounter());
			parameters->addGroup("settings", "Settings");
			data->registerParameterHandler("controller", parameters, clock);
			registry = createRegistry();
		}

		AMC::POperationSequenceRegistry createRegistry()
		{
			auto result = std::make_shared<AMC::COperationSequenceRegistry>("controller", data, logger, store, clock);
			result->registerState("move", {});
			auto type = result->registerOperationType("travel", "move");
			type->setAllowedContexts("build");
			type->addItemList("points", "Points", 1)->addIntegerParameter("position", "Position", 0, 0, 100);
			return result;
		}

		AMC::POperationSequence draft(const std::string& type = "travel")
		{
			auto sequence = registry->createSequence("path");
			sequence->setBindingGroup("settings");
			sequence->setContext("build");
			auto op = sequence->insertOperation(0, type, "");
			op->addItem("points")->values().setValue("position", "12");
			return sequence;
		}
	};

	class COperationTests : public CBehaviorTests {
	public:
		std::string getTestGroupName() override { return "OperationRevisions"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("Validation", "Identify invalid sequence and operation fields before publishing", mandatory, [this]() { validation(); });
			registerTest("ConcurrentEdits", "Only one edit from a shared base wins without explicit overwrite", mandatory, [this]() { concurrentEdits(); });
			registerTest("PublishedSnapshot", "Published revisions and nested values are isolated from working copies", mandatory, [this]() { publishedSnapshot(); });
			registerTest("StoreFailure", "A competing database write must not advance the local cache", mandatory, [this]() { storeFailure(); });
			registerTest("ReopenHistory", "Recover history and reject reused revision UUIDs after restart", mandatory, [this]() { reopenHistory(); });
			registerTest("FactoryRecovery", "Replace an invalid stored sequence while preserving its history", mandatory, [this]() { factoryRecovery(); });
		}

	private:
		void validation()
		{
			COperationFixture f;
			auto valid = f.draft();
			assertTrue(f.registry->validateSequence(valid)->getIssueCount() == 0);
			auto reject = [&](AMC::POperationSequence draft, const std::string& field, bool operation, LibMCResult error) {
				auto result = f.registry->validateSequence(draft);
				assertFalse(result->isValid(), field);
				assertTrue(result->getIssueCount() == 1, result->getSummary(true));
				auto& issue = result->getIssue(0);
				assertTrue(issue.m_sParameterName == field, issue.m_sMessage);
				assertTrue(issue.m_sOperationUUID == (operation ? draft->getOperation(0)->getUUID() : ""), field);
				expectError(error, [&]() { f.registry->publishSequence(draft, "", false); });
				assertFalse(f.registry->hasSequence("path"));
			};
			const auto invalid = LIBMC_ERROR_OPERATIONSEQUENCEVALIDATIONFAILED;
			auto draft = f.draft();
			draft->setName("invalid name");
			reject(draft, "name", false, LIBMC_ERROR_INVALIDOPERATIONSEQUENCENAME);
			reject(f.draft("removed"), "type", true, invalid);
			draft = f.draft();
			draft->setContext("maintenance");
			reject(draft, "type", true, invalid);
			draft->setContext("");
			auto warning = f.registry->validateSequence(draft);
			assertTrue(warning->isValid() && warning->getIssueCount() == 1);
			assertTrue(warning->getIssue(0).m_Severity == AMC::eOperationSequenceIssueSeverity::Warning);
			draft = f.draft();
			draft->setBindingGroup("missing");
			reject(draft, "bindinggroup", false, invalid);
			draft = f.draft();
			draft->getOperation(0)->addItem("points");
			reject(draft, "points", true, invalid);
			assertTrue(f.registry->publishSequence(valid, "", false)->getRevision() == 1);
		}

		void concurrentEdits()
		{
			CTemporaryDatabase database;
			COperationFixture f(database.open());
			auto original = f.registry->publishSequence(f.draft(), "", false);
			auto first = original->createWorkingCopy(Origin::Code);
			auto second = original->createWorkingCopy(Origin::Code);
			first->setDescription("first");
			second->setDescription("second");
			auto publish = [&](AMC::POperationSequence edit) {
				try {
					return f.registry->publishSequence(edit, "", false);
				}
				catch (ELibMCInterfaceException& error) {
					if (error.getErrorCode() != LIBMC_ERROR_OPERATIONSEQUENCEREVISIONCONFLICT)
						throw;
					return AMC::POperationSequence();
				}
			};
			auto pending = std::async(std::launch::async, publish, first);
			auto b = publish(second);
			auto a = pending.get();
			assertTrue(bool(a) != bool(b), "Expected one conflict and one successful publish");
			auto winner = a ? a : b;
			auto stale = a ? second : first;
			assertTrue(winner->getRevision() == 2 && f.registry->getSequence("path") == winner);
			assertTrue(winner->getDescription() != stale->getDescription());
			auto overwrite = f.registry->publishSequence(stale, "", true);
			assertTrue(overwrite->getDescription() == stale->getDescription());
			assertTrue(overwrite->getRevision() == 3);
			auto history = f.registry->listSequenceRevisions("path");
			assertTrue(history == std::vector<AMC::POperationSequence>({overwrite, winner, original}));
		}

		void publishedSnapshot()
		{
			COperationFixture f;
			auto draft = f.draft();
			auto published = f.registry->publishSequence(draft, "", false);
			auto xml = published->serializeToXMLString();
			draft->getOperation(0)->getItem("points", 0)->values().setValue("position", "42");
			auto copy = published->createWorkingCopy(Origin::Code);
			copy->getOperation(0)->setComment("new comment");
			assertTrue(xml != draft->serializeToXMLString());
			expectError(LIBMC_ERROR_OPERATIONSEQUENCEISPUBLISHED, [&]() { published->setDescription("changed"); });
			expectError(LIBMC_ERROR_OPERATIONSEQUENCEISPUBLISHED, [&]() { published->removeOperation(published->getOperation(0)->getUUID()); });
			LibMCEnv::Impl::COperation operation(published->getOperation(0), published, f.registry);
			try {
				operation.SetComment("forbidden");
				assertTrue(false, "Plugin modified a published operation");
			}
			catch (ELibMCEnvInterfaceException& error) {
				assertTrue(error.getErrorCode() == LIBMCENV_ERROR_OPERATIONSEQUENCEISPUBLISHED);
			}
			assertTrue(published->serializeToXMLString() == xml);
			assertTrue(published->getOperation(0)->getComment().empty());
		}

		void storeFailure()
		{
			CTemporaryDatabase database;
			COperationFixture f(database.open());
			auto one = f.registry->publishSequence(f.draft(), "", false);
			// A second registry advances SQLite independently. The first writer's
			// local base is still valid, so the duplicate reaches StoreRevision.
			auto competing = f.createRegistry();
			competing->loadFromStore();
			auto edit = one->createWorkingCopy(Origin::Code);
			edit->setDescription("stored");
			auto two = competing->publishSequence(edit, "", false);
			edit->setDescription("rejected");
			expectError(LIBMC_ERROR_OPERATIONSEQUENCESTORAGEFAILED, [&]() { f.registry->publishSequence(edit, "", false); });
			assertTrue(f.registry->getLatestRevisionNumber("path") == 1);
			assertTrue(f.registry->getSequence("path") == one);
			assertTrue(f.registry->getSequenceRevision("path", 1) == one);
			auto stored = f.registry->getSequenceRevision("path", 2);
			assertTrue(stored->getRevisionUUID() == two->getRevisionUUID());
			assertTrue(stored->getDescription() == "stored");
			f.registry->loadFromStore();
			assertTrue(f.registry->publishSequence(stored->createWorkingCopy(Origin::Code), "", false)->getRevision() == 3);
		}

		void reopenHistory()
		{
			CTemporaryDatabase database;
			std::string id, xml;
			{
				COperationFixture f(database.open());
				auto one = f.registry->publishSequence(f.draft(), "", false);
				id = one->getRevisionUUID();
				xml = one->serializeToXMLString();
				auto edit = one->createWorkingCopy(Origin::Code);
				edit->setDescription("second");
				f.registry->publishSequence(edit, "", false);
			}
			COperationFixture f(database.open());
			f.registry->loadFromStore();
			assertTrue(f.registry->getSequence("path")->getDescription() == "second");
			auto restored = f.registry->findSequenceRevisionByUUID(id, true);
			assertTrue(restored->getRevision() == 1 && restored->serializeToXMLString() == xml);
			assertTrue(f.registry->getSequenceRevision("path", 1) == restored);
			try {
				f.store->StoreRevision(id, "controller", "path", 3, uint32_t(Origin::Code), xml, "", 1700000000000000ULL);
				assertTrue(false, "Reused revision UUID accepted");
			}
			catch (const LibMCData::ELibMCDataException& error) {
				assertTrue(error.getErrorCode() == LIBMCDATA_ERROR_OPERATIONSEQUENCEREVISIONEXISTS);
			}
			assertTrue(f.store->GetLatestRevisionNumber("controller", "path") == 2);
			assertTrue(f.registry->listSequenceRevisions("path").size() == 2);
		}

		void factoryRecovery()
		{
			CTemporaryDatabase database;
			auto id = AMCCommon::CUtils::createUUID();
			{
				COperationFixture f(database.open());
				f.store->StoreRevision(id, "controller", "path", 1, uint32_t(Origin::Code),
					f.draft("obsolete")->serializeToXMLString(), "", 1700000000000000ULL);
			}
			COperationFixture f(database.open());
			f.registry->loadFromStore();
			auto factory = f.draft()->serializeToXMLString();
			auto replacement = f.registry->ensureSequence("path", "default.xml", factory);
			assertTrue(replacement->getRevision() == 2 && replacement->getOrigin() == Origin::Resource);
			assertTrue(replacement->getOperation(0)->getTypeName() == "travel");
			assertTrue(!f.logger->warnings.empty());
			assertTrue(f.registry->findSequenceRevisionByUUID(id, true)->getOperation(0)->getTypeName() == "obsolete");
			assertTrue(f.registry->ensureSequence("path", "default.xml", factory) == replacement);
			assertTrue(f.store->GetLatestRevisionNumber("controller", "path") == 2);
		}
	};
}

void AMCUnitTest::CUnitTests::registerOperationTests()
{
	registerTestGroup(std::make_shared<COperationTests>());
}
