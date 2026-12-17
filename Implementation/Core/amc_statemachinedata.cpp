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


#include "amc_statemachinedata.hpp"
#include "libmc_exceptiontypes.hpp"

#include "common_utils.hpp"


namespace AMC {

	CStateMachineData::CStateMachineData()
		: m_pFrontendChangeCounter(std::make_shared<CFrontendChangeCounter>()),
		m_pConfigurationRegistry(std::make_shared<CConfigurationRegistry>())
	{

	}

	PConfigurationRegistry CStateMachineData::getConfigurationRegistry()
	{
		return m_pConfigurationRegistry;
	}

	CStateMachineData::~CStateMachineData()
	{

	}

	PFrontendChangeCounter CStateMachineData::getFrontendChangeCounter()
	{
		return m_pFrontendChangeCounter;
	}

	void CStateMachineData::setWarningHandler(StateMachineDataWarningHandler warningHandler)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		m_WarningHandler = warningHandler;
	}

	void CStateMachineData::reportWarning(const std::string& sMessage)
	{
		StateMachineDataWarningHandler warningHandler;
		{
			std::lock_guard<std::mutex> lockGuard(m_Mutex);
			warningHandler = m_WarningHandler;
		}

		if (warningHandler)
			warningHandler(sMessage);
	}


	void CStateMachineData::registerParameterHandler(const std::string& sInstanceName, PParameterHandler pParameterHandler, AMCCommon::PChrono pGlobalChrono)
	{
		if (pParameterHandler.get() == nullptr)
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
		if (pGlobalChrono.get() == nullptr)
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		std::lock_guard<std::mutex> lockGuard(m_Mutex);

		m_StateMachineParameters.insert(std::make_pair(sInstanceName, pParameterHandler));
		auto pDataStore = std::make_shared<CParameterGroup>("", "", pGlobalChrono);
		pDataStore->setFrontendChangeCounter(m_pFrontendChangeCounter);
		m_StateMachineDataStores.insert(std::make_pair(sInstanceName, pDataStore));
		m_StateMachineStates.insert(std::make_pair(sInstanceName, ""));
	}

	PParameterHandler CStateMachineData::getParameterHandler(const std::string& sInstanceName)
	{
		PParameterHandler pHandler;
		{
			std::lock_guard<std::mutex> lockGuard(m_Mutex);

			auto iter = m_StateMachineParameters.find(sInstanceName);
			if (iter == m_StateMachineParameters.end())
				throw ELibMCCustomException(LIBMC_ERROR_STATEMACHINENOTFOUND, sInstanceName);

			pHandler = iter->second;
		}

		return pHandler;
	}

	std::vector<std::pair<std::string, PParameterHandler>> CStateMachineData::getParameterHandlers()
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);

		std::vector<std::pair<std::string, PParameterHandler>> result;
		result.reserve(m_StateMachineParameters.size());
		for (auto& entry : m_StateMachineParameters)
			result.push_back(entry);

		return result;
	}

	bool CStateMachineData::findConfigurationMappedParameter(const std::string& sConfigurationSchema, const std::string& sConfigurationPath, PParameterGroup& pGroup, std::string& sParameterName)
	{
		for (auto& handlerEntry : getParameterHandlers()) {
			auto pHandler = handlerEntry.second;
			for (uint32_t nGroupIndex = 0; nGroupIndex < pHandler->getGroupCount(); nGroupIndex++) {
				auto pCandidateGroup = pHandler->getGroup(nGroupIndex);
				for (uint32_t nParameterIndex = 0; nParameterIndex < pCandidateGroup->getParameterCount(); nParameterIndex++) {
					std::string sName, sDescription, sDefaultValue;
					pCandidateGroup->getParameterInfo(nParameterIndex, sName, sDescription, sDefaultValue);

					std::string sMappingSchema, sMappingPath;
					if (pCandidateGroup->getParameterConfigurationMapping(sName, sMappingSchema, sMappingPath) &&
						(sMappingSchema == sConfigurationSchema) && (sMappingPath == sConfigurationPath)) {
						pGroup = pCandidateGroup;
						sParameterName = sName;
						return true;
					}
				}
			}
		}

		return false;
	}

	void CStateMachineData::setSynchronizedConfigurationVersion(const std::string& sConfigurationSchema, const std::string& sVersionUUID)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		m_SynchronizedConfigurationVersions[sConfigurationSchema] = AMCCommon::CUtils::normalizeUUIDString(sVersionUUID);
	}

	std::string CStateMachineData::getSynchronizedConfigurationVersion(const std::string& sConfigurationSchema)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto iIter = m_SynchronizedConfigurationVersions.find(sConfigurationSchema);
		if (iIter == m_SynchronizedConfigurationVersions.end())
			return AMCCommon::CUtils::createEmptyUUID();
		return iIter->second;
	}

	void CStateMachineData::addEnumDefinition(PEnumDefinition pEnumDefinition)
	{
		LibMCAssertNotNull(pEnumDefinition.get());
		std::lock_guard<std::mutex> lockGuard(m_Mutex);

		std::string sName = pEnumDefinition->getName();
		if (m_EnumDefinitions.find(sName) != m_EnumDefinitions.end())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDENUMERATIONDEFINITION, "duplicate enumeration: " + sName);

		m_EnumDefinitions.insert(std::make_pair(sName, pEnumDefinition));
	}

	PEnumDefinition CStateMachineData::findEnumDefinition(const std::string& sName, bool bMustExist)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto iIter = m_EnumDefinitions.find(sName);
		if (iIter == m_EnumDefinitions.end()) {
			if (bMustExist)
				throw ELibMCCustomException(LIBMC_ERROR_ENUMERATIONNOTFOUND, sName);
			return nullptr;
		}

		return iIter->second;
	}

	std::vector<PEnumDefinition> CStateMachineData::getEnumDefinitions()
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		std::vector<PEnumDefinition> result;
		for (auto& iIter : m_EnumDefinitions)
			result.push_back(iIter.second);
		return result;
	}


	CParameterGroup* CStateMachineData::getDataStore(const std::string& sInstanceName)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto iIter = m_StateMachineDataStores.find(sInstanceName);
		if (iIter != m_StateMachineDataStores.end())
			return iIter->second.get();

		throw ELibMCCustomException(LIBMC_ERROR_STATEMACHINENOTFOUND, sInstanceName);
	}

	void CStateMachineData::setInstanceStateName(const std::string& sInstanceName, const std::string& sInstanceState)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto iIter = m_StateMachineStates.find(sInstanceName);
		if (iIter != m_StateMachineStates.end()) {
			if (iIter->second == sInstanceState)
				return;
			m_StateMachineStates.erase(sInstanceName);
		}

		m_StateMachineStates.insert(std::make_pair (sInstanceName, sInstanceState));
		m_pFrontendChangeCounter->bump();

	}

	std::string CStateMachineData::getInstanceStateName(const std::string& sInstanceName)
	{
		std::lock_guard<std::mutex> lockGuard(m_Mutex);
		auto iIter = m_StateMachineStates.find(sInstanceName);
		if (iIter != m_StateMachineStates.end())
			return iIter->second;

		return "";
	}




	void CStateMachineData::extractParameterDetailsFromDotString(const std::string& sParameterPath, std::string& sParameterInstance, std::string& sParameterGroup, std::string& sParameterName, bool allowEmptyParameterName, bool allowNonAlphaNumericNames)
	{
		std::string sTrimmedPath = AMCCommon::CUtils::trimString(sParameterPath);

		auto nPointPosition1 = sTrimmedPath.find(".");
		if (nPointPosition1 != std::string::npos) {

			sParameterInstance = sTrimmedPath.substr(0, nPointPosition1);

			std::string sRestString = sTrimmedPath.substr(nPointPosition1 + 1);

			auto nPointPosition2 = sRestString.find(".");
			if (nPointPosition2 != std::string::npos) {
				sParameterGroup = sRestString.substr(0, nPointPosition2);
				sParameterName = sRestString.substr(nPointPosition2 + 1);

				if (!allowNonAlphaNumericNames) {

					if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sParameterInstance))
						throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAMETERINSTANCE, sParameterInstance);
					if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sParameterGroup))
						throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAMETERGROUP, sParameterGroup);
					if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sParameterName))
						throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAMETERNAME, sParameterName);
				}

			}
			else {
				if (!allowEmptyParameterName)	
					throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAMETERPATH, sParameterPath);

				sParameterGroup = sRestString;
				sParameterName = "";

				if (!allowNonAlphaNumericNames) {
					if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sParameterInstance))
						throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAMETERINSTANCE, sParameterInstance);
					if (!AMCCommon::CUtils::stringIsValidAlphanumericNameString(sParameterGroup))
						throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAMETERGROUP, sParameterGroup);
				}
			}

		}
		else {
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDPARAMETERPATH, sParameterPath);
		}
	}




}

