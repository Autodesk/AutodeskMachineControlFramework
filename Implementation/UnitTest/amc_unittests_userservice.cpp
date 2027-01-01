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

#include "amc_accesscontrol.hpp"
#include "amc_accessrole.hpp"
#include "amc_unittests_manualclock.hpp"
#include "amc_api_handler_users.hpp"
#include "amc_statemachinedata.hpp"
#include "amc_ui_frontenddefinition.hpp"

namespace AMCUnitTest {

	struct CUserFixture : public CSystemFixture {
		std::shared_ptr<CManualClock> timer;
		const std::string passwordHash = std::string(64, 'b');
		LibMCData::PLoginHandler login = model->CreateLoginHandler();
		AMC::PAPISessionHandler sessions = std::make_shared<AMC::CAPISessionHandler>(clock, model);
		AMC::PUIFrontendDefinition frontend = std::make_shared<AMC::CUIFrontendDefinition>(
			clock, system->stateMachineData()->getFrontendChangeCounter());
		AMC::PUserManagementService service = std::make_shared<AMC::CUserManagementService>(system, sessions);
		AMC::PUserManagementPolicy policy = system->accessControl()->getUserManagementPolicy();
		AMC::PUserInformation manager, operatorUser;

		explicit CUserFixture(std::shared_ptr<CManualClock> source = std::make_shared<CManualClock>())
			: CSystemFixture(source), timer(source)
		{
			using Capability = AMC::eUserManagementCapability;
			auto access = system->accessControl();
			AMC::CLanguageString label("", "Test");
			auto manage = access->addPermission("manage", label, label);
			auto configure = access->addPermission("configure", label, label);
			access->addRole("operator", label, label);
			access->addRole("manager", label, label)->addPermission(manage);
			auto admin = access->addRole("admin", label, label);
			admin->addPermission(manage);
			admin->addPermission(configure);
			access->setDefaultRole("operator");
			for (auto capability : {Capability::EditDetails, Capability::AssignRole, Capability::DeleteUser, Capability::ManageSessions})
				policy->setCapability(capability, true, "manage");
			policy->setCapability(Capability::EditOwnProfile, true, "");
			policy->setGuardPermission("manage");
			policy->setMinimumManagers(1);
			manager = seed("alice", "manager");
			operatorUser = seed("bob", "operator");
		}

		AMC::PUserInformation seed(const std::string& name, const std::string& role)
		{
			auto id = login->CreateUser(name, role, std::string(64, 'a'), passwordHash, name);
			return std::make_shared<AMC::CUserInformation>(id, name, name, role, "");
		}

		AMC::CUserManagementUser stored(AMC::PUserInformation user)
		{
			AMC::CUserManagementUser result;
			result.m_sUUID = user->getUUID();
			login->GetUserPropertiesByUUID(result.m_sUUID, result.m_sLogin, result.m_sDescription,
				result.m_sRoleIdentifier, result.m_sLanguageIdentifier);
			return result;
		}

		void changeRole(AMC::PUserInformation caller, AMC::PUserInformation target, const std::string& role)
		{
			service->updateUser(caller, target->getUUID(), true, "edited", false, "", true, role);
		}

		std::string startSession(AMC::PUserInformation user, bool authorize = true)
		{
			auto session = sessions->createNewAuthenticationSession(frontend);
			auto id = session->getSessionUUID();
			sessions->setUserDetailsForSession(id, user->getLogin(), passwordHash, user->getUUID(),
				user->getDescription(), user->getRoleIdentifier(), "");
			if (authorize) {
				std::string clientKey(64, 'c');
				auto keyHash = AMCCommon::CUtils::calculateSHA256FromString(clientKey + passwordHash);
				auto proof = AMCCommon::CUtils::calculateSHA256FromString(session->getSessionKey() + keyHash);
				sessions->authorizeSession(id, proof, clientKey);
			}
			return id;
		}

		AMC::PAPIAuth authenticate(AMC::PUserInformation user)
		{
			auto id = startSession(user);
			std::string json = "{\"session\":\"" + id + "\",\"token\":\"" + sessions->getSessionToken(id) + "\"}";
			return sessions->createAuthentication(json, clock);
		}
	};

	class CUserServiceTests : public CBehaviorTests {
	public:
		std::string getTestGroupName() override { return "UserService"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("RolePermissions", "Reject missing capabilities and escalation without partial writes", mandatory, [this]() { rolePermissions(); });
			registerTest("SelfService", "Allow profile edits but refuse self-demotion and deletion", mandatory, [this]() { selfService(); });
			registerTest("MinimumManagers", "Protect the configured minimum and revoke sessions on demotion", mandatory, [this]() { minimumManagers(); });
			registerTest("LastManager", "Do not count inactive accounts toward the last manager guard", mandatory, [this]() {
				CUserFixture f;
				// An in-flight request can still carry the caller's previous role.
				auto former = f.seed("former", "manager");
				f.login->DeactivateUserByUUID(former->getUUID());
				expectError(LIBMC_ERROR_LASTUSERMANAGER, [&]() { f.service->deleteUser(former, f.manager->getUUID()); });
				assertTrue(f.login->UserExists("alice"));
				assertTrue(f.stored(f.manager).m_sRoleIdentifier == "manager");
			});
			registerTest("UsersHandler", "Check delete requests through the users API and SQLite", mandatory, [this]() { usersHandler(); });
			registerTest("SessionExpiry", "Check both timeout boundaries without sleeping", mandatory, [this]() { sessionExpiry(); });
			registerTest("RefreshActivity", "Refresh starts a new inactivity interval", mandatory, [this]() { refreshActivity(); });
			registerTest("RevokeSessions", "Revoke pending and authorized sessions only for the target", mandatory, [this]() { revokeSessions(); });
		}

	private:
		void rolePermissions()
		{
			CUserFixture f;
			auto admin = f.seed("rootuser", "admin");
			auto peer = f.seed("peer", "operator");
			expectError(LIBMC_ERROR_USERMANAGEMENTNOTPERMITTED, [&]() { f.changeRole(f.operatorUser, peer, "manager"); });
			expectError(LIBMC_ERROR_ROLENOTASSIGNABLE, [&]() { f.changeRole(f.manager, admin, "operator"); });
			expectError(LIBMC_ERROR_ROLENOTASSIGNABLE, [&]() { f.changeRole(f.manager, peer, "admin"); });
			assertTrue(f.stored(admin).m_sRoleIdentifier == "admin");
			assertTrue(f.stored(peer).m_sRoleIdentifier == "operator");
			assertTrue(f.stored(peer).m_sDescription == "peer");
			f.changeRole(f.manager, peer, "manager");
			assertTrue(f.stored(peer).m_sRoleIdentifier == "manager");
			assertTrue(f.stored(peer).m_sDescription == "edited");
		}

		void selfService()
		{
			CUserFixture f;
			f.service->updateOwnProfile(f.operatorUser, true, "Bob Smith", false, "");
			assertTrue(f.stored(f.operatorUser).m_sDescription == "Bob Smith");
			expectError(LIBMC_ERROR_CANNOTMODIFYOWNUSER, [&]() { f.changeRole(f.manager, f.manager, "operator"); });
			expectError(LIBMC_ERROR_CANNOTMODIFYOWNUSER, [&]() { f.service->deleteUser(f.manager, f.manager->getUUID()); });
			assertTrue(f.stored(f.manager).m_sRoleIdentifier == "manager");
			assertTrue(f.stored(f.manager).m_sDescription == "alice");
		}

		void minimumManagers()
		{
			CUserFixture f;
			f.policy->setMinimumManagers(2);
			auto peer = f.seed("peer", "manager");
			auto session = f.startSession(peer);
			expectError(LIBMC_ERROR_LASTUSERMANAGER, [&]() { f.changeRole(f.manager, peer, "operator"); });
			assertTrue(f.stored(peer).m_sRoleIdentifier == "manager");
			assertTrue(f.stored(peer).m_sDescription == "peer");
			assertTrue(f.sessions->sessionIsAuthenticated(session));
			f.seed("backup", "manager");
			f.changeRole(f.manager, peer, "operator");
			assertTrue(f.stored(peer).m_sRoleIdentifier == "operator");
			assertFalse(f.sessions->refreshSessionActivity(session));
		}

		void usersHandler()
		{
			CUserFixture f;
			f.policy->setMinimumManagers(2);
			auto peer = f.seed("peer", "manager");
			AMC::CAPIHandler_Users handler(f.system, f.service);
			AMC::CAPIFormFields fields;
			auto remove = [&](AMC::PAPIAuth auth) {
				return handler.handleRequest("api/users/" + peer->getUUID() + "/delete",
					AMC::eAPIRequestType::rtPost, fields, nullptr, 0, auth);
			};
			expectError(LIBMC_ERROR_SESSIONNOTAUTHORIZED, [&]() { remove(f.sessions->createEmptyAuthenticationSession()); });
			expectError(LIBMC_ERROR_USERMANAGEMENTNOTPERMITTED, [&]() { remove(f.authenticate(f.operatorUser)); });
			auto caller = f.authenticate(f.manager);
			expectError(LIBMC_ERROR_LASTUSERMANAGER, [&]() { remove(caller); });
			assertTrue(f.login->UserExists("peer") && f.stored(peer).m_sRoleIdentifier == "manager");
			f.policy->setMinimumManagers(1);
			auto response = remove(caller);
			assertTrue(response->getHTTPCode() == 200);
			assertFalse(f.login->UserExists("peer"));
			assertTrue(f.login->UserExists("alice"));
		}

		void sessionExpiry()
		{
			CUserFixture f;
			f.sessions->setSessionTimeout(2, 1);
			auto active = f.startSession(f.operatorUser);
			auto pending = f.startSession(f.operatorUser, false);
			uint64_t previous = 0;
			for (auto offset : {999999, 1000000, 1000001, 1999999, 2000000, 2000001}) {
				f.timer->advanceMicroseconds(offset - previous);
				previous = offset;
				f.sessions->cleanupExpiredSessions();
				std::string owner;
				bool authorized = f.sessions->getAuthorizedUserForSession(active, owner);
				assertTrue(authorized == (offset <= 2000000), std::to_string(offset));
				if (authorized)
					assertTrue(owner == f.operatorUser->getUUID());
				if (offset <= 1000000)
					assertFalse(f.sessions->sessionIsAuthenticated(pending));
				else
					expectError(LIBMC_ERROR_INVALIDSESSIONUUID, [&]() { f.sessions->sessionIsAuthenticated(pending); });
			}
			assertFalse(f.sessions->refreshSessionActivity(active));
		}

		void refreshActivity()
		{
			CUserFixture f;
			f.sessions->setSessionTimeout(1, 1);
			auto session = f.startSession(f.manager);
			f.timer->advanceMicroseconds(900000);
			assertTrue(f.sessions->refreshSessionActivity(session));
			auto list = f.sessions->getSessionsOfUser(f.manager->getUUID());
			assertTrue(list.size() == 1 && list.front().m_nLastActivityMicroseconds == f.timer->getUTCTimeStampInMicrosecondsSince1970());
			f.timer->advanceMicroseconds(1000000);
			f.sessions->cleanupExpiredSessions();
			assertTrue(f.sessions->sessionIsAuthenticated(session));
			f.timer->advanceMicroseconds(1);
			f.sessions->cleanupExpiredSessions();
			assertFalse(f.sessions->refreshSessionActivity(session));
		}

		void revokeSessions()
		{
			CUserFixture f;
			auto caller = f.startSession(f.manager);
			auto second = f.startSession(f.manager);
			auto active = f.startSession(f.operatorUser);
			auto pending = f.startSession(f.operatorUser, false);
			auto target = f.operatorUser->getUUID();
			expectError(LIBMC_ERROR_USERMANAGEMENTNOTPERMITTED, [&]() {
				f.service->revokeSessions(f.operatorUser, active, f.manager->getUUID());
			});
			assertTrue(f.service->revokeSessions(f.manager, caller, target) == 2);
			assertFalse(f.sessions->refreshSessionActivity(active));
			assertFalse(f.sessions->refreshSessionActivity(pending));
			assertTrue(f.sessions->sessionIsAuthenticated(caller));
			assertTrue(f.sessions->sessionIsAuthenticated(second));
			assertTrue(f.service->revokeSessions(f.manager, caller, target) == 0);
			assertTrue(f.service->revokeSessions(f.manager, caller, f.manager->getUUID()) == 1);
			assertTrue(f.sessions->sessionIsAuthenticated(caller));
			assertFalse(f.sessions->refreshSessionActivity(second));
		}
	};
}

void AMCUnitTest::CUnitTests::registerUserServiceTests()
{
	registerTestGroup(std::make_shared<CUserServiceTests>());
}
