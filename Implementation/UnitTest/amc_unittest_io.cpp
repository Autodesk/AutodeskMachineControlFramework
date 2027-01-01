/*++

Copyright (C) 2022 Autodesk Inc.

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

#include "amc_unittest_io.hpp"
#include <iostream>

#include "common_importstream_native.hpp"

using namespace AMCUnitTest;


CUnitTestStdIO::CUnitTestStdIO()
{

}

CUnitTestStdIO::~CUnitTestStdIO()
{

}


void CUnitTestStdIO::logMessageString(const std::string& sMessage)
{
	std::cout << sMessage << std::endl;
}

void CUnitTestStdIO::writeFixedLengthStringLeftAligned(const std::string& sString, size_t nLength)
{
	std::cout << sString;
	if (sString.length() < nLength)
		std::cout << std::string(nLength - sString.length(), ' ');

}

void CUnitTestStdIO::writeFixedLengthStringRightAligned(const std::string& sString, size_t nLength)
{
	if (sString.length() > nLength) {
		std::cout << sString.substr(0, nLength);
	}
	else {
		std::cout << std::string(nLength - sString.length(), ' ') << sString;
	}

}


void CUnitTestStdIO::writeTestResult(const std::string& sGroupName, const std::string& sTestName, uint32_t nTestIndex, uint32_t nTestCount, bool bTestSuccess)
{
	writeFixedLengthStringRightAligned(std::to_string(nTestIndex), 4);
	std::cout << " | ";
	writeFixedLengthStringLeftAligned(sGroupName, 22);
	std::cout << " | ";
	writeFixedLengthStringLeftAligned(sTestName, 33);
	std::cout << "   ";

	if (bTestSuccess) {
		std::cout << "[ SUCCESS ]" << std::endl;
	}
	else {
		std::cout << "[ FAILURE ]" << std::endl;
	}
	

}


void CUnitTestStdIO::writeTestInfo(const std::string& sMessage)
{
	std::cout << "       ";
	writeFixedLengthStringLeftAligned(sMessage, 58);
	std::cout << "   ";
	std::cout << "[ INFO    ] " << std::endl;
}

void CUnitTestStdIO::writeTestWarning(const std::string& sMessage)
{
	std::cout << "       ";
	writeFixedLengthStringLeftAligned(sMessage, 58);
	std::cout << "   ";
	std::cout << "[ WARNING ] " << std::endl;
}

void CUnitTestStdIO::writeTestError(const std::string& sMessage)
{
	std::cout << "       ";
	writeFixedLengthStringLeftAligned(sMessage, 58);
	std::cout << "   ";
	std::cout << "[ ERROR   ] " << std::endl;
}
