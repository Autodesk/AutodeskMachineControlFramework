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

#include "amc_test_definition.hpp"
#include <algorithm>

using namespace AMCTest;

uint32_t AMCTest::parsePositive(const std::string& value, const std::string& option)
{
	if (value.empty() || value.size() > 10 || value.find_first_not_of("0123456789") != std::string::npos)
		throw std::runtime_error("Invalid " + option + ": " + value);
	auto number = std::stoull(value);
	if (!number || number > UINT32_MAX - 30001)
		throw std::runtime_error("Out of range " + option + ": " + value);
	return static_cast<uint32_t>(number);
}

CTestDefinition::CTestDefinition(const std::string& sDescription)
	: m_sDescription (sDescription)
{

}

CTestDefinition::~CTestDefinition()
{

}

void CTestDefinition::addInstance(const std::string& sInstanceName)
{
	if (std::find(m_Instances.begin(), m_Instances.end(), sInstanceName) != m_Instances.end())
		throw std::runtime_error("Duplicate instance " + sInstanceName);
	m_Instances.push_back(sInstanceName);
}

void CTestDefinition::expect(const std::string& instance, bool failure)
{
	if (std::find(m_Instances.begin(), m_Instances.end(), instance) == m_Instances.end())
		throw std::runtime_error("Expectation for unselected instance " + instance);
	if (!m_ExpectFailure.emplace(instance, failure).second)
		throw std::runtime_error("Duplicate expectation for " + instance);
}

bool CTestDefinition::expectsFailure(const std::string& instance) const
{
	auto it = m_ExpectFailure.find(instance);
	return it != m_ExpectFailure.end() && it->second;
}

bool CTestDefinition::hasInstances()
{
	return !m_Instances.empty();
}

std::string CTestDefinition::getDescription()
{
	return m_sDescription;
}

std::vector<std::string>& CTestDefinition::getInstances()
{
	return m_Instances;
}
