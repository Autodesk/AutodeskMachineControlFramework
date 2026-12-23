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

#include "libmcenv_librarygroup.hpp"
#include "libmcenv_interfaceexception.hpp"

using namespace LibMCEnv::Impl;

CLibraryGroup::CLibraryGroup(LibMCData::PLibraryGroup pGroup)
	: m_pGroup(pGroup)
{
	if (pGroup.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
}

CLibraryGroup::~CLibraryGroup()
{
}

LibMCData::PLibraryGroup CLibraryGroup::getDataGroup()
{
	return m_pGroup;
}

std::string CLibraryGroup::GetUUID()
{
	return m_pGroup->GetUUID();
}

std::string CLibraryGroup::GetName()
{
	return m_pGroup->GetName();
}

LibMCEnv_int64 CLibraryGroup::GetSortOrder()
{
	return m_pGroup->GetSortOrder();
}

CLibraryGroupIterator::CLibraryGroupIterator(LibMCData::PLibraryGroupIterator pIterator)
{
	if (pIterator.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

	while (pIterator->MoveNext())
		m_List.push_back(std::make_shared<CLibraryGroup>(pIterator->GetCurrent()));
}

CLibraryGroupIterator::~CLibraryGroupIterator()
{
}

ILibraryGroup* CLibraryGroupIterator::GetCurrent()
{
	if ((m_nCurrentIndex < 0) || (m_nCurrentIndex >= (int32_t)m_List.size()))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDITERATOR);

	auto pGroup = std::dynamic_pointer_cast<CLibraryGroup>(m_List[m_nCurrentIndex]);
	if (pGroup.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDCAST);

	return new CLibraryGroup(pGroup->getDataGroup());
}

CLibraryGroupIterator::CLibraryGroupIterator()
{
}

IIterator* CLibraryGroupIterator::Clone()
{
	auto pNewIterator = std::make_unique<CLibraryGroupIterator>();
	for (auto pBase : m_List)
		pNewIterator->m_List.push_back(pBase);
	return pNewIterator.release();
}
