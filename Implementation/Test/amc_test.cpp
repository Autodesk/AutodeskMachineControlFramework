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

#include "Libraries/cpp-httplib/httplib.h"

#include "amc_test.hpp"
#include "common_utils.hpp"
#include <iostream>
#include <chrono>
#include <thread>
#include <exception>
#include <set>
#include "Support/amc_test_process.hpp"
#include <pugixml.hpp>

using namespace AMCTest;

#define GITHASH_MIN_LENGTH 6
#define GITHASH_MAX_LENGTH 8

#define XMLNS_TESTDEFINITION "http://schemas.autodesk.com/amc/testdefinitions/2020/02"

static std::string getPlatformLibraryExtension()
{
#ifdef _WIN32
	return ".dll";
#elif defined(__APPLE__)
	return ".dylib";
#else
	return ".so";
#endif
}



CTest::CTest(PTestIO pTestIO, const std::string& sPackageConfigurationXML, const std::string& sGitHash)
	: m_pTestIO (pTestIO), m_sGitHash (sGitHash), m_sPackageConfigurationXML (sPackageConfigurationXML)
{
	if (pTestIO.get() == nullptr)
		throw LibMC::ELibMCException(LIBMC_ERROR_INVALIDPARAM, "invalid parameter");

	if (sGitHash.empty())
		throw LibMC::ELibMCException(LIBMC_ERROR_INVALIDGITHASH, "igithash is empty!");

	if ((sGitHash.length() < GITHASH_MIN_LENGTH) || (sGitHash.length() > GITHASH_MAX_LENGTH)) 
		throw LibMC::ELibMCException(LIBMC_ERROR_INVALIDGITHASH, "invalid githash length!");

	for (auto ch : sGitHash) {
		bool bIsHexChar = ((ch >= '0') && (ch <= '9')) || ((ch >= 'a') && (ch <= 'f')) || ((ch >= 'A') && (ch <= 'F'));
		if (!bIsHexChar)
			throw LibMC::ELibMCException(LIBMC_ERROR_INVALIDGITHASH, "invalid git hash: " + sGitHash + "!");
	}



	pugi::xml_document xmlDoc;
	pugi::xml_parse_result result = xmlDoc.load_string(sPackageConfigurationXML.c_str());
	if (!result)
		throw LibMC::ELibMCException(LIBMC_ERROR_COULDNOTPARSETESTDEFINITION, "Could not parse test definition");


	auto amcNode = xmlDoc.child("testdefinition");
	if (amcNode.empty())
		throw LibMC::ELibMCException(LIBMC_ERROR_MISSINGTESTDEFINITIONNODE, "Missing test definition node");

	auto xmlnsAttrib = amcNode.attribute("xmlns");
	if (xmlnsAttrib.empty())
		throw LibMC::ELibMCException(LIBMC_ERROR_MISSINGXMLSCHEMA, "Missing XML Schema");

	std::string xmlns(xmlnsAttrib.as_string());
	if (xmlns != XMLNS_TESTDEFINITION)
		throw LibMC::ELibMCException(LIBMC_ERROR_INVALIDXMLSCHEMA, "Invalid XML Schema: " + xmlns);


	auto librariesNode = amcNode.child("libraries");
	if (librariesNode.empty ())
		throw LibMC::ELibMCException(LIBMC_ERROR_MISSINGLIBRARIESNODE, "Missing libraries node");

	auto libraryNodes = librariesNode.children("library");
	for (auto libraryNode : libraryNodes) {
		auto nameAttrib = libraryNode.attribute("name");
		std::string sName = nameAttrib.as_string();
		if (sName.empty ())
			throw LibMC::ELibMCException(LIBMC_ERROR_MISSINGLIBRARYNAME, "Missing library name");

		auto dllFileNameAttrib = libraryNode.attribute("dll");
		std::string sDLLFileName = dllFileNameAttrib.as_string();
		if (sDLLFileName.empty())
			throw LibMC::ELibMCException(LIBMC_ERROR_MISSINGLIBRARYDLLFILENAME, "Missing library dll file name");

		auto resourcesFileNameAttrib = libraryNode.attribute("resources");
		std::string sResourceFileName = resourcesFileNameAttrib.as_string();

		m_TestLibraries.push_back(std::make_shared<CTestLibrary> (sName, sDLLFileName, sResourceFileName));
	}

	auto testNodes = amcNode.children("test");
	std::set<std::string> names;
	for (auto testNode : testNodes) {
		auto descriptionAttrib = testNode.attribute("description");
		std::string sDescription = descriptionAttrib.as_string();
		if (sDescription.empty ())
			throw LibMC::ELibMCException(LIBMC_ERROR_MISSINGTESTDESCRIPTION, "Missing test description");

		auto pTestDefinition = std::make_shared<CTestDefinition>(sDescription);
		pTestDefinition->name = testNode.attribute("name").as_string(sDescription.c_str());
		if (pTestDefinition->name.empty() || !names.insert(pTestDefinition->name).second)
			throw std::runtime_error("Empty or duplicate test name: " + pTestDefinition->name);
		if (auto timeout = testNode.attribute("timeout"))
			pTestDefinition->timeoutMS = parsePositive(timeout.value(), "test timeout");
		if (std::string(testNode.attribute("isolation").as_string("process")) != "process")
			throw std::runtime_error("Only process isolation is supported");

		auto readOverrides = [](pugi::xml_node parent, std::map<std::string, std::string>& values) {
			for (auto item : parent.children("override")) {
				const std::string path = item.attribute("path").value();
				auto value = item.attribute("value");
				if (path.empty() || !value || !values.emplace(path, value.value()).second)
					throw std::runtime_error("Missing or duplicate parameter override: " + path);
			}
		};
		readOverrides(testNode, pTestDefinition->overrides);
		if (auto restart = testNode.child("restart")) {
			if (restart.next_sibling("restart"))
				throw std::runtime_error("Only one restart is allowed per test");
			pTestDefinition->restart = true;
			readOverrides(restart, pTestDefinition->restartOverrides);
		}

		auto instanceNodes = testNode.children("instance");
		for (auto instanceNode : instanceNodes) {
			auto instanceNameAttrib = instanceNode.attribute("name");
			std::string sInstanceName = instanceNameAttrib.as_string();
			if (sInstanceName.empty ())
				throw LibMC::ELibMCException(LIBMC_ERROR_MISSINGTESTINSTANCENAME, "Missing test instance name");

			pTestDefinition->addInstance(sInstanceName);	
		}

		if (!pTestDefinition->hasInstances ())
			throw LibMC::ELibMCException(LIBMC_ERROR_TESTDEFINITIONHASNOINSTANCES, "Test definition has no instances");


		for (auto expectation : testNode.children("expect")) {
			const std::string instance = expectation.attribute("instance").value();
			const std::string state = expectation.attribute("state").value();
			auto machine = amcNode.find_child_by_attribute("statemachine", "name", instance.c_str());
			bool failed = state == machine.attribute("failedstate").value();
			if (machine.empty() || state.empty() || (!failed && state != machine.attribute("successstate").value()))
				throw std::runtime_error("Expected a declared terminal state for " + instance + ": " + state);
			pTestDefinition->expect(instance, failed);
		}
		m_TestDefinitions.push_back(pTestDefinition);
	}
	if (m_TestDefinitions.empty())
		throw std::runtime_error("Test definition contains no tests");

}

CTest::~CTest()
{
	m_pContext = nullptr;
	m_pWrapper = nullptr;
	m_pDataModel = nullptr;
	m_pDataWrapper = nullptr;

}

void onLogMessage(const char* pLogMessage, const char* pSubSystem, LibMCData::eLogLevel eLogLevel, const char* pTimeStamp, LibMCData_pvoid pUserData)
{
	if ((pLogMessage != nullptr) && (pSubSystem != nullptr) && (pTimeStamp != nullptr) && (pUserData != nullptr)) {
		std::string sLogMessage(pLogMessage);
		std::string sSubSystem(pSubSystem);
		std::string sTimeStamp(pTimeStamp);
		CTest* pTest = (CTest*)pUserData;

		pTest->log(sTimeStamp + " | " + sLogMessage);
	}
}

void CTest::executeBlocking(const PTestDefinition& pTestDefinition, uint32_t nTimeoutMS, bool restarting)
{
	m_pContext = nullptr;
	m_pWrapper = nullptr;
	m_pDataModel = nullptr;
	m_pDataWrapper = nullptr;

	uint32_t nMajorDataVersion = 0;
	uint32_t nMinorDataVersion = 0;
	uint32_t nMicroDataVersion = 0;

	uint32_t nMajorFrameworkVersion = 0;
	uint32_t nMinorFrameworkVersion = 0;
	uint32_t nMicroFrameworkVersion = 0;

	std::string sLibraryExtension = getPlatformLibraryExtension();

	log ("Loading data model...");
	std::string sDataModelLibraryPath = runtimePath(m_sGitHash + "_core_libmcdata" + sLibraryExtension);
	std::string sCoreLibraryPath = runtimePath(m_sGitHash + "_core_libmc" + sLibraryExtension);
	std::string sCoreLibraryResourcePath = runtimePath(m_sGitHash + "_core.data");
	std::string sTestOutputDirectory = "./";

	m_pDataWrapper = LibMCData::CWrapper::loadLibrary(sDataModelLibraryPath);
	m_pDataWrapper->GetVersion(nMajorDataVersion, nMinorDataVersion, nMicroDataVersion);

	log("Found data model interface " + std::to_string(nMajorDataVersion) + "." + std::to_string(nMinorDataVersion) + "." + std::to_string(nMicroDataVersion));

	m_pDataModel = m_pDataWrapper->CreateDataModelInstance();

	log("Initialising Database...");
	m_pDataModel->InitialiseDatabase(sTestOutputDirectory, LibMCData::eDataBaseType::SqLite, sTestOutputDirectory + "output.db");

	m_pDataModel->SetLogCallback(onLogMessage, this);

	log("Loading framework...");
	m_pWrapper = LibMC::CWrapper::loadLibrary(sCoreLibraryPath);
	m_pWrapper->GetVersion(nMajorFrameworkVersion, nMinorFrameworkVersion, nMicroFrameworkVersion);
	log("Found framework interface " + std::to_string(nMajorFrameworkVersion) + "." + std::to_string(nMinorFrameworkVersion) + "." + std::to_string(nMicroFrameworkVersion));

	m_pWrapper->InjectComponent("LibMCData", m_pDataWrapper->GetSymbolLookupMethod());

	log("Initializing framework...");
	auto pContext = m_pWrapper->CreateMCContext(m_pDataModel);

	pContext->RegisterLibraryPath("core", sCoreLibraryPath, sCoreLibraryResourcePath);
	for (const auto& pLibrary : m_TestLibraries) {
		const auto path = pLibrary->getDLLFileName(m_sGitHash);
		if (!AMCCommon::CUtils::fileOrPathExistsOnDisk(path))
			throw std::runtime_error("Missing test library: " + path);
		pContext->RegisterLibraryPath(pLibrary->getName(), path, pLibrary->getResourceFileName(m_sGitHash));
	}

	pContext->Log("Parsing package configuration", LibMC::eLogSubSystem::System, LibMC::eLogLevel::Message);
	pContext->ParseConfiguration(m_sPackageConfigurationXML);
	const auto& overrides = restarting ? pTestDefinition->restartOverrides : pTestDefinition->overrides;
	for (const auto& entry : overrides)
		pContext->SetParameterOverride(entry.first, entry.second);

	{
		auto sDescription = pTestDefinition->getDescription();
		pContext->Log("Running Test " + sDescription + "...", LibMC::eLogSubSystem::Testing, LibMC::eLogLevel::Message);
		auto instanceNames = pTestDefinition->getInstances();

		size_t started = 0;
		std::exception_ptr failure;
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(nTimeoutMS);
		try {
			for (const auto& name : instanceNames) {
				pContext->StartInstanceThread(name);
				++started;
			}
			for (;;) {
				bool complete = true;
				for (const auto& name : instanceNames) {
					bool failed = pContext->InstanceStateHasFailed(name);
					bool succeeded = pContext->InstanceStateIsSuccessful(name);
					if (failed && !pTestDefinition->expectsFailure(name))
						throw CInstanceFailure(sDescription + ": failed instance " + name);
					if (succeeded && pTestDefinition->expectsFailure(name))
						throw CInstanceFailure(sDescription + ": unexpected success of " + name);
					if (!succeeded && !failed)
						complete = false;
				}
				if (std::chrono::steady_clock::now() >= deadline)
					throw CTestTimeout(sDescription + ": timed out after " + std::to_string(nTimeoutMS) + " ms");
				if (complete)
					break;
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
		}
		catch (...) {
			failure = std::current_exception();
		}

		// A partial startup or one failed termination must not strand the other workers.
		while (started) {
			const auto& name = instanceNames[--started];
			try {
				pContext->TerminateInstanceThread(name);
				log("Stopped instance " + name);
			}
			catch (...) {
				log("Failed to stop instance " + name);
				if (!failure)
					failure = std::current_exception();
			}
		}
		if (failure)
			std::rethrow_exception(failure);

	}


	pContext->Log("Testing finished", LibMC::eLogSubSystem::System, LibMC::eLogLevel::Message);
}


void CTest::log(const std::string& sMessage)
{
	m_pTestIO->logMessageString(sMessage);
}
