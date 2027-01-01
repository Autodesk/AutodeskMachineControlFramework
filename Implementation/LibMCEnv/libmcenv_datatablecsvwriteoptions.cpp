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


Abstract: This is a stub class definition of CDataTableCSVWriteOptions

*/

#include "libmcenv_datatablecsvwriteoptions.hpp"
#include "libmcenv_interfaceexception.hpp"

// Include custom headers here.
#include "amc_constants.hpp"

using namespace LibMCEnv::Impl;

/*************************************************************************************************************************
 Class definition of CDataTableCSVWriteOptions 
**************************************************************************************************************************/

CDataTableCSVWriteOptions::CDataTableCSVWriteOptions()
    : m_sSeparator(DATATABLE_DEFAULTCSVSEPARATOR)
{
}

CDataTableCSVWriteOptions::~CDataTableCSVWriteOptions()
{

}

std::string CDataTableCSVWriteOptions::GetSeparator()
{
    return m_sSeparator;
}

void CDataTableCSVWriteOptions::SetSeparator(const std::string & sSeparator)
{
    if (sSeparator.length() == 0)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDCSVSEPARATOR, "empty CSV separator");

    if (sSeparator.length() > 1)
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDCSVSEPARATOR, "invalid CSV separator: " + sSeparator);

    char ch = sSeparator.at(0);
    if ((ch < DATATABLE_MINCSVSEPARATOR) || (ch >= DATATABLE_MAXCSVSEPARATOR))
        throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDCSVSEPARATOR, "CSV separator must be printable ASCII");

    m_sSeparator = ch;
}

