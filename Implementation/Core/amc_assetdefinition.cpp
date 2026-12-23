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


#include "amc_assetdefinition.hpp"
#include "amc_jsonwriter.hpp"

#include "libmc_exceptiontypes.hpp"

#include <algorithm>
#include <cctype>

namespace AMC {

	static std::string assetDefinitionToLower(const std::string& sValue)
	{
		std::string sResult = sValue;
		std::transform(sResult.begin(), sResult.end(), sResult.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		return sResult;
	}

	static std::string assetDefinitionTrim(const std::string& sValue)
	{
		size_t nStart = sValue.find_first_not_of(" \t\r\n");
		if (nStart == std::string::npos)
			return "";
		size_t nEnd = sValue.find_last_not_of(" \t\r\n");
		return sValue.substr(nStart, nEnd - nStart + 1);
	}

	CAssetDefinition::CAssetDefinition(const std::string& sAssetClass, const std::string& sAccept, uint64_t nMaxSize, const std::string& sDefaultResource)
		: m_sAssetClass(sAssetClass), m_sAccept(sAccept), m_nMaxSize(nMaxSize), m_sDefaultResource(sDefaultResource)
	{
		if (!assetClassIsValid(sAssetClass))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDASSETDEFINITION, "invalid assetclass: " + sAssetClass);
		if (nMaxSize == 0)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDASSETDEFINITION, "maxsize must be positive");
	}

	CAssetDefinition::~CAssetDefinition()
	{
	}

	bool CAssetDefinition::assetClassIsValid(const std::string& sAssetClass)
	{
		if (sAssetClass.empty() || (sAssetClass.length() > AMC_ASSET_MAXCLASSLENGTH))
			return false;

		bool bSegmentIsEmpty = true;
		for (char cChar : sAssetClass) {
			if (cChar == '.') {
				if (bSegmentIsEmpty)
					return false;
				bSegmentIsEmpty = true;
			}
			else if (((cChar >= 'a') && (cChar <= 'z')) || ((cChar >= '0') && (cChar <= '9')) || (cChar == '_')) {
				bSegmentIsEmpty = false;
			}
			else {
				return false;
			}
		}

		return !bSegmentIsEmpty;
	}

	std::string CAssetDefinition::getAssetClass()
	{
		return m_sAssetClass;
	}

	std::string CAssetDefinition::getAccept()
	{
		return m_sAccept;
	}

	uint64_t CAssetDefinition::getMaxSize()
	{
		return m_nMaxSize;
	}

	std::string CAssetDefinition::getDefaultResource()
	{
		return m_sDefaultResource;
	}

	bool CAssetDefinition::fileNameIsAccepted(const std::string& sFileName, const std::string& sMimeType)
	{
		std::string sAccept = assetDefinitionTrim(m_sAccept);
		if (sAccept.empty())
			return true;

		std::string sLowerFileName = assetDefinitionToLower(sFileName);
		std::string sLowerMimeType = assetDefinitionToLower(sMimeType);

		size_t nStart = 0;
		while (nStart <= sAccept.length()) {
			size_t nEnd = sAccept.find(',', nStart);
			if (nEnd == std::string::npos)
				nEnd = sAccept.length();

			std::string sEntry = assetDefinitionToLower(assetDefinitionTrim(sAccept.substr(nStart, nEnd - nStart)));
			if (!sEntry.empty()) {
				if (sEntry[0] == '.') {
					if ((sLowerFileName.length() >= sEntry.length()) &&
						(sLowerFileName.compare(sLowerFileName.length() - sEntry.length(), sEntry.length(), sEntry) == 0))
						return true;
				}
				else if (sEntry == sLowerMimeType) {
					return true;
				}
			}

			nStart = nEnd + 1;
		}

		return false;
	}

	std::string CAssetDefinition::toJSON()
	{
		CJSONWriter writer;
		writer.addString("assetclass", m_sAssetClass);
		writer.addString("accept", m_sAccept);
		writer.addInteger("maxsize", (int64_t)m_nMaxSize);
		writer.addString("defaultresource", m_sDefaultResource);
		return writer.saveToString();
	}

}
