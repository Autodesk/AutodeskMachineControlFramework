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


#ifndef __AMC_UUIDLIST
#define __AMC_UUIDLIST

#include <memory>
#include <string>
#include <vector>
#include <cstdint>

#define AMC_UUIDLIST_DEFAULTMAXITEMS 1024
#define AMC_UUIDLIST_MAXITEMS 65536
#define AMC_UUIDLIST_UIPARAMETERREFERENCE "uuidlistparameter"

namespace AMC {

	class CUUIDListDefinition;
	typedef std::shared_ptr<CUUIDListDefinition> PUUIDListDefinition;

	class CUUIDList;
	typedef std::shared_ptr<CUUIDList> PUUIDList;

	class CUUIDListDefinition {
	private:

		bool m_bOrdered;
		uint32_t m_nMinItems;
		uint32_t m_nMaxItems;
		std::vector<std::string> m_DefaultItems;

	public:

		CUUIDListDefinition(bool bOrdered, uint32_t nMinItems, uint32_t nMaxItems);

		virtual ~CUUIDListDefinition();

		bool isOrdered() const;
		uint32_t getMinItems() const;
		uint32_t getMaxItems() const;

		void addDefaultItem(const std::string& sUUID);

		// Canonical JSON of the default items. Validated against the declaration.
		std::string getDefaultJSON() const;

		std::string toJSON() const;

	};

	// Immutable list of distinct, non-nil UUIDs in canonical form (lower case, hyphenated).
	// Lists that are declared unordered are kept sorted, so that equal sets have equal values.
	class CUUIDList {
	private:

		std::vector<std::string> m_Items;
		std::vector<std::string> m_SortedItems;

	public:

		CUUIDList(const std::vector<std::string>& items, const CUUIDListDefinition* pDefinition);

		virtual ~CUUIDList();

		static std::string normalizeItem(const std::string& sUUID);

		static std::vector<std::string> parseJSON(const std::string& sJSON);

		static std::string itemsToJSON(const std::vector<std::string>& items);

		static std::string canonicalizeJSON(const std::string& sJSON, const CUUIDListDefinition* pDefinition);

		static PUUIDList makeFromJSON(const std::string& sJSON, const CUUIDListDefinition* pDefinition);

		const std::vector<std::string>& getItems() const;

		size_t getCount() const;

		std::string getUUID(size_t nIndex) const;

		bool contains(const std::string& sUUID) const;

		std::string toJSON() const;

	};

}


#endif //__AMC_UUIDLIST
