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


#ifndef __LIBMCENV_LIBRARYHANDLER
#define __LIBMCENV_LIBRARYHANDLER

#include "libmcenv_interfaces.hpp"

#include "libmcenv_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

#include "libmcenv_librarycommon.hpp"

namespace LibMCEnv {
namespace Impl {

class CLibraryHandler : public virtual ILibraryHandler, public virtual CBase {
private:

	sLibraryEnvironment m_Environment;

	AMC::PConfigurationRegistry getRegistry();

public:

	CLibraryHandler(const sLibraryEnvironment& environment);

	virtual ~CLibraryHandler();

	ILibraryKind* RegisterKind(const std::string& sSchemaType, const std::string& sName) override;

	ILibraryKind* FindKind(const std::string& sSchemaType) override;

	ILibraryKindIterator* ListKinds() override;

	void SetCapability(const std::string& sKey, const std::string& sValue) override;

	bool HasCapability(const std::string& sKey) override;

	std::string GetCapability(const std::string& sKey) override;

	std::string CreateConfigurationSnapshot() override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_LIBRARYHANDLER
