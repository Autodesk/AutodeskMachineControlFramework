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

#include "libmcenv_libraryentryversion.hpp"
#include "libmcenv_interfaceexception.hpp"

using namespace LibMCEnv::Impl;

CLibraryEntryVersion::CLibraryEntryVersion(LibMCData::PLibraryEntryVersion pVersion)
	: m_pVersion(pVersion)
{
	if (pVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
}

CLibraryEntryVersion::~CLibraryEntryVersion()
{
}

LibMCData::PLibraryEntryVersion CLibraryEntryVersion::getDataVersion()
{
	return m_pVersion;
}

std::string CLibraryEntryVersion::GetUUID()
{
	return m_pVersion->GetUUID();
}

std::string CLibraryEntryVersion::GetEntryUUID()
{
	return m_pVersion->GetEntryUUID();
}

LibMCEnv_uint32 CLibraryEntryVersion::GetVersionNumber()
{
	return m_pVersion->GetVersionNumber();
}

LibMCEnv_uint32 CLibraryEntryVersion::GetSchemaVersion()
{
	return m_pVersion->GetSchemaVersion();
}

std::string CLibraryEntryVersion::GetParentUUID()
{
	return m_pVersion->GetParentUUID();
}

std::string CLibraryEntryVersion::GetRestoredFromUUID()
{
	return m_pVersion->GetRestoredFromUUID();
}

std::string CLibraryEntryVersion::GetElevatedFromUUID()
{
	return m_pVersion->GetElevatedFromUUID();
}

std::string CLibraryEntryVersion::GetName()
{
	return m_pVersion->GetName();
}

bool CLibraryEntryVersion::IsReleased()
{
	return m_pVersion->IsReleased();
}

std::string CLibraryEntryVersion::GetSettingsXML()
{
	return m_pVersion->GetSettingsXML();
}

std::string CLibraryEntryVersion::GetSequencesXML()
{
	return m_pVersion->GetSequencesXML();
}

std::string CLibraryEntryVersion::GetUserUUID()
{
	return m_pVersion->GetUserUUID();
}

std::string CLibraryEntryVersion::GetTimestamp()
{
	return m_pVersion->GetTimestamp();
}

CLibraryEntryVersionIterator::CLibraryEntryVersionIterator(LibMCData::PLibraryEntryVersionIterator pIterator)
{
	if (pIterator.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

	while (pIterator->MoveNext())
		m_List.push_back(std::make_shared<CLibraryEntryVersion>(pIterator->GetCurrent()));
}

CLibraryEntryVersionIterator::~CLibraryEntryVersionIterator()
{
}

ILibraryEntryVersion* CLibraryEntryVersionIterator::GetCurrent()
{
	if ((m_nCurrentIndex < 0) || (m_nCurrentIndex >= (int32_t)m_List.size()))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDITERATOR);

	auto pVersion = std::dynamic_pointer_cast<CLibraryEntryVersion>(m_List[m_nCurrentIndex]);
	if (pVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDCAST);

	return new CLibraryEntryVersion(pVersion->getDataVersion());
}

CLibraryEntryVersionIterator::CLibraryEntryVersionIterator()
{
}

IIterator* CLibraryEntryVersionIterator::Clone()
{
	auto pNewIterator = std::make_unique<CLibraryEntryVersionIterator>();
	for (auto pBase : m_List)
		pNewIterator->m_List.push_back(pBase);
	return pNewIterator.release();
}
