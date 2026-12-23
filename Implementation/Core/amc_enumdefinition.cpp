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


#include "amc_enumdefinition.hpp"
#include "amc_jsonwriter.hpp"

#include "libmc_exceptiontypes.hpp"

namespace AMC {

	CEnumDefinition::CEnumDefinition(const std::string& sName, const std::string& sDescription)
		: m_sName(sName), m_sDescription(sDescription), m_bFinalized(false)
	{
		if (!keyIsValid(sName))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "invalid enumeration name: " + sName);
	}

	CEnumDefinition::~CEnumDefinition()
	{
	}

	bool CEnumDefinition::keyIsValid(const std::string& sKey)
	{
		if (sKey.empty() || (sKey.length() > AMC_ENUM_MAXKEYLENGTH))
			return false;

		for (char cChar : sKey) {
			bool bIsValid = ((cChar >= 'a') && (cChar <= 'z')) || ((cChar >= '0') && (cChar <= '9')) || (cChar == '_');
			if (!bIsValid)
				return false;
		}

		return true;
	}

	std::string CEnumDefinition::statusToString(eEnumOptionStatus status)
	{
		switch (status) {
		case eEnumOptionStatus::Active: return "active";
		case eEnumOptionStatus::Deprecated: return "deprecated";
		case eEnumOptionStatus::Retired: return "retired";
		default:
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "invalid option status");
		}
	}

	eEnumOptionStatus CEnumDefinition::stringToStatus(const std::string& sStatus)
	{
		if (sStatus.empty() || (sStatus == "active"))
			return eEnumOptionStatus::Active;
		if (sStatus == "deprecated")
			return eEnumOptionStatus::Deprecated;
		if (sStatus == "retired")
			return eEnumOptionStatus::Retired;

		throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "invalid option status: " + sStatus);
	}

	void CEnumDefinition::addOption(const std::string& sValue, const std::string& sCaption, eEnumOptionStatus status, const std::string& sReplacedBy, const std::string& sNote)
	{
		if (m_bFinalized)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, m_sName + ": enumeration is already finalized");

		if (!keyIsValid(sValue))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, m_sName + ": invalid option value: " + sValue);

		if (m_OptionIndices.find(sValue) != m_OptionIndices.end())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, m_sName + ": duplicate option value: " + sValue);

		if (m_Options.size() >= AMC_ENUM_MAXOPTIONS)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, m_sName + ": too many options");

		if (status == eEnumOptionStatus::Retired) {
			if (sReplacedBy.empty())
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, m_sName + "." + sValue + ": a retired option needs replacedby");
		}
		else {
			if (!sReplacedBy.empty())
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, m_sName + "." + sValue + ": only retired options can have replacedby");
		}

		sEnumOption option;
		option.m_sValue = sValue;
		option.m_sCaption = sCaption.empty() ? sValue : sCaption;
		option.m_Status = status;
		option.m_sReplacedBy = sReplacedBy;
		option.m_sNote = sNote;

		m_OptionIndices.insert(std::make_pair(sValue, m_Options.size()));
		m_Options.push_back(option);
	}

	void CEnumDefinition::finalize()
	{
		if (m_bFinalized)
			return;

		bool bHasActiveOption = false;
		for (auto& option : m_Options) {
			if (option.m_Status == eEnumOptionStatus::Active)
				bHasActiveOption = true;

			if (option.m_Status == eEnumOptionStatus::Retired) {
				if (m_OptionIndices.find(option.m_sReplacedBy) == m_OptionIndices.end())
					throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, m_sName + "." + option.m_sValue + ": replacedby names an unknown option: " + option.m_sReplacedBy);
			}
		}

		if (!bHasActiveOption)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, m_sName + ": an enumeration needs at least one active option");

		m_bFinalized = true;

		// Every chain of retired options must end in a selectable option.
		for (auto& option : m_Options)
			resolveValue(option.m_sValue);
	}

	const sEnumOption& CEnumDefinition::getOptionByValue(const std::string& sValue) const
	{
		auto iIter = m_OptionIndices.find(sValue);
		if (iIter == m_OptionIndices.end())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMVALUE, m_sName + ": " + sValue);

		return m_Options.at(iIter->second);
	}

	std::string CEnumDefinition::getName() const
	{
		return m_sName;
	}

	std::string CEnumDefinition::getDescription() const
	{
		return m_sDescription;
	}

	size_t CEnumDefinition::getOptionCount() const
	{
		return m_Options.size();
	}

	const sEnumOption& CEnumDefinition::getOption(size_t nIndex) const
	{
		if (nIndex >= m_Options.size())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDINDEX, m_sName + ": option index " + std::to_string(nIndex));

		return m_Options.at(nIndex);
	}

	bool CEnumDefinition::hasOption(const std::string& sValue) const
	{
		return m_OptionIndices.find(sValue) != m_OptionIndices.end();
	}

	eEnumOptionStatus CEnumDefinition::getOptionStatus(const std::string& sValue) const
	{
		return getOptionByValue(sValue).m_Status;
	}

	std::string CEnumDefinition::getOptionCaption(const std::string& sValue) const
	{
		return getOptionByValue(sValue).m_sCaption;
	}

	std::string CEnumDefinition::getOptionNote(const std::string& sValue) const
	{
		return getOptionByValue(sValue).m_sNote;
	}

	std::string CEnumDefinition::resolveValue(const std::string& sValue) const
	{
		const sEnumOption* pOption = &getOptionByValue(sValue);

		size_t nSteps = 0;
		while (pOption->m_Status == eEnumOptionStatus::Retired) {
			nSteps++;
			if (nSteps > m_Options.size())
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, m_sName + "." + sValue + ": replacedby forms a cycle");

			pOption = &getOptionByValue(pOption->m_sReplacedBy);
		}

		return pOption->m_sValue;
	}

	void CEnumDefinition::checkSelectableValue(const std::string& sValue) const
	{
		if (getOptionStatus(sValue) == eEnumOptionStatus::Retired)
			throw ELibMCCustomException(LIBMC_ERROR_ENUMOPTIONRETIRED, m_sName + ": " + sValue + " is retired, use " + resolveValue(sValue));
	}

	void CEnumDefinition::checkDefaultValue(const std::string& sValue) const
	{
		if (!hasOption(sValue))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMVALUE, m_sName + ": default " + sValue + " is not an option");

		if (getOptionStatus(sValue) != eEnumOptionStatus::Active)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, m_sName + ": default " + sValue + " must be an active option");
	}

	bool CEnumDefinition::registerDeprecationWarning(const std::string& sKey)
	{
		std::lock_guard<std::mutex> lockGuard(m_WarningMutex);
		return m_DeprecationWarnings.insert(sKey).second;
	}

	std::string CEnumDefinition::toJSON() const
	{
		CJSONWriter writer;
		writer.addString("name", m_sName);
		writer.addString("description", m_sDescription);

		CJSONWriterArray optionsArray(writer);
		for (auto& option : m_Options) {
			// Retired options are never offered for selection.
			if (option.m_Status == eEnumOptionStatus::Retired)
				continue;

			CJSONWriterObject optionObject(writer);
			optionObject.addString("value", option.m_sValue);
			optionObject.addString("caption", option.m_sCaption);
			optionObject.addString("status", statusToString(option.m_Status));
			optionObject.addString("note", option.m_sNote);
			optionsArray.addObject(optionObject);
		}
		writer.addArray("options", optionsArray);

		return writer.saveToString();
	}

}
