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


#ifndef __AMC_ASSETDEFINITION
#define __AMC_ASSETDEFINITION

#include <memory>
#include <string>
#include <vector>
#include <cstdint>

#define AMC_ASSET_DEFAULTMAXSIZE (256ULL * 1024ULL * 1024ULL)
#define AMC_ASSET_MAXCLASSLENGTH 128

namespace AMC {

	class CAssetDefinition;
	typedef std::shared_ptr<CAssetDefinition> PAssetDefinition;

	class CAssetDefinition {
	private:

		std::string m_sAssetClass;
		std::string m_sAccept;
		uint64_t m_nMaxSize;
		std::string m_sDefaultResource;

	public:

		CAssetDefinition(const std::string& sAssetClass, const std::string& sAccept, uint64_t nMaxSize, const std::string& sDefaultResource);

		virtual ~CAssetDefinition();

		// Lower-case segments of letters, digits and underscores, separated by dots, e.g. scanlab.correction.
		static bool assetClassIsValid(const std::string& sAssetClass);

		std::string getAssetClass();

		// Comma-separated list of accepted file name extensions (".ct5") or mime types; empty accepts all.
		std::string getAccept();

		uint64_t getMaxSize();

		std::string getDefaultResource();

		bool fileNameIsAccepted(const std::string& sFileName, const std::string& sMimeType);

		std::string toJSON();

	};

}


#endif //__AMC_ASSETDEFINITION
