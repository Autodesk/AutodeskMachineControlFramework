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

#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

// Only fixed operations in the test's private working directory. Never invoke a shell.
int main(int argc, char** argv)
{
#ifdef _WIN32
	_setmode(_fileno(stdout), _O_BINARY);
	_setmode(_fileno(stderr), _O_BINARY);
#endif
	const std::string mode = argc > 1 ? argv[1] : "success";
	if (mode == "success")
		return 0;
	if (mode == "failure")
		return 7;
	if (mode == "exit127")
		return 127;
	if (mode == "wait" || mode == "split" || mode == "ignore")
	{
#ifndef _WIN32
		if (mode == "ignore")
			std::signal(SIGTERM, SIG_IGN);
#endif
		if (mode == "split")
		{
			std::cout << "first" << std::flush;
			std::cerr << "second" << std::flush;
		}
		std::ofstream("ready").close();
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
		while (!std::filesystem::exists("release"))
		{
			if (std::chrono::steady_clock::now() >= deadline)
				return 8;
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
		if (mode == "split")
		{
			std::cout << " part\n";
			std::cerr << " part\n";
		}
		else
			std::cout << "released\n";
		std::ofstream("done").close();
		return 0;
	}
	if (mode == "report")
	{
		std::ofstream result("result.bin", std::ios::binary);
		for (int i = 2; i < argc; ++i)
			result << "[" << argv[i] << "]";
		const char* value = std::getenv("AMC_PROCESS_TEST");
		result << (value ? value : "<unset>");
		return result.flush() ? 0 : 9;
	}
	if (mode == "output")
	{
		std::cout << "alpha\r\n\nbeta\nomega";
		std::cerr << "warning\nlast";
		return 0;
	}
	if (mode == "large")
	{
		const std::string block(4096, 'z');
		for (int i = 0; i < 64; ++i)
		{
			std::cout << block;
			std::cerr << block;
		}
		std::cout << "\nend\n";
		std::cerr << "\ncomplete\n";
		return 0;
	}
	if (mode == "sum")
	{
		std::ifstream input("input.bin");
		std::string header;
		if (!std::getline(input, header) || header != "Reading")
			return 13;
		int value;
		int64_t sum = 0;
		while (input >> value)
			sum += value;
		if (!input.eof())
			return 14;
		std::ofstream result("result.bin", std::ios::binary);
		result << sum << '\n';
		return result.flush() ? 0 : 15;
	}
	if (mode == "copy")
	{
		std::ifstream input("input.bin", std::ios::binary);
		if (!input)
			return 10;
		std::ofstream result("result.bin", std::ios::binary);
		if (input.peek() != std::char_traits<char>::eof())
			result << input.rdbuf();
		return result.flush() ? 0 : 11;
	}
	return 12;
}
