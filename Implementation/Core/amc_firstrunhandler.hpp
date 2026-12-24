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


#ifndef __AMC_FIRSTRUNHANDLER
#define __AMC_FIRSTRUNHANDLER

#include <memory>
#include <string>
#include <vector>
#include <mutex>

#define LOG_SUBSYSTEM_FIRSTRUN "firstrun"

namespace AMC {

	class CLogger;
	typedef std::shared_ptr<CLogger> PLogger;

	class CFirstRunHandler;
	typedef std::shared_ptr<CFirstRunHandler> PFirstRunHandler;

	enum class eFirstRunSetupCodeMode : uint32_t {
		// Fixed code from amc_server.xml, for example printed on a sticker. Never logged.
		Server = 1,
		// Random code per server start, written to the console and log.
		Generated = 2,
		// Only possible from this computer, without code. Other computers can not do the setup.
		Localhost = 3,
		None = 4
	};

	class CFirstRunNextStep {
	public:
		std::string m_sText;
		std::string m_sPage;
	};

	// The machine is in first-run mode while no active user exists. In that mode the
	// first administrator account can be created without login, protected by a one-time
	// setup code that is only shown in the server console and log.
	class CFirstRunHandler {
	private:

		std::mutex m_Mutex;

		PLogger m_pLogger;

		std::string m_sAdminRoleIdentifier;
		eFirstRunSetupCodeMode m_SetupCodeMode;
		std::string m_sWelcomeTitle;
		std::string m_sWelcomeText;
		std::vector<CFirstRunNextStep> m_NextSteps;

		bool m_bIsFirstRun;

		// Normalized form, without separator.
		std::string m_sServerSetupCode;
		std::string m_sSetupCode;
		uint32_t m_nFailedAttempts;
		uint64_t m_nBlockedUntilMicroseconds;

		void regenerateSetupCodeNoLock();

		void logMessage(const std::string& sMessage, bool bIsWarning);

	public:

		static const uint32_t MaxFailedSetupCodeAttempts = 5;
		static const uint64_t FailedAttemptDelayMicroseconds = 1000000ULL;
		static const uint64_t LockoutDelayMicroseconds = 10000000ULL;
		static const uint32_t MinServerSetupCodeLength = 8;
		static const uint32_t MaxServerSetupCodeLength = 64;

		CFirstRunHandler(PLogger pLogger);

		virtual ~CFirstRunHandler();

		// Returns a random code of the form XXXX-XXXX from an alphabet without look-alike characters.
		static std::string generateSetupCode();

		static std::string normalizeSetupCode(const std::string& sSetupCode);

		static std::string formatSetupCode(const std::string& sNormalizedSetupCode);

		static bool isLoopbackAddress(const std::string& sClientAddress);

		static eFirstRunSetupCodeMode stringToSetupCodeMode(const std::string& sMode);

		static std::string setupCodeModeToString(eFirstRunSetupCodeMode mode);

		// 8 to 64 letters or digits after normalization.
		static bool isValidServerSetupCode(const std::string& sSetupCode);

		// Code from amc_server.xml. Throws INVALIDSERVERSETUPCODE if the format is invalid.
		void setServerSetupCode(const std::string& sSetupCode);
		bool hasServerSetupCode();

		void setAdminRoleIdentifier(const std::string& sRoleIdentifier);
		std::string getAdminRoleIdentifier();

		// Empty if the setup can be done from this client address, otherwise "noadminrole", "nosetupcode" or "localonly".
		std::string getUnavailableReason(const std::string& sClientAddress);

		void setSetupCodeMode(eFirstRunSetupCodeMode mode);
		eFirstRunSetupCodeMode getSetupCodeMode();

		void setWelcomeTexts(const std::string& sWelcomeTitle, const std::string& sWelcomeText);
		std::string getWelcomeTitle();
		std::string getWelcomeText();

		void addNextStep(const std::string& sText, const std::string& sPage);
		std::vector<CFirstRunNextStep> getNextSteps();

		// Called once after the configuration has been loaded.
		void initialize(bool bHasActiveUsers);

		bool isFirstRun();

		bool setupCodeIsRequiredFor(const std::string& sClientAddress);

		// Throws INVALIDSETUPCODE on mismatch and FIRSTRUNNOTAVAILABLE if no code exists. Repeated
		// failures delay further attempts. After MaxFailedSetupCodeAttempts, input is locked for
		// LockoutDelayMicroseconds and a generated code is replaced by a new one.
		void verifySetupCode(const std::string& sSetupCode, const std::string& sClientAddress, uint64_t nNowMicroseconds);

		void complete(const std::string& sLogin, const std::string& sClientAddress);

		// Only for the console log and for tests. MUST NOT be returned by any API.
		std::string getCurrentSetupCode();

	};

}


#endif //__AMC_FIRSTRUNHANDLER
