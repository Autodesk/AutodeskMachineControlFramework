/*++

Copyright (C) 2023 Autodesk Inc.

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


#include "amc_dataserieshandler.hpp"
#include "libmc_exceptiontypes.hpp"
#include "common_utils.hpp"

namespace AMC {


	CDataSeriesHandler::CDataSeriesHandler()
	{
	}
	
	CDataSeriesHandler::~CDataSeriesHandler()
	{
	}

	bool CDataSeriesHandler::hasDataSeries(const std::string& sDataSeriesUUID)
	{
		return findDataSeries(sDataSeriesUUID, false) != nullptr;
	}

	PDataSeries CDataSeriesHandler::findDataSeries(const std::string& sDataSeriesUUID, bool bFailIfNotExistent)
	{
		std::string sNormalizedUUID = AMCCommon::CUtils::normalizeUUIDString(sDataSeriesUUID);
		std::lock_guard<std::mutex> lock(m_Mutex);
		auto iIter = m_Entities.find(sNormalizedUUID);

		if (iIter == m_Entities.end()) {
			if (bFailIfNotExistent)
				throw ELibMCCustomException(LIBMC_ERROR_DATASERIESNOTFOUND, sNormalizedUUID);

			return nullptr;
		}

		return iIter->second;

	}

	PDataSeries CDataSeriesHandler::createDataSeries(const std::string& sName)
	{
		std::string sUUID = AMCCommon::CUtils::createUUID();
		auto pDataSeries = std::make_shared<AMC::CDataSeries> (sUUID, sName);

		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Entities.insert(std::make_pair (sUUID, pDataSeries));

		return pDataSeries;
	}

	void CDataSeriesHandler::unloadDataSeries(const std::string& sDataSeriesUUID)
	{
		auto id = AMCCommon::CUtils::normalizeUUIDString(sDataSeriesUUID);
		std::lock_guard<std::mutex> lock(m_Mutex);
		if (!m_Entities.erase(id))
			throw ELibMCCustomException(LIBMC_ERROR_DATASERIESNOTFOUND, id);
	}

	void CDataSeriesHandler::unloadAllEntities()
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Entities.clear();
	}

	uint64_t CDataSeriesHandler::getMemoryUsageInBytes()
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		uint64_t nUsage = 0;
		for (auto& entityPair : m_Entities) {
			auto pSeries = entityPair.second;
			if (pSeries.get() != nullptr)
				nUsage += pSeries->getMemoryUsageInBytes();
		}

		return nUsage;
	}

}

