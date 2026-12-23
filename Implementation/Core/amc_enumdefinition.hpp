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


#ifndef __AMC_ENUMDEFINITION
#define __AMC_ENUMDEFINITION

#include <memory>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <mutex>
#include <cstdint>

#define AMC_ENUM_MAXKEYLENGTH 64
#define AMC_ENUM_MAXOPTIONS 1024
#define AMC_ENUM_UIPARAMETERREFERENCE "enumparameter"

namespace AMC {

	enum class eEnumOptionStatus : int32_t {
		Active = 0,
		Deprecated = 1,
		Retired = 2
	};

	typedef struct _sEnumOption {
		std::string m_sValue;
		std::string m_sCaption;
		eEnumOptionStatus m_Status;
		std::string m_sReplacedBy;
		std::string m_sNote;
	} sEnumOption;

	class CEnumDefinition;
	typedef std::shared_ptr<CEnumDefinition> PEnumDefinition;

	class CEnumDefinition {
	private:

		std::string m_sName;
		std::string m_sDescription;

		std::vector<sEnumOption> m_Options;
		std::map<std::string, size_t> m_OptionIndices;

		bool m_bFinalized;

		std::mutex m_WarningMutex;
		std::set<std::string> m_DeprecationWarnings;

		const sEnumOption& getOptionByValue(const std::string& sValue) const;

	public:

		CEnumDefinition(const std::string& sName, const std::string& sDescription);

		virtual ~CEnumDefinition();

		// Enumeration names and option values: 1 to 64 lower-case letters, digits and underscores.
		static bool keyIsValid(const std::string& sKey);

		static std::string statusToString(eEnumOptionStatus status);
		static eEnumOptionStatus stringToStatus(const std::string& sStatus);

		void addOption(const std::string& sValue, const std::string& sCaption, eEnumOptionStatus status, const std::string& sReplacedBy, const std::string& sNote);

		// Checks the replacement rules. MUST be called once after all options have been added.
		void finalize();

		std::string getName() const;
		std::string getDescription() const;

		size_t getOptionCount() const;
		const sEnumOption& getOption(size_t nIndex) const;

		bool hasOption(const std::string& sValue) const;
		eEnumOptionStatus getOptionStatus(const std::string& sValue) const;
		std::string getOptionCaption(const std::string& sValue) const;
		std::string getOptionNote(const std::string& sValue) const;

		// Follows the replacedby chain of retired options. Fails for values that were never an option.
		std::string resolveValue(const std::string& sValue) const;

		// Fails unless the value is an active or deprecated option.
		void checkSelectableValue(const std::string& sValue) const;

		// The default of an enum parameter MUST be an active option.
		void checkDefaultValue(const std::string& sValue) const;

		// Returns true the first time it is called for a key, so that a deprecation is logged only once.
		bool registerDeprecationWarning(const std::string& sKey);

		std::string toJSON() const;

	};

}


#endif //__AMC_ENUMDEFINITION
