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


#include "amc_uuidlist.hpp"
#include "amc_jsonwriter.hpp"

#include "libmc_exceptiontypes.hpp"
#include "common_utils.hpp"

#include "RapidJSON/document.h"

#include <algorithm>

namespace AMC {

	CUUIDListDefinition::CUUIDListDefinition(bool bOrdered, uint32_t nMinItems, uint32_t nMaxItems)
		: m_bOrdered(bOrdered), m_nMinItems(nMinItems), m_nMaxItems(nMaxItems)
	{
		if ((nMaxItems == 0) || (nMaxItems > AMC_UUIDLIST_MAXITEMS))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLISTDEFINITION, "maxitems must be between 1 and " + std::to_string(AMC_UUIDLIST_MAXITEMS));
		if (nMinItems > nMaxItems)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLISTDEFINITION, "minitems must not exceed maxitems");
	}

	CUUIDListDefinition::~CUUIDListDefinition()
	{
	}

	bool CUUIDListDefinition::isOrdered() const
	{
		return m_bOrdered;
	}

	uint32_t CUUIDListDefinition::getMinItems() const
	{
		return m_nMinItems;
	}

	uint32_t CUUIDListDefinition::getMaxItems() const
	{
		return m_nMaxItems;
	}

	void CUUIDListDefinition::addDefaultItem(const std::string& sUUID)
	{
		m_DefaultItems.push_back(sUUID);
	}

	std::string CUUIDListDefinition::getDefaultJSON() const
	{
		CUUIDList defaultList(m_DefaultItems, this);
		return defaultList.toJSON();
	}

	std::string CUUIDListDefinition::toJSON() const
	{
		CJSONWriter writer;
		writer.addBoolean("ordered", m_bOrdered);
		writer.addInteger("minitems", m_nMinItems);
		writer.addInteger("maxitems", m_nMaxItems);
		return writer.saveToString();
	}


	CUUIDList::CUUIDList(const std::vector<std::string>& items, const CUUIDListDefinition* pDefinition)
	{
		size_t nMaxItems = (pDefinition != nullptr) ? pDefinition->getMaxItems() : AMC_UUIDLIST_MAXITEMS;
		size_t nMinItems = (pDefinition != nullptr) ? pDefinition->getMinItems() : 0;

		if (items.size() > nMaxItems)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLIST, "a UUID list may hold at most " + std::to_string(nMaxItems) + " items, got " + std::to_string(items.size()));
		if (items.size() < nMinItems)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLIST, "a UUID list needs at least " + std::to_string(nMinItems) + " items, got " + std::to_string(items.size()));

		m_Items.reserve(items.size());
		for (auto& sItem : items)
			m_Items.push_back(normalizeItem(sItem));

		m_SortedItems = m_Items;
		std::sort(m_SortedItems.begin(), m_SortedItems.end());
		auto iDuplicate = std::adjacent_find(m_SortedItems.begin(), m_SortedItems.end());
		if (iDuplicate != m_SortedItems.end())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLIST, "duplicate UUID in list: " + *iDuplicate);

		if ((pDefinition != nullptr) && !pDefinition->isOrdered())
			m_Items = m_SortedItems;
	}

	CUUIDList::~CUUIDList()
	{
	}

	std::string CUUIDList::normalizeItem(const std::string& sUUID)
	{
		if (!AMCCommon::CUtils::stringIsUUIDString(sUUID))
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLIST, "invalid UUID in list: " + sUUID);

		std::string sNormalized = AMCCommon::CUtils::normalizeUUIDString(sUUID);
		if (sNormalized == AMCCommon::CUtils::createEmptyUUID())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLIST, "a UUID list must not contain the nil UUID");

		return sNormalized;
	}

	std::vector<std::string> CUUIDList::parseJSON(const std::string& sJSON)
	{
		rapidjson::Document document;
		document.Parse(sJSON.c_str());
		if (document.HasParseError() || !document.IsArray())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLIST, "a UUID list must be a JSON array of strings");

		if (document.Size() > AMC_UUIDLIST_MAXITEMS)
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLIST, "a UUID list may hold at most " + std::to_string(AMC_UUIDLIST_MAXITEMS) + " items");

		std::vector<std::string> items;
		items.reserve(document.Size());
		for (rapidjson::SizeType nIndex = 0; nIndex < document.Size(); nIndex++) {
			auto& entry = document[nIndex];
			if (!entry.IsString())
				throw ELibMCCustomException(LIBMC_ERROR_INVALIDUUIDLIST, "UUID list item " + std::to_string(nIndex + 1) + " is not a string");
			items.push_back(entry.GetString());
		}

		return items;
	}

	std::string CUUIDList::itemsToJSON(const std::vector<std::string>& items)
	{
		std::string sJSON = "[";
		bool bFirst = true;
		for (auto& sItem : items) {
			if (!bFirst)
				sJSON += ",";
			bFirst = false;

			// Items are canonical UUIDs and need no escaping.
			sJSON += "\"" + sItem + "\"";
		}
		sJSON += "]";
		return sJSON;
	}

	std::string CUUIDList::canonicalizeJSON(const std::string& sJSON, const CUUIDListDefinition* pDefinition)
	{
		return makeFromJSON(sJSON, pDefinition)->toJSON();
	}

	PUUIDList CUUIDList::makeFromJSON(const std::string& sJSON, const CUUIDListDefinition* pDefinition)
	{
		return std::make_shared<CUUIDList>(parseJSON(sJSON), pDefinition);
	}

	const std::vector<std::string>& CUUIDList::getItems() const
	{
		return m_Items;
	}

	size_t CUUIDList::getCount() const
	{
		return m_Items.size();
	}

	std::string CUUIDList::getUUID(size_t nIndex) const
	{
		if (nIndex >= m_Items.size())
			throw ELibMCCustomException(LIBMC_ERROR_INVALIDINDEX, "UUID list index " + std::to_string(nIndex));

		return m_Items.at(nIndex);
	}

	bool CUUIDList::contains(const std::string& sUUID) const
	{
		if (!AMCCommon::CUtils::stringIsUUIDString(sUUID))
			return false;

		return std::binary_search(m_SortedItems.begin(), m_SortedItems.end(), AMCCommon::CUtils::normalizeUUIDString(sUUID));
	}

	std::string CUUIDList::toJSON() const
	{
		return itemsToJSON(m_Items);
	}

}
