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


Abstract: This is a stub class definition of CUUIDList

*/

#include "libmcenv_uuidlist.hpp"
#include "libmcenv_interfaceexception.hpp"

#include "libmc_exceptiontypes.hpp"

#include <algorithm>

using namespace LibMCEnv::Impl;

/*************************************************************************************************************************
 Class definition of CUUIDList 
**************************************************************************************************************************/

CUUIDList::CUUIDList()
{
}

CUUIDList::CUUIDList(AMC::PUUIDList pUUIDList)
{
	if (pUUIDList.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

	m_Items = pUUIDList->getItems();
}

CUUIDList::~CUUIDList()
{
}

void CUUIDList::translateUUIDListErrors(const std::function<void()>& operation)
{
	try {
		operation();
	}
	catch (ELibMCInterfaceException& E) {
		if (E.getErrorCode() == LIBMC_ERROR_INVALIDINDEX)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDUUIDLISTINDEX, E.what());
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDUUIDLIST, E.what());
	}
}

AMC::PUUIDList CUUIDList::makeUUIDList(const AMC::CUUIDListDefinition* pDefinition)
{
	AMC::PUUIDList pUUIDList;
	translateUUIDListErrors([&]() {
		pUUIDList = std::make_shared<AMC::CUUIDList>(m_Items, pDefinition);
	});
	return pUUIDList;
}

LibMCEnv_uint32 CUUIDList::GetCount()
{
	return (LibMCEnv_uint32)m_Items.size();
}

std::string CUUIDList::GetUUID(const LibMCEnv_uint32 nIndex)
{
	if (nIndex >= m_Items.size())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDUUIDLISTINDEX, "UUID list index " + std::to_string(nIndex));

	return m_Items.at(nIndex);
}

bool CUUIDList::Contains(const std::string & sUUID)
{
	std::string sNormalizedUUID;
	try {
		sNormalizedUUID = AMC::CUUIDList::normalizeItem(sUUID);
	}
	catch (ELibMCInterfaceException&) {
		return false;
	}

	return std::find(m_Items.begin(), m_Items.end(), sNormalizedUUID) != m_Items.end();
}

void CUUIDList::Add(const std::string & sUUID)
{
	std::string sNormalizedUUID;
	translateUUIDListErrors([&]() {
		sNormalizedUUID = AMC::CUUIDList::normalizeItem(sUUID);
	});

	if (std::find(m_Items.begin(), m_Items.end(), sNormalizedUUID) != m_Items.end())
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDUUIDLIST, "duplicate UUID in list: " + sNormalizedUUID);
	if (m_Items.size() >= AMC_UUIDLIST_MAXITEMS)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDUUIDLIST, "a UUID list may hold at most " + std::to_string(AMC_UUIDLIST_MAXITEMS) + " items");

	m_Items.push_back(sNormalizedUUID);
}

bool CUUIDList::Remove(const std::string & sUUID)
{
	std::string sNormalizedUUID;
	try {
		sNormalizedUUID = AMC::CUUIDList::normalizeItem(sUUID);
	}
	catch (ELibMCInterfaceException&) {
		return false;
	}

	auto iIter = std::find(m_Items.begin(), m_Items.end(), sNormalizedUUID);
	if (iIter == m_Items.end())
		return false;

	m_Items.erase(iIter);
	return true;
}

void CUUIDList::Clear()
{
	m_Items.clear();
}

std::string CUUIDList::ToJSON()
{
	return AMC::CUUIDList::itemsToJSON(m_Items);
}
