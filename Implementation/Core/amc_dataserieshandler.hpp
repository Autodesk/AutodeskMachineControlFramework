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


#ifndef __AMC_DATASERIESHANDLER
#define __AMC_DATASERIESHANDLER

#include <memory>
#include <map>
#include <mutex>
#include <string>

#include "amc_dataseries.hpp"
#include "amc_resourcepackage.hpp"
#include "libmcdata_dynamic.hpp"

namespace AMC {

	

	class CDataSeriesHandler;
	typedef std::shared_ptr<CDataSeriesHandler> PDataSeriesHandler;

	class CDataSeriesHandler {
	private:
	
		std::mutex m_Mutex;
		std::map<std::string, PDataSeries> m_Entities;

	public:

		CDataSeriesHandler();
		virtual ~CDataSeriesHandler();

		bool hasDataSeries(const std::string& sDataSeriesUUID);
		PDataSeries findDataSeries(const std::string & sDataSeriesUUID, bool bFailIfNotExistent);

		PDataSeries createDataSeries(const std::string & sName);
		
		void unloadDataSeries (const std::string& sDataSeriesUUID);
		void unloadAllEntities();

		uint64_t getMemoryUsageInBytes();
		
	};

	
}


#endif //__AMC_DATASERIESHANDLER
