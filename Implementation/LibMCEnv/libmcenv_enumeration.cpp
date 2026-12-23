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


Abstract: This is a stub class definition of CEnumeration

*/

#include "libmcenv_enumeration.hpp"
#include "libmcenv_interfaceexception.hpp"

#include "libmc_exceptiontypes.hpp"

using namespace LibMCEnv::Impl;

/*************************************************************************************************************************
 Class definition of CEnumeration 
**************************************************************************************************************************/

CEnumeration::CEnumeration(AMC::PEnumDefinition pEnumDefinition)
	: m_pEnumDefinition(pEnumDefinition)
{
	if (pEnumDefinition.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
}

CEnumeration::~CEnumeration()
{
}

void CEnumeration::translateEnumErrors(const std::function<void()>& operation)
{
	try {
		operation();
	}
	catch (ELibMCInterfaceException& E) {
		switch (E.getErrorCode()) {
		case LIBMC_ERROR_ENUMOPTIONRETIRED:
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_ENUMOPTIONRETIRED, E.what());
		case LIBMC_ERROR_ENUMERATIONNOTFOUND:
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_ENUMERATIONNOTFOUND, E.what());
		case LIBMC_ERROR_INVALIDINDEX:
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDENUMOPTIONINDEX, E.what());
		default:
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDENUMVALUE, E.what());
		}
	}
}

LibMCEnv::eEnumerationOptionStatus CEnumeration::convertStatus(AMC::eEnumOptionStatus status)
{
	switch (status) {
	case AMC::eEnumOptionStatus::Deprecated: return LibMCEnv::eEnumerationOptionStatus::Deprecated;
	case AMC::eEnumOptionStatus::Retired: return LibMCEnv::eEnumerationOptionStatus::Retired;
	default: return LibMCEnv::eEnumerationOptionStatus::Active;
	}
}

std::string CEnumeration::GetName()
{
	return m_pEnumDefinition->getName();
}

std::string CEnumeration::GetDescription()
{
	return m_pEnumDefinition->getDescription();
}

LibMCEnv_uint32 CEnumeration::GetOptionCount()
{
	return (LibMCEnv_uint32)m_pEnumDefinition->getOptionCount();
}

void CEnumeration::GetOption(const LibMCEnv_uint32 nIndex, std::string & sValue, std::string & sCaption, LibMCEnv::eEnumerationOptionStatus & eStatus)
{
	translateEnumErrors([&]() {
		auto& option = m_pEnumDefinition->getOption(nIndex);
		sValue = option.m_sValue;
		sCaption = option.m_sCaption;
		eStatus = convertStatus(option.m_Status);
	});
}

bool CEnumeration::HasOption(const std::string & sValue)
{
	return m_pEnumDefinition->hasOption(sValue);
}

LibMCEnv::eEnumerationOptionStatus CEnumeration::GetOptionStatus(const std::string & sValue)
{
	LibMCEnv::eEnumerationOptionStatus eStatus = LibMCEnv::eEnumerationOptionStatus::Active;
	translateEnumErrors([&]() {
		eStatus = convertStatus(m_pEnumDefinition->getOptionStatus(sValue));
	});
	return eStatus;
}

std::string CEnumeration::GetOptionCaption(const std::string & sValue)
{
	std::string sCaption;
	translateEnumErrors([&]() {
		sCaption = m_pEnumDefinition->getOptionCaption(sValue);
	});
	return sCaption;
}

std::string CEnumeration::ResolveValue(const std::string & sValue)
{
	std::string sResolvedValue;
	translateEnumErrors([&]() {
		sResolvedValue = m_pEnumDefinition->resolveValue(sValue);
	});
	return sResolvedValue;
}
