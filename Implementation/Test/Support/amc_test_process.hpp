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

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

namespace AMCTest {

	struct sProcessResult {
		int exitCode = -1;
		bool timedOut = false;
		std::string output;
	};

	std::filesystem::path executablePath();

	inline std::string runtimePath(const std::string& filename)
	{
		const auto directory = executablePath().parent_path();
		const auto local = directory / filename;
		// SDK test plugins live in Testing alongside the runner. Core and driver
		// libraries are shared with the server in Dist.
		if (directory.filename() == "Testing" && !std::filesystem::exists(local))
			return (directory.parent_path() / "Dist" / filename).string();
		return local.string();
	}

	// Pass arguments directly to the executable. No shell is involved.
	sProcessResult runProcess(const std::filesystem::path& executable, const std::vector<std::string>& arguments,
		const std::filesystem::path& workingDirectory, std::chrono::milliseconds timeout);
}
