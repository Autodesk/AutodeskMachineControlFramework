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

#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

namespace AMCTest {

	inline void require(bool condition, const std::string& message)
	{
		if (!condition)
			throw std::runtime_error(message);
	}

	inline void requireCounter(const char* signal, int64_t actual, uint32_t expected)
	{
		if (actual != expected)
			throw std::runtime_error(std::string(signal) + " expected counter " + std::to_string(expected)
				+ ", received " + std::to_string(actual));
	}

	// Wait in short intervals so a test can still be stopped during an injected delay.
	template<class Environment>
	void delay(const Environment& environment, int64_t milliseconds)
	{
		require(milliseconds >= 0, "Negative delay");
		while (milliseconds > 0 && !environment->CheckForTermination()) {
			const auto slice = static_cast<uint32_t>(milliseconds > 50 ? 50 : milliseconds);
			environment->Sleep(slice);
			milliseconds -= slice;
		}
	}

	template<class Environment, class Handler>
	void requireSignal(const Environment& environment, const std::string& name, uint32_t timeoutMS, Handler& handler)
	{
		require(timeoutMS > 0, "Expected a positive signal timeout");
		require(environment->WaitForSignal(name, timeoutMS, handler), "Timed out waiting for " + name);
	}
}
