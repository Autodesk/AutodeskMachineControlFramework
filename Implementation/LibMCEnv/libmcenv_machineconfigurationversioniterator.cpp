/*++

Copyright (C) 2020 Autodesk Inc.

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


Abstract: This is a stub class definition of CMachineConfigurationVersionIterator

*/

#include "libmcenv_machineconfigurationversioniterator.hpp"
#include "libmcenv_configurationiterator.hpp"
#include "libmcenv_interfaceexception.hpp"

// Include custom headers here.


using namespace LibMCEnv::Impl;

/*************************************************************************************************************************
 Class definition of CMachineConfigurationVersionIterator 
**************************************************************************************************************************/

CMachineConfigurationVersionIterator::CMachineConfigurationVersionIterator(LibMCData::PMachineConfigurationVersionIterator pMachineConfigurationVersionIterator)
    : m_pMachineConfigurationVersionIterator(pMachineConfigurationVersionIterator)
{
    if (pMachineConfigurationVersionIterator.get() == nullptr)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
}

CMachineConfigurationVersionIterator::~CMachineConfigurationVersionIterator()
{
}

bool CMachineConfigurationVersionIterator::MoveNext()
{
	return m_pMachineConfigurationVersionIterator->MoveNext();
}

bool CMachineConfigurationVersionIterator::MovePrevious()
{
	return m_pMachineConfigurationVersionIterator->MovePrevious();
}

LibMCEnv_uint64 CMachineConfigurationVersionIterator::Count()
{
	return m_pMachineConfigurationVersionIterator->Count();
}

IMachineConfigurationVersion * CMachineConfigurationVersionIterator::GetCurrent()
{
    auto pCurrentConfigurationVersion = m_pMachineConfigurationVersionIterator->GetCurrent();

	if (pCurrentConfigurationVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCDATA_ERROR_INVALIDITERATOR);

	return new CMachineConfigurationVersion(pCurrentConfigurationVersion);
}

IMachineConfigurationVersionIterator* CMachineConfigurationVersionIterator::Clone()
{
	return new CMachineConfigurationVersionIterator(cloneConfigurationIterator(m_pMachineConfigurationVersionIterator));
}

