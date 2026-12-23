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

#include "libmcdriver_scanlab_sdkjournal.hpp"

#include <stdexcept>

using namespace LibMCDriver_ScanLab::Impl;

// Size of the explicit stream buffer of the SDK call journal, in bytes.
#define SCANLAB_JOURNALSTREAMBUFFERSIZE (1024 * 1024)
#define SCANLAB_JOURNALFLUSHINTERVALINSECONDS 1


CScanLabSDKJournal::CScanLabSDKJournal(const std::string& sDebugFileName)
{
	// pubsetbuf on a basic_filebuf is only guaranteed to take effect before the file is opened.
	m_StreamBuffer.resize(SCANLAB_JOURNALSTREAMBUFFERSIZE);
	m_CStream.rdbuf()->pubsetbuf(m_StreamBuffer.data(), (std::streamsize) m_StreamBuffer.size());

	m_CStream.open(sDebugFileName, std::ios::out);
	if (!m_CStream.is_open())
		throw std::runtime_error("could not create sdk debug log: " + sDebugFileName);

	m_LastFlushTime = std::chrono::steady_clock::now();
}

CScanLabSDKJournal::~CScanLabSDKJournal()
{
	m_CStream.flush();
}

void CScanLabSDKJournal::writeCLine(const std::string& sLine)
{
	std::lock_guard<std::mutex> lockGuard(m_Mutex);
	// Deliberately '\n' instead of std::endl: std::endl flushes to the OS on every line, and the
	// journal records every SDK call. On list-heavy paths (millions of microvectors) that is
	// millions of write syscalls and dominates the list download time. The stream is explicitly
	// buffered in the constructor and flushed in the destructor and at most once per interval instead.
	// The journal file lives in a working directory that is deleted at shutdown, so it can only
	// be inspected while the driver runs; the timed flush keeps it close to the last SDK call.
	m_CStream << sLine << '\n';

	auto now = std::chrono::steady_clock::now();
	if ((now - m_LastFlushTime) >= std::chrono::seconds(SCANLAB_JOURNALFLUSHINTERVALINSECONDS)) {
		m_CStream.flush();
		m_LastFlushTime = now;
	}

}


void CScanLabSDKJournal::logCall(const std::string& sFunctionName, const std::string& sCParameters)
{
	writeCLine(sFunctionName + "(" + sCParameters + ");");
}

std::string CScanLabSDKJournal::getVariableSuffix(const std::string& sVariableBaseName)
{
	auto iIter = m_DefinedVariables.find(sVariableBaseName);
	if (iIter == m_DefinedVariables.end()) {
		m_DefinedVariables.insert(std::make_pair (sVariableBaseName, 1));
		return "1";
	}
	else {
		iIter->second++;
		return std::to_string(iIter->second);
	}
}


std::string CScanLabSDKJournal::defineDoubleVariable(const std::string& sVariableBaseName)
{
	std::string sVariableName = sVariableBaseName + getVariableSuffix (sVariableBaseName);

	writeCLine("double " + sVariableName + ";");
	return sVariableName;
}

std::string CScanLabSDKJournal::defineUint32Variable(const std::string& sVariableBaseName)
{
	std::string sVariableName = sVariableBaseName + getVariableSuffix(sVariableBaseName);

	writeCLine("uint32_t " + sVariableName + ";");
	return sVariableName;

}

std::string CScanLabSDKJournal::defineInt32Variable(const std::string& sVariableBaseName)
{
	std::string sVariableName = sVariableBaseName + getVariableSuffix(sVariableBaseName);

	writeCLine("int32_t " + sVariableName + ";");
	return sVariableName;

}

std::string CScanLabSDKJournal::escapeString(const std::string& sString)
{
	return "\"" + sString + "\"";
}
