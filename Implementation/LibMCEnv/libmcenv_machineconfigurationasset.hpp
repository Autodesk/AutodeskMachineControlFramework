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


#ifndef __LIBMCENV_MACHINECONFIGURATIONASSET
#define __LIBMCENV_MACHINECONFIGURATIONASSET

#include "libmcenv_interfaces.hpp"

// Parent classes
#include "libmcenv_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.
#include "libmcdata_dynamic.hpp"

#include <vector>

namespace LibMCEnv {
namespace Impl {


/*************************************************************************************************************************
 Class declaration of CMachineConfigurationAsset 
**************************************************************************************************************************/

class CMachineConfigurationAsset : public virtual IMachineConfigurationAsset, public virtual CBase {
private:

	LibMCData::PMachineConfigurationAsset m_pDataAsset;

	// May be null, then the content can not be read.
	LibMCData::PDataModel m_pDataModel;

public:

	CMachineConfigurationAsset(LibMCData::PMachineConfigurationAsset pDataAsset, LibMCData::PDataModel pDataModel);

	virtual ~CMachineConfigurationAsset();

	LibMCData::PMachineConfigurationAsset getDataAsset();

	// Reads the content from storage and verifies it against the SHA256 of the asset.
	static void readVerifiedContent(LibMCData::PMachineConfigurationAsset pDataAsset, LibMCData::PDataModel pDataModel, std::vector<uint8_t>& buffer);

	std::string GetUUID() override;

	std::string GetTypeUUID() override;

	std::string GetAssetClass() override;

	std::string GetFileName() override;

	std::string GetMimeType() override;

	LibMCEnv_uint64 GetSize() override;

	std::string GetSHA256() override;

	std::string GetOrigin() override;

	std::string GetUserUUID() override;

	std::string GetTimestamp() override;

	std::string GetDescription() override;

	std::string GetStreamUUID() override;

	void ReadData(LibMCEnv_uint64 nBufferBufferSize, LibMCEnv_uint64* pBufferNeededCount, LibMCEnv_uint8 * pBufferBuffer) override;

	IWorkingFile * WriteToWorkingDirectory(IWorkingDirectory* pWorkingDirectory, const std::string & sFileName) override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_MACHINECONFIGURATIONASSET
