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


Abstract: This is a stub class definition of CMachineConfigurationAssetIterator

*/

#include "libmcenv_machineconfigurationassetiterator.hpp"
#include "libmcenv_configurationiterator.hpp"
#include "libmcenv_interfaceexception.hpp"

// Include custom headers here.
#include "libmcenv_machineconfigurationasset.hpp"

using namespace LibMCEnv::Impl;

/*************************************************************************************************************************
 Class definition of CMachineConfigurationAssetIterator 
**************************************************************************************************************************/

CMachineConfigurationAssetIterator::CMachineConfigurationAssetIterator(LibMCData::PMachineConfigurationAssetIterator pIterator, LibMCData::PDataModel pDataModel)
	: m_pIterator(pIterator), m_pDataModel(pDataModel)
{
	if (pIterator.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);
}

CMachineConfigurationAssetIterator::~CMachineConfigurationAssetIterator()
{
}

bool CMachineConfigurationAssetIterator::MoveNext()
{
	return m_pIterator->MoveNext();
}

bool CMachineConfigurationAssetIterator::MovePrevious()
{
	return m_pIterator->MovePrevious();
}

LibMCEnv_uint64 CMachineConfigurationAssetIterator::Count()
{
	return m_pIterator->Count();
}

IMachineConfigurationAsset * CMachineConfigurationAssetIterator::GetCurrent()
{
	auto pCurrentAsset = m_pIterator->GetCurrent();
	if (pCurrentAsset.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDITERATOR);

	return new CMachineConfigurationAsset(pCurrentAsset, m_pDataModel);
}

IIterator* CMachineConfigurationAssetIterator::Clone()
{
	return new CMachineConfigurationAssetIterator(cloneConfigurationIterator(m_pIterator), m_pDataModel);
}
