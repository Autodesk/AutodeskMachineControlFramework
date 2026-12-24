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

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS 'AS IS' AND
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


#ifndef __AMC_API_HANDLER_LIBRARY
#define __AMC_API_HANDLER_LIBRARY

#include "amc_api_handler.hpp"
#include "amc_api_response.hpp"
#include "amc_systemstate.hpp"
#include "libmcdata_dynamic.hpp"

#include <map>

namespace AMC {

	// Read-only access to library kinds, entries and their version trees. Changes go through the user interface
	// events of the plugins, which check the permissions.
	class CAPIHandler_Library : public CAPIHandler {
	private:
		PSystemState m_pSystemState;

		LibMCData::PLibraryKind findKind(const std::string& sSchemaType);
		LibMCData::PLibraryEntry findEntry(LibMCData::PLibraryKind pKind, const std::string& sEntryUUID);

		std::string resolveUserName(LibMCData::PLoginHandler pLoginHandler, const std::string& sUserUUID, std::map<std::string, std::string>& userNameCache);

		void handleListKindsRequest(CJSONWriter& writer);
		void handleListEntriesRequest(CJSONWriter& writer, const std::string& sSchemaType, bool bIncludeArchived);
		void handleListVersionsRequest(CJSONWriter& writer, const std::string& sSchemaType, const std::string& sEntryUUID);
		void handleVersionContentRequest(CJSONWriter& writer, const std::string& sSchemaType, const std::string& sEntryUUID, const std::string& sVersionUUID);

	public:

		CAPIHandler_Library(PSystemState pSystemState);

		virtual ~CAPIHandler_Library();

		virtual std::string getBaseURI() override;

		virtual PAPIResponse handleRequest(const std::string& sURI, const eAPIRequestType requestType, CAPIFormFields& pFormFields, const uint8_t* pBodyData, const size_t nBodyDataSize, PAPIAuth pAuth) override;

	};

}

#endif //__AMC_API_HANDLER_LIBRARY
