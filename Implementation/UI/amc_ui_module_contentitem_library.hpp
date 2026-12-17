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


#ifndef __AMC_UI_MODULE_CONTENTITEM_LIBRARY
#define __AMC_UI_MODULE_CONTENTITEM_LIBRARY

#include "header_protection.hpp"

#ifndef __AMCIMPL_UI_MODULE
#error this header is protected and should only be included in the corresponding implementation CPP files.
#endif

#include "amc_ui_module_contentitem.hpp"
#include "amc_operationsequencehandler.hpp"

#include "pugixml.hpp"

#include <chrono>
#include <map>
#include <mutex>

namespace LibMCData {
	amcDeclareDependingClass(CDataModel, PDataModel);
	amcDeclareDependingClass(CLibraryKind, PLibraryKind);
}

namespace LibMCEnv {
namespace Impl {
	struct sLibraryEnvironment;
}
}

namespace AMC {

	amcDeclareDependingClass(CUIModule_ContentLibrary, PUIModule_ContentLibrary);
	amcDeclareDependingClass(CUIModuleEnvironment, PUIModuleEnvironment);
	amcDeclareDependingClass(CResourcePackage, PResourcePackage);
	amcDeclareDependingClass(CAccessControl, PAccessControl);
	amcDeclareDependingClass(CStateMachineData, PStateMachineData);

	// Browser and editor for the entries of one library kind. Changes are made with custom requests,
	// selecting an entry fires the select event so that the plugin decides when to load it.
	class CUIModule_ContentLibrary : public CUIModule_ContentItem {
	protected:
		std::string m_sKind;
		std::string m_sEditPermission;
		std::string m_sReleasePermission;
		std::string m_sSelectPermission;
		std::string m_sSelectEvent;

		LibMCData::PDataModel m_pDataModel;
		PStateMachineData m_pStateMachineData;
		PResourcePackage m_pResourcePackage;
		POperationSequenceHandler m_pOperationSequenceHandler;
		PAccessControl m_pAccessControl;

		std::mutex m_HeadIDMutex;
		std::chrono::steady_clock::time_point m_LastHeadIDTime;
		int64_t m_nLastHeadID;

		LibMCEnv::Impl::sLibraryEnvironment getEnvironment();
		LibMCData::PLibraryKind findKind();
		bool userHasPermission(PAPIAuth pAuth, const std::string& sPermission);
		void checkPermission(PAPIAuth pAuth, const std::string& sPermission, uint32_t nErrorCode);
		std::string getUserUUID(PAPIAuth pAuth);

		int64_t calculateHeadID();

		void handleLoadEntryRequest(const CAPIJSONRequest& requestData, CJSONWriter& response);
		void handleCommitRequest(PAPIAuth pAuth, const CAPIJSONRequest& requestData, CJSONWriter& response);
		void handleSelectRequest(PAPIAuth pAuth, const CAPIJSONRequest& requestData, CJSONWriter& response, CUIModule_UIEventHandler* pEventHandler);

	public:

		static PUIModule_ContentLibrary makeFromXML(const pugi::xml_node& xmlNode, const std::string& sItemName, const std::string& sModulePath, PUIModuleEnvironment pUIModuleEnvironment);

		CUIModule_ContentLibrary(const std::string& sItemName, const std::string& sModulePath, const std::string& sKind, PUIModuleEnvironment pUIModuleEnvironment);

		virtual ~CUIModule_ContentLibrary();

		void setPermissions(const std::string& sEditPermission, const std::string& sReleasePermission, const std::string& sSelectPermission);
		void setSelectEvent(const std::string& sSelectEvent);

		virtual void populateClientVariables(CParameterHandler* pClientVariableHandler) override;

		virtual std::string findElementPathByUUID(const std::string& sUUID) override;

		virtual std::string getItemType() override;

		virtual void registerFrontendAttributes() override;

		virtual void handleCustomRequest(PAPIAuth pAuth, const std::string& requestType, const CAPIJSONRequest& requestData, CJSONWriter& response, CUIModule_UIEventHandler* pEventHandler) override;

	};

}


#endif //__AMC_UI_MODULE_CONTENTITEM_LIBRARY
