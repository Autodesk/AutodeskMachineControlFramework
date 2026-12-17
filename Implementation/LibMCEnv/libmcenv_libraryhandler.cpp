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

#include "libmcenv_libraryhandler.hpp"
#include "libmcenv_librarykind.hpp"
#include "libmcenv_interfaceexception.hpp"

using namespace LibMCEnv::Impl;

CLibraryHandler::CLibraryHandler(const sLibraryEnvironment& environment)
	: m_Environment(environment)
{
	if ((environment.m_pDataModel.get() == nullptr) || (environment.m_pStateMachineData.get() == nullptr))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
}

CLibraryHandler::~CLibraryHandler()
{
}

AMC::PConfigurationRegistry CLibraryHandler::getRegistry()
{
	return m_Environment.m_pStateMachineData->getConfigurationRegistry();
}

ILibraryKind* CLibraryHandler::RegisterKind(const std::string& sSchemaType, const std::string& sName)
{
	auto pKind = m_Environment.m_pDataModel->FindLibraryKindBySchema(sSchemaType);
	if (pKind.get() == nullptr)
		pKind = m_Environment.m_pDataModel->CreateLibraryKind(sSchemaType, sName);

	return new CLibraryKind(m_Environment, pKind);
}

ILibraryKind* CLibraryHandler::FindKind(const std::string& sSchemaType)
{
	auto pKind = m_Environment.m_pDataModel->FindLibraryKindBySchema(sSchemaType);
	if (pKind.get() == nullptr)
		return nullptr;

	return new CLibraryKind(m_Environment, pKind);
}

ILibraryKindIterator* CLibraryHandler::ListKinds()
{
	return new CLibraryKindIterator(m_Environment, m_Environment.m_pDataModel->ListLibraryKinds());
}

void CLibraryHandler::SetCapability(const std::string& sKey, const std::string& sValue)
{
	CLibraryCommon::checkRequirementKey(sKey);
	CLibraryCommon::checkItemValue(sValue);
	getRegistry()->setCapability(sKey, sValue);
}

bool CLibraryHandler::HasCapability(const std::string& sKey)
{
	std::string sValue;
	return getRegistry()->getCapability(sKey, sValue);
}

std::string CLibraryHandler::GetCapability(const std::string& sKey)
{
	std::string sValue;
	if (!getRegistry()->getCapability(sKey, sValue))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "machine capability is not declared: " + sKey);
	return sValue;
}

std::string CLibraryHandler::CreateConfigurationSnapshot()
{
	return CLibraryCommon::createSnapshot(m_Environment);
}
