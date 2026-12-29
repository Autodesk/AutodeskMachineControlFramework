/*++

Copyright (C) 2020 Autodesk Inc.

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


#define _PARAMETER_HEADERPROTECTION

#include "amc_parameter_valued.hpp"
#include "amc_statejournal.hpp"
#include "libmc_exceptiontypes.hpp"

#include "libmcdata_dynamic.hpp"

#include "common_utils.hpp"

namespace AMC {

	CParameter_Valued::CParameter_Valued(const std::string& sName, const std::string& sDescription, const std::string & sDefaultValue, eParameterDataType eDataType, PStateJournal pJournal, uint32_t nJournalVariableID, const std::string& sOriginalPath)
		: m_sName(sName), m_sDescription (sDescription), m_sDefaultValue (sDefaultValue), m_nJournalVariableID(nJournalVariableID), m_pJournal (pJournal), m_DataType (eDataType), m_sOriginalPath (sOriginalPath), m_nChangeCounter(1)
	{
		if (sName.length() == 0)
			throw ELibMCInterfaceException(LIBMC_ERROR_EMPTYPARAMETERNAME);

		m_sValue = m_sDefaultValue;
	}

	CParameter_Valued::CParameter_Valued(const std::string& sName, const std::string& sDescription, const double dDefaultValue, eParameterDataType eDataType, PStateJournal pJournal, uint32_t nJournalVariableID, const std::string& sOriginalPath)
		: m_sName(sName), m_sDescription(sDescription), m_sDefaultValue(std::to_string (dDefaultValue)), m_nJournalVariableID(nJournalVariableID), m_pJournal (pJournal), m_DataType(eDataType), m_sOriginalPath (sOriginalPath), m_nChangeCounter(1)
	{
		if (sName.length() == 0)
			throw ELibMCInterfaceException(LIBMC_ERROR_EMPTYPARAMETERNAME);

		m_sValue = m_sDefaultValue;
	}

	CParameter_Valued::CParameter_Valued(const std::string& sName, const std::string& sDescription, const int64_t nDefaultValue, eParameterDataType eDataType, PStateJournal pJournal, uint32_t nJournalVariableID, const std::string& sOriginalPath)
		: m_sName(sName), m_sDescription(sDescription), m_sDefaultValue(std::to_string(nDefaultValue)), m_nJournalVariableID(nJournalVariableID), m_pJournal (pJournal), m_DataType(eDataType), m_sOriginalPath (sOriginalPath), m_nChangeCounter(1)
	{
		if (sName.length() == 0)
			throw ELibMCInterfaceException(LIBMC_ERROR_EMPTYPARAMETERNAME);

		m_sValue = m_sDefaultValue;
	}

	CParameter_Valued::CParameter_Valued(const std::string& sName, const std::string& sDescription, const bool bDefaultValue, eParameterDataType eDataType, PStateJournal pJournal, uint32_t nJournalVariableID, const std::string& sOriginalPath)
		: m_sName(sName), m_sDescription(sDescription), m_sDefaultValue(bDefaultValue ? "1" : "0"), m_nJournalVariableID(nJournalVariableID), m_pJournal (pJournal), m_DataType(eDataType), m_sOriginalPath (sOriginalPath), m_nChangeCounter(1)
	{
		if (sName.length() == 0)
			throw ELibMCInterfaceException(LIBMC_ERROR_EMPTYPARAMETERNAME);

		m_sValue = m_sDefaultValue;
	}


	CParameter_Valued::~CParameter_Valued()
	{
	}

	std::string CParameter_Valued::getName() const
	{
		return std::string(m_sName.c_str());
	}

	std::string CParameter_Valued::getDescription() const
	{
		return std::string(m_sDescription.c_str());
	}

	std::string CParameter_Valued::getDefaultValue() const
	{
		return std::string(m_sDefaultValue.c_str());
	}

	eParameterDataType CParameter_Valued::getDataType() const
	{
		return m_DataType;
	}


	// The following calls are not thread-safe and need to be mutexed in ParameterGroup!
	std::string CParameter_Valued::getStringValue() const
	{
		return std::string(m_sValue.c_str());
	}

	std::string CParameter_Valued::normalizeValue(const std::string& sValue) const
	{
		switch (m_DataType) {
		case eParameterDataType::ScalarFunction:
			return CScalarFunction::canonicalizeJSON(sValue, m_pScalarFunctionDefinition);

		case eParameterDataType::Asset:
			if (sValue.empty())
				return AMCCommon::CUtils::createEmptyUUID();
			return AMCCommon::CUtils::normalizeUUIDString(sValue);

		case eParameterDataType::Enum:
			if (m_pEnumDefinition.get() == nullptr)
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, m_sOriginalPath);
			m_pEnumDefinition->checkSelectableValue(sValue);
			return sValue;

		case eParameterDataType::UUIDList:
			return CUUIDList::canonicalizeJSON(sValue, m_pUUIDListDefinition.get());

		default:
			return sValue;
		}
	}

	void CParameter_Valued::checkScalarAccess() const
	{
		switch (m_DataType) {
		case eParameterDataType::ScalarFunction:
		case eParameterDataType::Asset:
		case eParameterDataType::Enum:
		case eParameterDataType::UUIDList:
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAMETERTYPE, m_sOriginalPath);
		default:
			break;
		}
	}

	std::string CParameter_Valued::resolveStoredValue(const std::string& sStoredValue, std::vector<std::string>* pWarnings) const
	{
		if ((m_DataType == eParameterDataType::Enum) && (m_pEnumDefinition.get() != nullptr) && m_pEnumDefinition->hasOption(sStoredValue)) {
			std::string sResolvedValue = m_pEnumDefinition->resolveValue(sStoredValue);
			if ((sResolvedValue != sStoredValue) && (pWarnings != nullptr))
				pWarnings->push_back(m_sOriginalPath + ": retired value " + sStoredValue + " is read as " + sResolvedValue);
			return sResolvedValue;
		}

		return sStoredValue;
	}

	void CParameter_Valued::setStringValue(const std::string& sValue, uint64_t nAbsoluteTimeStamp)
	{
		std::string sNormalizedValue = normalizeValue(sValue);

		if (m_pJournal.get () != nullptr)
			m_pJournal->updateStringValue(m_nJournalVariableID, sNormalizedValue);

		setValueEx (sNormalizedValue, nAbsoluteTimeStamp);
	}

	double CParameter_Valued::getDoubleValue() const
	{
		checkScalarAccess();
		return AMCCommon::CUtils::stringToDouble(m_sValue);
	}

	void CParameter_Valued::setDoubleValue(const double dValue, uint64_t nAbsoluteTimeStamp)
	{
		checkScalarAccess();
		if (m_pJournal.get() != nullptr)
			m_pJournal->updateDoubleValue(m_nJournalVariableID, dValue);
		setValueEx (std::to_string(dValue), nAbsoluteTimeStamp);
	}

	int64_t CParameter_Valued::getIntValue() const
	{
		checkScalarAccess();
		return AMCCommon::CUtils::stringToIntegerWithAccuracy(m_sValue, PARAMETER_INTEGERACCURACY);
	}

	void CParameter_Valued::setIntValue(const int64_t nValue, uint64_t nAbsoluteTimeStamp)
	{
		checkScalarAccess();
		if (m_pJournal.get() != nullptr)
			m_pJournal->updateIntegerValue(m_nJournalVariableID, nValue);
		setValueEx (std::to_string(nValue), nAbsoluteTimeStamp);
	}

	bool CParameter_Valued::getBoolValue() const
	{
		return getIntValue() != 0;
	}

	void CParameter_Valued::setBoolValue(const bool bValue, uint64_t nAbsoluteTimeStamp)
	{
		checkScalarAccess();
		if (m_pJournal.get() != nullptr)
			m_pJournal->updateBoolValue(m_nJournalVariableID, bValue);
		if (bValue)
			setValueEx ("1", nAbsoluteTimeStamp);
		else
			setValueEx ("0", nAbsoluteTimeStamp);
	}

	PParameter CParameter_Valued::duplicate(const std::map<std::string, PParameter>&)
	{
		auto pParameter = std::make_shared<CParameter_Valued>(m_sName, m_sDescription, m_sDefaultValue, m_DataType, m_pJournal, m_nJournalVariableID, m_sOriginalPath);
		pParameter->m_sValue = m_sValue;
		pParameter->m_pScalarFunctionDefinition = m_pScalarFunctionDefinition;
		pParameter->m_pAssetDefinition = m_pAssetDefinition;
		pParameter->m_pEnumDefinition = m_pEnumDefinition;
		pParameter->m_pUUIDListDefinition = m_pUUIDListDefinition;
		return pParameter;
	} 

	std::string CParameter_Valued::getOriginalPath()
	{
		return m_sOriginalPath;
	}

	PScalarFunctionDefinition CParameter_Valued::getScalarFunctionDefinition() const
	{
		return m_pScalarFunctionDefinition;
	}

	PAssetDefinition CParameter_Valued::getAssetDefinition() const
	{
		return m_pAssetDefinition;
	}

	void CParameter_Valued::setScalarFunctionDefinition(PScalarFunctionDefinition pScalarFunctionDefinition)
	{
		m_pScalarFunctionDefinition = pScalarFunctionDefinition;
	}

	void CParameter_Valued::setAssetDefinition(PAssetDefinition pAssetDefinition)
	{
		m_pAssetDefinition = pAssetDefinition;
	}

	PEnumDefinition CParameter_Valued::getEnumDefinition() const
	{
		return m_pEnumDefinition;
	}

	PUUIDListDefinition CParameter_Valued::getUUIDListDefinition() const
	{
		return m_pUUIDListDefinition;
	}

	void CParameter_Valued::setEnumDefinition(PEnumDefinition pEnumDefinition)
	{
		m_pEnumDefinition = pEnumDefinition;
	}

	void CParameter_Valued::setUUIDListDefinition(PUUIDListDefinition pUUIDListDefinition)
	{
		m_pUUIDListDefinition = pUUIDListDefinition;
	}


	void CParameter_Valued::enablePersistency(const std::string& sPersistentName, const std::string& sPersistentUUID)
	{
		disablePersistency();

		if (!AMCCommon::CUtils::stringIsValidAlphanumericPathString(sPersistentName))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDPERSISTENCYNAME, sPersistentName);

		std::string sNormalizedUUID = AMCCommon::CUtils::normalizeUUIDString(sPersistentUUID);

		m_sPersistentName = sPersistentName;
		m_sPersistentUUID = sNormalizedUUID;
	}

	void CParameter_Valued::disablePersistency()
	{
		m_sPersistentName = "";
		m_sPersistentUUID = "";
	}

	uint64_t CParameter_Valued::getChangeCounter()
	{
		return m_nChangeCounter;
	}

	void CParameter_Valued::setPersistencyHandler(LibMCData::PPersistencyHandler pPersistencyHandler, uint64_t nAbsoluteTimeStamp, std::vector<std::string>* pWarnings)
	{
		m_pPersistencyHandler = pPersistencyHandler;

		if ((pPersistencyHandler.get() != nullptr) && (!m_sPersistentUUID.empty()))
		{

			if (pPersistencyHandler->HasPersistentParameter(m_sPersistentUUID)) {

				switch (m_DataType) {
				case eParameterDataType::String:
				case eParameterDataType::ScalarFunction:
					setStringValue(pPersistencyHandler->RetrievePersistentStringParameter(m_sPersistentUUID), nAbsoluteTimeStamp);
					break;
				case eParameterDataType::Enum:
				case eParameterDataType::UUIDList: {
					std::string sStoredValue = pPersistencyHandler->RetrievePersistentStringParameter(m_sPersistentUUID);
					try {
						setStringValue(resolveStoredValue(sStoredValue, pWarnings), nAbsoluteTimeStamp);
					}
					catch (ELibMCCustomException& E) {
						// A stored value that no longer fits the declaration falls back to the default.
						if (pWarnings != nullptr)
							pWarnings->push_back(m_sOriginalPath + ": persistent value is invalid (" + E.what() + "), using the default");
						setStringValue(m_sDefaultValue, nAbsoluteTimeStamp);
					}
					break;
				}
				case eParameterDataType::UUID:
				case eParameterDataType::Asset:
					setStringValue(pPersistencyHandler->RetrievePersistentUUIDParameter(m_sPersistentUUID), nAbsoluteTimeStamp);
					break;
				case eParameterDataType::Integer:
					setIntValue(pPersistencyHandler->RetrievePersistentIntegerParameter(m_sPersistentUUID), nAbsoluteTimeStamp);
					break;
				case eParameterDataType::Bool:
					setBoolValue(pPersistencyHandler->RetrievePersistentBoolParameter(m_sPersistentUUID), nAbsoluteTimeStamp);
					break;
				case eParameterDataType::Double:
					setDoubleValue(pPersistencyHandler->RetrievePersistentDoubleParameter(m_sPersistentUUID), nAbsoluteTimeStamp);
					break;

				}
			}
		}

	}


	
	void CParameter_Valued::setValueEx(const std::string& sValue, uint64_t nAbsoluteTimeStamp)
	{
		bool hasChanged = (sValue != m_sValue);
		if (hasChanged) {
			m_nChangeCounter++;
			m_sValue = sValue;
		}

		if (hasChanged && (m_pPersistencyHandler.get () != nullptr) && (!m_sPersistentUUID.empty ())) {
			LibMCData::eParameterDataType eParameterType;
			switch (m_DataType) {
			case eParameterDataType::String: 
			case eParameterDataType::ScalarFunction:
			case eParameterDataType::Enum:
			case eParameterDataType::UUIDList:
				eParameterType = LibMCData::eParameterDataType::String; 
				break;
			case eParameterDataType::Asset:
				eParameterType = LibMCData::eParameterDataType::UUID;
				break;
			case eParameterDataType::Bool:
				eParameterType = LibMCData::eParameterDataType::Bool;
				break;
			case eParameterDataType::Integer:
				eParameterType = LibMCData::eParameterDataType::Integer;
				break;
			case eParameterDataType::UUID:
				eParameterType = LibMCData::eParameterDataType::UUID;
				break;
			case eParameterDataType::Double:
				eParameterType = LibMCData::eParameterDataType::Double;
				break;
			default:
				eParameterType = LibMCData::eParameterDataType::Unknown;

			}

			m_pPersistencyHandler->StorePersistentParameter(m_sPersistentUUID, m_sPersistentName, eParameterType, sValue, nAbsoluteTimeStamp);
		}
	}

}


