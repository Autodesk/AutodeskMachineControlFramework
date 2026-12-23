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


Abstract: This is the class declaration of CMachineConfigurationAsset

*/


#ifndef __LIBMCDATA_MACHINECONFIGURATIONASSET
#define __LIBMCDATA_MACHINECONFIGURATIONASSET

#include "libmcdata_interfaces.hpp"

// Parent classes
#include "libmcdata_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.
#include "amcdata_sqlhandler.hpp"

#include <memory>

namespace LibMCData {
namespace Impl {


/*************************************************************************************************************************
 Class declaration of CMachineConfigurationAsset 
**************************************************************************************************************************/

class CMachineConfigurationAsset : public virtual IMachineConfigurationAsset, public virtual CBase {
private:

	std::string m_sUUID;
	std::string m_sTypeUUID;
	std::string m_sStreamUUID;
	std::string m_sSHA256;
	std::string m_sAssetClass;
	std::string m_sFileName;
	std::string m_sMimeType;
	uint64_t m_nSize;
	std::string m_sDescription;
	std::string m_sOrigin;
	std::string m_sUserUUID;
	std::string m_sTimestamp;

public:

	CMachineConfigurationAsset(const std::string& sUUID, const std::string& sTypeUUID, const std::string& sStreamUUID, const std::string& sSHA256, const std::string& sAssetClass,
		const std::string& sFileName, const std::string& sMimeType, uint64_t nSize, const std::string& sDescription, const std::string& sOrigin, const std::string& sUserUUID, const std::string& sTimestamp);

	virtual ~CMachineConfigurationAsset();

	static CMachineConfigurationAsset* makeFrom(CMachineConfigurationAsset* pAsset);

	// Column list matching makeFromStatement, for SELECT statements on machineconfiguration_assets.
	static std::string getSelectColumns();
	static std::shared_ptr<CMachineConfigurationAsset> makeFromStatement(AMCData::CSQLStatement* pStatement);

	static std::shared_ptr<CMachineConfigurationAsset> findByUUID(AMCData::PSQLHandler pSQLHandler, const std::string& sTypeUUID, const std::string& sAssetUUID);
	static std::shared_ptr<CMachineConfigurationAsset> findBySHA256(AMCData::PSQLHandler pSQLHandler, const std::string& sTypeUUID, const std::string& sSHA256);

	std::string GetUUID() override;

	std::string GetTypeUUID() override;

	std::string GetStreamUUID() override;

	std::string GetSHA256() override;

	std::string GetAssetClass() override;

	std::string GetFileName() override;

	std::string GetMimeType() override;

	LibMCData_uint64 GetSize() override;

	std::string GetDescription() override;

	std::string GetOrigin() override;

	std::string GetUserUUID() override;

	std::string GetTimestamp() override;

};

} // namespace Impl
} // namespace LibMCData

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCDATA_MACHINECONFIGURATIONASSET
