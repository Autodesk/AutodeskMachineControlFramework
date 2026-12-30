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


Abstract: This is a stub class definition of CMachineConfigurationType

*/

#include "libmcenv_machineconfigurationtype.hpp"
#include "libmcenv_interfaceexception.hpp"

// Include custom headers here.
#include "libmcenv_machineconfigurationxsd.hpp"
#include "libmcenv_machineconfigurationxsditerator.hpp"
#include "libmcenv_machineconfigurationversion.hpp"
#include "libmcenv_machineconfigurationversioniterator.hpp"
#include "libmcenv_machineconfiguration.hpp"
#include "libmcenv_machineconfigurationasset.hpp"
#include "libmcenv_machineconfigurationassetiterator.hpp"
#include "libmcenv_machineconfigurationleaf.hpp"
#include "libmcenv_scalarfunction.hpp"
#include "libmcenv_enumeration.hpp"
#include "libmcenv_uuidlist.hpp"
#include "libmcenv_xmldocument.hpp"
#include "amc_parametergroup.hpp"
#include "amc_assetdefinition.hpp"
#include "amc_configurationlineage.hpp"
#include "common_utils.hpp"
#include "common_chrono.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <variant>
#include <vector>

using namespace LibMCEnv::Impl;

// Must match the name length limit of CMachineConfigurationVersion.
#define MACHINECONFIGURATIONTYPE_MAXVERSIONNAMELENGTH 256
// Same nil user that the data model records for default configurations.
#define MACHINECONFIGURATIONTYPE_SYSTEMUSERUUID "00000000-0000-0000-0000-000000000000"

namespace {

	struct SConfigurationParameterMapping {
		std::string m_sStateMachine;
		std::string m_sGroup;
		std::string m_sParameter;
		std::string m_sPath;
		std::string m_sDescription;
		std::string m_sDefaultValue;
		AMC::eParameterDataType m_DataType;
		AMC::PParameterGroup m_pGroup;
		AMC::PScalarFunctionDefinition m_pScalarFunctionDefinition;
		AMC::PAssetDefinition m_pAssetDefinition;
		AMC::PEnumDefinition m_pEnumDefinition;
		AMC::PUUIDListDefinition m_pUUIDListDefinition;
	};

	std::vector<std::string> splitConfigurationPath(const std::string& sPath)
	{
		std::vector<std::string> segments;
		size_t nStart = 0;
		while (nStart <= sPath.length()) {
			auto nSeparator = sPath.find('/', nStart);
			auto sSegment = (nSeparator == std::string::npos) ? sPath.substr(nStart) : sPath.substr(nStart, nSeparator - nStart);
			if (sSegment.empty() || !AMC::CXMLDocumentNodeInstance::checkXMLNodeName(sSegment))
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "invalid machine configuration path: " + sPath);
			segments.push_back(sSegment);
			if (nSeparator == std::string::npos)
				break;
			nStart = nSeparator + 1;
		}
		return segments;
	}

	std::vector<SConfigurationParameterMapping> collectConfigurationParameterMappings(AMC::PStateMachineData pStateMachineData, const std::string& sSchema, bool bAllowEmpty = false)
	{
		if (pStateMachineData.get() == nullptr)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "machine configuration parameter synchronization is not available in this environment");

		std::vector<SConfigurationParameterMapping> mappings;
		std::map<std::string, std::string> pathOwners;

		for (auto& handlerEntry : pStateMachineData->getParameterHandlers()) {
			auto pHandler = handlerEntry.second;
			for (uint32_t nGroupIndex = 0; nGroupIndex < pHandler->getGroupCount(); nGroupIndex++) {
				auto pGroup = pHandler->getGroup(nGroupIndex);
				for (uint32_t nParameterIndex = 0; nParameterIndex < pGroup->getParameterCount(); nParameterIndex++) {
					std::string sParameterName, sDescription, sDefaultValue;
					pGroup->getParameterInfo(nParameterIndex, sParameterName, sDescription, sDefaultValue);

					std::string sMappingSchema, sMappingPath;
					if (!pGroup->getParameterConfigurationMapping(sParameterName, sMappingSchema, sMappingPath) || (sMappingSchema != sSchema))
						continue;

					splitConfigurationPath(sMappingPath);

					std::string sOwner = handlerEntry.first + "." + pGroup->getName() + "." + sParameterName;
					auto iOwner = pathOwners.find(sMappingPath);
					if (iOwner != pathOwners.end())
						throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "duplicate machine configuration path " + sSchema + "/" + sMappingPath + " mapped by " + iOwner->second + " and " + sOwner);
					pathOwners.insert(std::make_pair(sMappingPath, sOwner));

					SConfigurationParameterMapping mapping;
					mapping.m_sStateMachine = handlerEntry.first;
					mapping.m_sGroup = pGroup->getName();
					mapping.m_sParameter = sParameterName;
					mapping.m_sPath = sMappingPath;
					mapping.m_sDescription = sDescription;
					mapping.m_sDefaultValue = sDefaultValue;
					mapping.m_DataType = pGroup->getParameterDataTypeByName(sParameterName);
					mapping.m_pGroup = pGroup;
					mapping.m_pScalarFunctionDefinition = pGroup->getScalarFunctionDefinitionByName(sParameterName);
					mapping.m_pAssetDefinition = pGroup->getAssetDefinitionByName(sParameterName);
					mapping.m_pEnumDefinition = pGroup->getEnumDefinitionByName(sParameterName);
					mapping.m_pUUIDListDefinition = pGroup->getUUIDListDefinitionByName(sParameterName);
					mappings.push_back(mapping);
				}
			}
		}

		if (mappings.empty() && !bAllowEmpty)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "no state-machine parameters are mapped to machine configuration schema " + sSchema);

		for (auto& left : mappings) {
			for (auto& right : mappings) {
				if ((left.m_sPath.length() < right.m_sPath.length()) &&
					(right.m_sPath.compare(0, left.m_sPath.length(), left.m_sPath) == 0) &&
					(right.m_sPath[left.m_sPath.length()] == '/'))
					throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "machine configuration path may not be both a value and a parent path: " + left.m_sPath);
			}
		}

		return mappings;
	}

	size_t getXSDElementOrder(const std::string& sXSDString, const std::string& sElementName)
	{
		auto nDoubleQuoted = sXSDString.find("name=\"" + sElementName + "\"");
		auto nSingleQuoted = sXSDString.find("name='" + sElementName + "'");
		return (std::min)(nDoubleQuoted, nSingleQuoted);
	}

	void sortMappingsByXSDOrder(std::vector<SConfigurationParameterMapping>& mappings, const std::string& sXSDString)
	{
		std::stable_sort(mappings.begin(), mappings.end(), [&sXSDString](const SConfigurationParameterMapping& left, const SConfigurationParameterMapping& right) {
			auto leftSegments = splitConfigurationPath(left.m_sPath);
			auto rightSegments = splitConfigurationPath(right.m_sPath);
			auto nCommonCount = (std::min)(leftSegments.size(), rightSegments.size());
			for (size_t nIndex = 0; nIndex < nCommonCount; nIndex++) {
				if (leftSegments[nIndex] == rightSegments[nIndex])
					continue;
				auto nLeftOrder = getXSDElementOrder(sXSDString, leftSegments[nIndex]);
				auto nRightOrder = getXSDElementOrder(sXSDString, rightSegments[nIndex]);
				if (nLeftOrder != nRightOrder)
					return nLeftOrder < nRightOrder;
				return leftSegments[nIndex] < rightSegments[nIndex];
			}
			return leftSegments.size() < rightSegments.size();
		});
	}

	// Paths found in valueOverrides take the stored value instead of the state-machine parameter default.
	// Scalar function values are scalar function JSON, asset values are asset UUIDs that must exist in pDataType.
	std::string buildConfigurationFromParameterDefaults(AMC::PStateMachineData pStateMachineData, const std::string& sSchema, const std::string& sTypeName, const std::string& sXSDString, uint32_t nXSDVersion, const std::map<std::string, std::string>& valueOverrides = {}, LibMCData::PMachineConfigurationType pDataType = nullptr, bool bAllowEmpty = false)
	{
		auto mappings = collectConfigurationParameterMappings(pStateMachineData, sSchema, bAllowEmpty);
		sortMappingsByXSDOrder(mappings, sXSDString);

		auto pDocument = std::make_shared<AMC::CXMLDocumentInstance>();
		pDocument->createEmptyDocument("Configuration", sSchema);
		auto pNameSpace = pDocument->GetDefaultNamespace();
		auto pRoot = pDocument->GetRootNode();
		pRoot->AddAttribute(pNameSpace, "Version", std::to_string(nXSDVersion) + ".0");
		pRoot->AddAttribute(pNameSpace, "TypeName", sTypeName);

		for (auto& mapping : mappings) {
			auto pNode = pRoot;
			for (auto& sSegment : splitConfigurationPath(mapping.m_sPath)) {
				auto pChild = pNode->FindChild(pNameSpace.get(), sSegment, false);
				if (pChild.get() == nullptr)
					pChild = pNode->AddChild(pNameSpace, sSegment);
				pNode = pChild;
			}
			auto iOverride = valueOverrides.find(mapping.m_sPath);
			std::string sValue = (iOverride != valueOverrides.end()) ? iOverride->second : mapping.m_sDefaultValue;

			switch (mapping.m_DataType) {
			case AMC::eParameterDataType::ScalarFunction: {
				std::vector<AMC::sScalarFunctionPoint> points;
				CScalarFunction::translateScalarFunctionErrors([&]() {
					points = AMC::CScalarFunction::parseJSON(sValue);
					if (mapping.m_pScalarFunctionDefinition.get() != nullptr)
						mapping.m_pScalarFunctionDefinition->validatePoints(points);
				});
				std::string sXUnit = (mapping.m_pScalarFunctionDefinition.get() != nullptr) ? mapping.m_pScalarFunctionDefinition->getXUnit() : "";
				std::string sYUnit = (mapping.m_pScalarFunctionDefinition.get() != nullptr) ? mapping.m_pScalarFunctionDefinition->getYUnit() : "";
				CMachineConfigurationLeaf::writeScalarFunction(pDocument.get(), pNode.get(), points, sXUnit, sYUnit);
				break;
			}

			case AMC::eParameterDataType::Asset: {
				LibMCData::PMachineConfigurationAsset pAsset;
				if (AMCCommon::CUtils::stringIsNonEmptyUUIDString(sValue)) {
					if (pDataType.get() == nullptr)
						throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "asset references require a machine configuration type");
					pAsset = pDataType->FindAssetByUUID(AMCCommon::CUtils::normalizeUUIDString(sValue));
					if (pAsset.get() == nullptr)
						throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, mapping.m_sPath + ": " + sValue);
				}
				CMachineConfigurationLeaf::writeAssetReference(pDocument.get(), pNode.get(), pAsset);
				break;
			}

			case AMC::eParameterDataType::UUIDList: {
				AMC::PUUIDList pUUIDList;
				CUUIDList::translateUUIDListErrors([&]() {
					pUUIDList = AMC::CUUIDList::makeFromJSON(sValue, mapping.m_pUUIDListDefinition.get());
				});
				CMachineConfigurationLeaf::writeUUIDList(pDocument.get(), pNode.get(), pUUIDList->getItems());
				break;
			}

			case AMC::eParameterDataType::Enum:
				if (mapping.m_pEnumDefinition.get() != nullptr) {
					CEnumeration::translateEnumErrors([&]() {
						mapping.m_pEnumDefinition->checkSelectableValue(sValue);
					});
				}
				pNode->AddAttribute(pNameSpace, "value", sValue);
				break;

			default:
				pNode->AddAttribute(pNameSpace, "value", sValue);
			}

			if (!mapping.m_sDescription.empty())
				pNode->AddAttribute(pNameSpace, "description", mapping.m_sDescription);
		}

		return pDocument->SaveToString(true);
	}

	using TConfigurationValue = std::variant<std::string, int64_t, double, bool>;

	struct SValidatedConfigurationValue {
		SConfigurationParameterMapping m_Mapping;
		TConfigurationValue m_Value;
	};

	TConfigurationValue readConfigurationValue(CMachineConfiguration& configuration, const SConfigurationParameterMapping& mapping)
	{
		switch (mapping.m_DataType) {
		case AMC::eParameterDataType::String:
			return configuration.GetStringParameter(mapping.m_sPath);
		case AMC::eParameterDataType::UUID:
			return AMCCommon::CUtils::normalizeUUIDString(configuration.GetStringParameter(mapping.m_sPath));
		case AMC::eParameterDataType::Integer:
			return configuration.GetIntegerParameter(mapping.m_sPath, (std::numeric_limits<int64_t>::min)(), (std::numeric_limits<int64_t>::max)());
		case AMC::eParameterDataType::Double:
			return configuration.GetDoubleParameter(mapping.m_sPath, -(std::numeric_limits<double>::max)(), (std::numeric_limits<double>::max)());
		case AMC::eParameterDataType::Bool:
			return configuration.GetBoolParameter(mapping.m_sPath);
		case AMC::eParameterDataType::ScalarFunction:
			return configuration.readScalarFunction(mapping.m_sPath, mapping.m_pScalarFunctionDefinition)->toJSON();
		case AMC::eParameterDataType::Asset:
			return configuration.readAssetUUID(mapping.m_sPath, mapping.m_pAssetDefinition);
		case AMC::eParameterDataType::Enum: {
			// Retired keys are read as their replacement.
			std::string sStoredValue = configuration.GetStringParameter(mapping.m_sPath);
			if (mapping.m_pEnumDefinition.get() == nullptr)
				return sStoredValue;
			std::string sResolvedValue;
			CEnumeration::translateEnumErrors([&]() {
				sResolvedValue = mapping.m_pEnumDefinition->resolveValue(sStoredValue);
			});
			return sResolvedValue;
		}
		case AMC::eParameterDataType::UUIDList:
			return configuration.readUUIDList(mapping.m_sPath, mapping.m_pUUIDListDefinition)->toJSON();
		default:
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "unsupported runtime parameter type");
		}
	}

	bool configurationHasLeaf(CMachineConfiguration& configuration, const SConfigurationParameterMapping& mapping)
	{
		switch (mapping.m_DataType) {
		case AMC::eParameterDataType::ScalarFunction:
		case AMC::eParameterDataType::Asset:
		case AMC::eParameterDataType::UUIDList:
			return configuration.hasLeafNode(mapping.m_sPath);
		default:
			return configuration.HasParameter(mapping.m_sPath);
		}
	}

	// Returns the value in the string form used by buildConfigurationFromParameterDefaults.
	std::string readConfigurationValueAsString(CMachineConfiguration& configuration, const SConfigurationParameterMapping& mapping)
	{
		auto value = readConfigurationValue(configuration, mapping);
		switch (mapping.m_DataType) {
		case AMC::eParameterDataType::ScalarFunction:
		case AMC::eParameterDataType::Asset:
		case AMC::eParameterDataType::Enum:
		case AMC::eParameterDataType::UUIDList:
			return std::get<std::string>(value);
		default:
			return configuration.GetStringParameter(mapping.m_sPath);
		}
	}

	struct SConfigurationMigration {
		std::map<std::string, std::string> m_StoredValues;
		std::vector<std::string> m_AddedPaths;
		std::vector<std::string> m_ResetPaths;
	};

	// Keeps every stored value that is still valid for its mapped parameter. Paths missing in the base version
	// are added with the parameter default, and stored values that no longer parse (e.g. after a type change)
	// are reset to the parameter default.
	SConfigurationMigration collectMigratedValues(CMachineConfiguration& baseConfiguration, const std::vector<SConfigurationParameterMapping>& mappings)
	{
		SConfigurationMigration migration;
		for (auto& mapping : mappings) {
			if (!configurationHasLeaf(baseConfiguration, mapping)) {
				migration.m_AddedPaths.push_back(mapping.m_sPath);
				continue;
			}

			try {
				migration.m_StoredValues.insert(std::make_pair(mapping.m_sPath, readConfigurationValueAsString(baseConfiguration, mapping)));
			}
			catch (std::exception&) {
				migration.m_ResetPaths.push_back(mapping.m_sPath);
			}
		}
		return migration;
	}

	std::string joinPaths(const std::vector<std::string>& paths)
	{
		std::string sResult;
		for (auto& sPath : paths) {
			if (!sResult.empty())
				sResult += ", ";
			sResult += sPath;
		}
		return sResult;
	}

	// Validates all mapped values first, then writes them, so that a failing value leaves the parameters untouched.
	uint32_t applyConfigurationToParameters(AMC::PStateMachineData pStateMachineData, const std::string& sSchema, CMachineConfiguration& configuration, const std::string& sSourceDescription, bool bLibraryDocument)
	{
		auto mappings = collectConfigurationParameterMappings(pStateMachineData, sSchema, bLibraryDocument);
		std::vector<SValidatedConfigurationValue> values;
		std::vector<SConfigurationParameterMapping> missingMappings;
		values.reserve(mappings.size());

		for (auto& mapping : mappings) {
			std::string sTarget = mapping.m_sStateMachine + "." + mapping.m_sGroup + "." + mapping.m_sParameter;
			if (!configurationHasLeaf(configuration, mapping)) {
				if (bLibraryDocument) {
					missingMappings.push_back(mapping);
					continue;
				}
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, sSourceDescription + " of " + sSchema + " has no value for " + mapping.m_sPath + " mapped by " + sTarget + ". Increase the XSD version passed to EnsureXSDVersionFromParameterDefaults so the active configuration is migrated.");
			}

			SValidatedConfigurationValue value;
			value.m_Mapping = mapping;
			try {
				value.m_Value = readConfigurationValue(configuration, mapping);
			}
			catch (std::exception& e) {
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "could not apply " + sSchema + "/" + mapping.m_sPath + " to " + sTarget + ": " + e.what());
			}
			values.push_back(value);
		}

		for (auto& value : values) {
			auto& mapping = value.m_Mapping;
			if ((mapping.m_DataType != AMC::eParameterDataType::Enum) || (mapping.m_pEnumDefinition.get() == nullptr))
				continue;

			std::string sStoredValue = configuration.GetStringParameter(mapping.m_sPath);
			std::string sResolvedValue = std::get<std::string>(value.m_Value);
			if (sStoredValue != sResolvedValue)
				pStateMachineData->reportWarning(sSchema + "/" + mapping.m_sPath + ": retired option " + sStoredValue + " is read as " + sResolvedValue);
			else if (mapping.m_pEnumDefinition->getOptionStatus(sResolvedValue) == AMC::eEnumOptionStatus::Deprecated)
				pStateMachineData->reportWarning(sSchema + "/" + mapping.m_sPath + ": option " + sResolvedValue + " is deprecated");
		}

		for (auto& value : values) {
			auto& mapping = value.m_Mapping;
			switch (mapping.m_DataType) {
			case AMC::eParameterDataType::String:
			case AMC::eParameterDataType::UUID:
			case AMC::eParameterDataType::ScalarFunction:
			case AMC::eParameterDataType::Asset:
			case AMC::eParameterDataType::Enum:
			case AMC::eParameterDataType::UUIDList:
				mapping.m_pGroup->setParameterValueByName(mapping.m_sParameter, std::get<std::string>(value.m_Value));
				break;
			case AMC::eParameterDataType::Integer:
				mapping.m_pGroup->setIntParameterValueByName(mapping.m_sParameter, std::get<int64_t>(value.m_Value));
				break;
			case AMC::eParameterDataType::Double:
				mapping.m_pGroup->setDoubleParameterValueByName(mapping.m_sParameter, std::get<double>(value.m_Value));
				break;
			case AMC::eParameterDataType::Bool:
				mapping.m_pGroup->setBoolParameterValueByName(mapping.m_sParameter, std::get<bool>(value.m_Value));
				break;
			default:
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "unsupported runtime parameter type");
			}
		}

		// A library entry written by an older schema lacks newer parameters; those fall back to the declared default.
		for (auto& mapping : missingMappings)
			mapping.m_pGroup->setParameterValueByName(mapping.m_sParameter, mapping.m_sDefaultValue);

		return (uint32_t)values.size();
	}

}

/*************************************************************************************************************************
 Class definition of CMachineConfigurationType 
**************************************************************************************************************************/
CMachineConfigurationType::CMachineConfigurationType(LibMCData::PMachineConfigurationType pMachineConfigurationType, AMC::PStateMachineData pStateMachineData, LibMCData::PDataModel pDataModel, AMC::PResourcePackage pResourcePackage)
	: m_pMachineConfigurationType (pMachineConfigurationType), m_pStateMachineData (pStateMachineData), m_pDataModel (pDataModel), m_pResourcePackage (pResourcePackage)
{
	if (pMachineConfigurationType.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);	
}

CMachineConfigurationType::~CMachineConfigurationType()
{
}

std::string CMachineConfigurationType::GetUUID()
{
	return m_pMachineConfigurationType->GetUUID();
}

std::string CMachineConfigurationType::GetName()
{
	return m_pMachineConfigurationType->GetName();
}

std::string CMachineConfigurationType::GetSchemaType()
{
	return m_pMachineConfigurationType->GetSchemaType();
}

std::string CMachineConfigurationType::GetTimestamp()
{
	return m_pMachineConfigurationType->GetTimestamp();
}

IMachineConfigurationXSD* CMachineConfigurationType::GetLatestXSD()
{
	auto pConfigurationXSD = m_pMachineConfigurationType->GetLatestXSD();

	if (pConfigurationXSD.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationXSD(pConfigurationXSD);
}

IMachineConfigurationXSDIterator* CMachineConfigurationType::ListXSDVersions()
{
	auto pIterator = m_pMachineConfigurationType->ListXSDVersions();

	if (pIterator.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationXSDIterator(pIterator);	
}

LibMCEnv_uint32 CMachineConfigurationType::GetLatestXSDNumericVersion()
{
	return m_pMachineConfigurationType->GetLatestXSDNumericVersion();
}

IMachineConfigurationXSD* CMachineConfigurationType::RegisterNewXSD(const std::string& sXSDString, const LibMCEnv_uint32 nXSDVersion)
{
	auto pConfigurationXSD = m_pMachineConfigurationType->RegisterNewXSD(sXSDString, nXSDVersion);

	if (pConfigurationXSD.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationXSD(pConfigurationXSD);
}

IMachineConfigurationXSD* CMachineConfigurationType::RegisterXSDFromResource(const std::string& sXSDResourceName, const std::string& sDefaultXMLResourceName, const LibMCEnv_uint32 nXSDVersion, const bool bFailIfExisting)
{

	if (!m_pResourcePackage || nXSDVersion == 0)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

	if (nXSDVersion <= GetLatestXSDNumericVersion()) {
		if (bFailIfExisting)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "XSD version must increase");
		return nullptr;
	}

	// Read and validate both resources before adding a schema to the history.
	if (!m_pResourcePackage->findEntryByName(sXSDResourceName, false) ||
		!m_pResourcePackage->findEntryByName(sDefaultXMLResourceName, false))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_RESOURCEENTRYNOTFOUND);

	auto sXSD = m_pResourcePackage->readEntryUTF8String(sXSDResourceName);
	auto sDefaults = m_pResourcePackage->readEntryUTF8String(sDefaultXMLResourceName);
	AMC::CXMLDocumentInstance schema;
	schema.parseXMLString(sXSD);
	auto root = schema.GetRootNode();
	auto ns = root->GetNameSpace();
	if (root->GetName() != "schema" || !ns || ns->getNameSpaceName() != "http://www.w3.org/2001/XMLSchema")
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "expected an XSD schema: " + sXSDResourceName);

	auto target = root->FindAttribute(ns.get(), "targetNamespace", false);
	if (target) {
		AMC::CXMLDocumentInstance defaults;
		defaults.parseXMLString(sDefaults);
		auto defaultNS = defaults.GetRootNode()->GetNameSpace();
		if (!defaultNS || defaultNS->getNameSpaceName() != target->getValue())
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "default configuration namespace does not match the XSD");
	}
	auto leaves = CMachineConfigurationLeaf::collectAndValidateAssetLeaves(m_pMachineConfigurationType, sDefaults);
	auto pXSD = m_pMachineConfigurationType->RegisterNewXSD(sXSD, nXSDVersion);
	auto pVersion = m_pMachineConfigurationType->CreateDefaultConfiguration(pXSD->GetUUID(), sDefaults, pXSD->GetTimestamp());
	CMachineConfigurationLeaf::recordAssetReferences(pVersion, leaves);
	return new CMachineConfigurationXSD(pXSD);

}

IMachineConfigurationVersion* CMachineConfigurationType::CreateDefaultConfiguration(const std::string & sXSDUUID, const std::string & sDefaultXML, const std::string & sTimeStampUTC)
{
	auto assetLeaves = CMachineConfigurationLeaf::collectAndValidateAssetLeaves(m_pMachineConfigurationType, sDefaultXML);

	auto pDefaultConfiguration = m_pMachineConfigurationType->CreateDefaultConfiguration(sXSDUUID, sDefaultXML, sTimeStampUTC);

	if (pDefaultConfiguration.get() == nullptr)
		return nullptr;

	CMachineConfigurationLeaf::recordAssetReferences(pDefaultConfiguration, assetLeaves);

	return new CMachineConfigurationVersion(pDefaultConfiguration);
}

IMachineConfigurationXSD* CMachineConfigurationType::FindXSDByNumericVersion(const LibMCEnv_uint32 nXSDVersion)
{
	auto pXSD = m_pMachineConfigurationType->FindXSDByNumericVersion(nXSDVersion);

	if (pXSD.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationXSD(pXSD);	
}

IMachineConfigurationXSD* CMachineConfigurationType::FindXSDByUUID(const std::string& sXSDUUID)
{
	auto pXSD = m_pMachineConfigurationType->FindXSDByUUID(sXSDUUID);

	if (pXSD.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationXSD(pXSD);
}

IMachineConfigurationVersionIterator* CMachineConfigurationType::ListAllConfigurationVersions()
{
	auto pIterator = m_pMachineConfigurationType->ListAllConfigurationVersions();

	if (pIterator.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationVersionIterator(pIterator);
}

IMachineConfigurationVersionIterator* CMachineConfigurationType::ListConfigurationVersionsForXSD(const std::string& sXSDUUID)
{
	auto pIterator = m_pMachineConfigurationType->ListConfigurationVersionsForXSD(sXSDUUID);
	
	if (pIterator.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationVersionIterator(pIterator);
}

IMachineConfigurationVersion* CMachineConfigurationType::FindConfigurationVersionByUUID(const std::string& sVersionUUID)
{
	auto pConfiguration = m_pMachineConfigurationType->FindConfigurationVersionByUUID(sVersionUUID);

	if (pConfiguration.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationVersion(pConfiguration);
}

IMachineConfigurationVersion* CMachineConfigurationType::GetActiveConfigurationVersion()
{
	auto pMachineConfigurationVersion = getEffectiveActiveVersion();

	if (pMachineConfigurationVersion.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationVersion(pMachineConfigurationVersion);
}

IMachineConfigurationVersion* CMachineConfigurationType::GetLatestConfigurationVersion()
{
	auto pLatestConfiguration = m_pMachineConfigurationType->GetLatestConfigurationVersion();

	if (pLatestConfiguration == nullptr)
		return nullptr;

	return new CMachineConfigurationVersion(pLatestConfiguration);
}

void CMachineConfigurationType::SetActiveConfigurationVersion(const std::string& sVersionUUID)
{
	uint32_t nRuntimeSchemaVersion = getRuntimeSchemaVersionInternal();
	if (nRuntimeSchemaVersion == 0) {
		m_pMachineConfigurationType->SetActiveConfigurationVersion(sVersionUUID);
		return;
	}

	auto pVersion = m_pMachineConfigurationType->FindConfigurationVersionByUUID(sVersionUUID);
	if (pVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, sVersionUUID);

	auto pCurrentVersion = getEffectiveActiveVersion();
	if ((pCurrentVersion.get() != nullptr) && (pCurrentVersion->GetVersionUUID() == pVersion->GetVersionUUID()))
		return;

	// The history is linear: an older version becomes active by being copied on top.
	std::unique_ptr<IMachineConfigurationVersion> pRestoredVersion(RestoreVersion(pVersion->GetVersionUUID(), MACHINECONFIGURATIONTYPE_SYSTEMUSERUUID));
}

LibMCEnv::Impl::IXMLDocument* CMachineConfigurationType::GetActiveConfigurationXML()
{
	auto pMachineConfigurationVersion = getEffectiveActiveVersion();

	if (pMachineConfigurationVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONACTIVE, "no active configuration version for configuration type: " + GetName());

	std::string sXMLString = pMachineConfigurationVersion->GetConfigurationXMLString();

	auto pXMLDocumentInstance = std::make_shared<AMC::CXMLDocumentInstance>();
	pXMLDocumentInstance->parseXMLString(sXMLString);

	return new CXMLDocument(pXMLDocumentInstance);

}

LibMCEnv::Impl::IXMLDocument* CMachineConfigurationType::GetLatestConfigurationXML()
{
	auto pMachineConfigurationVersion = m_pMachineConfigurationType->GetLatestConfigurationVersion();

	if (pMachineConfigurationVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, "no configuration version for configuration type: " + GetName());

	std::string sXMLString = pMachineConfigurationVersion->GetConfigurationXMLString();

	auto pXMLDocumentInstance = std::make_shared<AMC::CXMLDocumentInstance>();
	pXMLDocumentInstance->parseXMLString(sXMLString);

	return new CXMLDocument(pXMLDocumentInstance);

}

IMachineConfiguration* CMachineConfigurationType::GetActiveConfiguration()
{
	auto pActiveVersion = getEffectiveActiveVersion();

	if (pActiveVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONACTIVE, "no active configuration version for configuration type: " + GetName());

	return new CMachineConfiguration(m_pMachineConfigurationType, pActiveVersion, m_pDataModel, m_pStateMachineData);
}

IMachineConfiguration* CMachineConfigurationType::EnsureActiveConfiguration()
{
	auto pActiveVersion = getEffectiveActiveVersion();

	if (pActiveVersion.get() == nullptr) {
		// No active version yet: activate the latest one if any exists.
		auto pLatestVersion = m_pMachineConfigurationType->GetLatestConfigurationVersion();
		if (pLatestVersion.get() == nullptr)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, "no configuration version for configuration type: " + GetName());

		m_pMachineConfigurationType->SetActiveConfigurationVersion(pLatestVersion->GetVersionUUID());
		pActiveVersion = pLatestVersion;
	}

	return new CMachineConfiguration(m_pMachineConfigurationType, pActiveVersion, m_pDataModel, m_pStateMachineData);
}

IMachineConfigurationXSD* CMachineConfigurationType::EnsureXSDVersion(const std::string& sXSDString, const LibMCEnv_uint32 nXSDVersion, const std::string& sDefaultXML)
{
	if (nXSDVersion == 0)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "machine configuration schema version must be larger than 0");

	LibMCData::PMachineConfigurationXSD pNewXSD;
	if (!m_pMachineConfigurationType->HasXSDVersion(nXSDVersion)) {
		auto assetLeaves = CMachineConfigurationLeaf::collectAndValidateAssetLeaves(m_pMachineConfigurationType, sDefaultXML);

		pNewXSD = m_pMachineConfigurationType->RegisterXSDVersion(sXSDString, nXSDVersion);
		auto pDefaultVersion = m_pMachineConfigurationType->CreateDefaultConfiguration(pNewXSD->GetUUID(), sDefaultXML, pNewXSD->GetTimestamp());
		CMachineConfigurationLeaf::recordAssetReferences(pDefaultVersion, assetLeaves);
	}

	if (m_pStateMachineData.get() != nullptr) {
		m_pStateMachineData->getConfigurationRegistry()->setRuntimeSchemaVersion(GetSchemaType(), nXSDVersion);
		openCurrentVersion(nXSDVersion, nullptr);
	}

	if (pNewXSD.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationXSD(pNewXSD);
}

std::map<std::string, std::string> CMachineConfigurationType::resolveDefaultAssetValues()
{
	std::map<std::string, std::string> defaultValues;

	for (auto& mapping : collectConfigurationParameterMappings(m_pStateMachineData, GetSchemaType())) {
		if (mapping.m_DataType != AMC::eParameterDataType::Asset)
			continue;

		std::string sAssetUUID = AMCCommon::CUtils::createEmptyUUID();
		auto pAssetDefinition = mapping.m_pAssetDefinition;
		if ((pAssetDefinition.get() != nullptr) && (!pAssetDefinition->getDefaultResource().empty()))
			sAssetUUID = importAssetFromResourceInternal(pAssetDefinition->getAssetClass(), pAssetDefinition->getDefaultResource())->GetUUID();

		defaultValues.insert(std::make_pair(mapping.m_sPath, sAssetUUID));
	}

	return defaultValues;
}

void CMachineConfigurationType::recordAssetReferencesOfVersion(LibMCData::PMachineConfigurationVersion pVersion)
{
	if (pVersion.get() == nullptr)
		return;

	auto assetLeaves = CMachineConfigurationLeaf::collectAndValidateAssetLeaves(m_pMachineConfigurationType, pVersion->GetConfigurationXMLString());
	CMachineConfigurationLeaf::recordAssetReferences(pVersion, assetLeaves);
}

IMachineConfigurationXSD* CMachineConfigurationType::EnsureXSDVersionFromParameterDefaults(const std::string& sXSDString, const LibMCEnv_uint32 nXSDVersion)
{
	if (nXSDVersion == 0)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "machine configuration schema version must be larger than 0");
	if (m_pStateMachineData.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "machine configuration parameter synchronization is not available in this environment");

	std::string sSchema = GetSchemaType();
	std::string sTypeName = GetName();
	auto defaultValues = resolveDefaultAssetValues();

	LibMCData::PMachineConfigurationXSD pNewXSD;
	if (!m_pMachineConfigurationType->HasXSDVersion(nXSDVersion)) {
		auto sDefaultXML = buildConfigurationFromParameterDefaults(m_pStateMachineData, sSchema, sTypeName, sXSDString, nXSDVersion, defaultValues, m_pMachineConfigurationType);
		pNewXSD = m_pMachineConfigurationType->RegisterXSDVersion(sXSDString, nXSDVersion);
		auto pDefaultVersion = m_pMachineConfigurationType->CreateDefaultConfiguration(pNewXSD->GetUUID(), sDefaultXML, pNewXSD->GetTimestamp());
		recordAssetReferencesOfVersion(pDefaultVersion);
	}

	m_pStateMachineData->getConfigurationRegistry()->setRuntimeSchemaVersion(sSchema, nXSDVersion);

	// Carried over values that no longer fit their mapped parameter (e.g. after a type change) are reset to the default.
	auto revalidate = [this, sSchema, sTypeName, sXSDString, nXSDVersion, defaultValues](const std::string& sTransferredXML) -> std::string {
		CMachineConfiguration transferredConfiguration(sSchema, sTransferredXML, m_pStateMachineData, m_pMachineConfigurationType);
		auto migration = collectMigratedValues(transferredConfiguration, collectConfigurationParameterMappings(m_pStateMachineData, sSchema));

		auto migratedValues = defaultValues;
		for (auto& storedValue : migration.m_StoredValues)
			migratedValues[storedValue.first] = storedValue.second;

		if (!migration.m_ResetPaths.empty())
			m_pStateMachineData->reportWarning(sSchema + ": reset invalid " + joinPaths(migration.m_ResetPaths));

		return buildConfigurationFromParameterDefaults(m_pStateMachineData, sSchema, sTypeName, sXSDString, nXSDVersion, migratedValues, m_pMachineConfigurationType);
	};

	openCurrentVersion(nXSDVersion, revalidate);

	if (pNewXSD.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationXSD(pNewXSD);
}

LibMCEnv_uint32 CMachineConfigurationType::SynchronizeParameters()
{
	if (m_pStateMachineData.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "machine configuration parameter synchronization is not available in this environment");

	auto pActiveVersion = getEffectiveActiveVersion();
	if (pActiveVersion.get() == nullptr) {
		pActiveVersion = m_pMachineConfigurationType->GetLatestConfigurationVersion();
		if (pActiveVersion.get() == nullptr)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, "no configuration version for configuration type: " + GetName());
		m_pMachineConfigurationType->SetActiveConfigurationVersion(pActiveVersion->GetVersionUUID());
	}

	CMachineConfiguration configuration(m_pMachineConfigurationType, pActiveVersion, m_pDataModel, m_pStateMachineData);
	uint32_t nCount = applyConfigurationToParameters(m_pStateMachineData, GetSchemaType(), configuration, "active configuration version " + pActiveVersion->GetVersionUUID(), false);

	m_pStateMachineData->setSynchronizedConfigurationVersion(GetSchemaType(), pActiveVersion->GetVersionUUID());

	return nCount;
}

IMachineConfigurationVersion* CMachineConfigurationType::ResetToParameterDefaults(const std::string& sUserUUID, const std::string& sName)
{
	auto sCheckedName = CMachineConfigurationVersion::checkVersionName(sName);

	uint32_t nRuntimeSchemaVersion = getRuntimeSchemaVersionInternal();
	if (nRuntimeSchemaVersion == 0 && GetLatestXSDNumericVersion() == 0)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "cannot reset a configuration type without an XSD: " + GetName());
	auto pTargetXSD = (nRuntimeSchemaVersion != 0) ? m_pMachineConfigurationType->FindXSDByNumericVersion(nRuntimeSchemaVersion) : m_pMachineConfigurationType->GetLatestXSD();
	if (pTargetXSD.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "cannot reset a configuration type without an XSD: " + GetName());

	auto defaultValues = resolveDefaultAssetValues();
	auto sFactoryXML = buildConfigurationFromParameterDefaults(m_pStateMachineData, GetSchemaType(), GetName(), pTargetXSD->GetXSDString(), pTargetXSD->GetXSDVersion(), defaultValues, m_pMachineConfigurationType);

	LibMCData::PMachineConfigurationVersion pBaseVersion;
	if (nRuntimeSchemaVersion != 0)
		pBaseVersion = getEffectiveActiveVersion();

	if (pBaseVersion.get() == nullptr) {
		auto pIterator = m_pMachineConfigurationType->ListConfigurationVersionsForXSD(pTargetXSD->GetUUID());
		while (pIterator->MoveNext()) {
			auto pCandidate = pIterator->GetCurrent();
			if ((pBaseVersion.get() == nullptr) || (pCandidate->GetNumericVersion() > pBaseVersion->GetNumericVersion()))
				pBaseVersion = pCandidate;
		}
	}
	if (pBaseVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, "no configuration version exists for the latest XSD of " + GetName());

	auto pNewVersion = pBaseVersion->CreateChildVersion(pTargetXSD->GetUUID(), sFactoryXML, sUserUUID, sCheckedName, "");
	if (pNewVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "could not create factory-reset configuration version for " + GetName());

	recordAssetReferencesOfVersion(pNewVersion);

	m_pMachineConfigurationType->SetActiveConfigurationVersion(pNewVersion->GetVersionUUID());
	SynchronizeParameters();

	return new CMachineConfigurationVersion(pNewVersion);
}

LibMCEnv_uint32 CMachineConfigurationType::GetRuntimeSchemaVersion()
{
	return getRuntimeSchemaVersionInternal();
}

void CMachineConfigurationType::AddMoveMigrationStep(const LibMCEnv_uint32 nTargetSchemaVersion, const std::string& sFromPath, const std::string& sToPath)
{
	splitConfigurationPath(sFromPath);
	splitConfigurationPath(sToPath);

	AMC::sConfigurationMigrationStep step;
	step.m_nTargetSchemaVersion = nTargetSchemaVersion;
	step.m_Type = AMC::eConfigurationMigrationStepType::Move;
	step.m_sPath = sFromPath;
	step.m_sTargetPath = sToPath;
	getRegistry()->addMigrationStep(GetSchemaType(), step);
}

void CMachineConfigurationType::AddLinearConversionMigrationStep(const LibMCEnv_uint32 nTargetSchemaVersion, const std::string& sPath, const LibMCEnv_double dFactor, const LibMCEnv_double dOffset)
{
	splitConfigurationPath(sPath);

	AMC::sConfigurationMigrationStep step;
	step.m_nTargetSchemaVersion = nTargetSchemaVersion;
	step.m_Type = AMC::eConfigurationMigrationStepType::LinearConversion;
	step.m_sPath = sPath;
	step.m_dFactor = dFactor;
	step.m_dOffset = dOffset;
	getRegistry()->addMigrationStep(GetSchemaType(), step);
}

IMachineConfigurationVersion* CMachineConfigurationType::RestoreVersion(const std::string& sVersionUUID, const std::string& sUserUUID)
{
	uint32_t nRuntimeSchemaVersion = getRuntimeSchemaVersionInternal();
	if (nRuntimeSchemaVersion == 0)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREGISTERED, "this software has not registered a schema version for " + GetSchemaType());

	auto pSourceVersion = m_pMachineConfigurationType->FindConfigurationVersionByUUID(sVersionUUID);
	if (pSourceVersion.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, sVersionUUID);

	uint32_t nSourceSchemaVersion = pSourceVersion->GetSchemaVersion();
	if (nSourceSchemaVersion > nRuntimeSchemaVersion)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREADABLE, GetSchemaType() + " version " + std::to_string(pSourceVersion->GetNumericVersion()) + " was written by newer software (schema v" + std::to_string(nSourceSchemaVersion) + ")");

	auto pCurrentVersion = openCurrentVersion(nRuntimeSchemaVersion, nullptr);
	auto pRuntimeXSD = m_pMachineConfigurationType->FindXSDByNumericVersion(nRuntimeSchemaVersion);

	std::string sRestoredXML;
	if (nSourceSchemaVersion == nRuntimeSchemaVersion) {
		sRestoredXML = pSourceVersion->GetConfigurationXMLString();
	}
	else {
		auto steps = getRegistry()->getMigrationSteps(GetSchemaType(), nSourceSchemaVersion, nRuntimeSchemaVersion);
		sRestoredXML = transferIntoDocument(pSourceVersion->GetConfigurationXMLString(), "", pCurrentVersion->GetConfigurationXMLString(), steps, nullptr);
	}

	std::string sName = "Restored version " + std::to_string(pSourceVersion->GetNumericVersion());
	if (nSourceSchemaVersion != nRuntimeSchemaVersion)
		sName += " of schema v" + std::to_string(nSourceSchemaVersion);

	CMachineConfigurationLeaf::collectAndValidateAssetLeaves(m_pMachineConfigurationType, sRestoredXML);
	auto pNewVersion = pCurrentVersion->CreateChildVersion(pRuntimeXSD->GetUUID(), sRestoredXML, sUserUUID, sName, pSourceVersion->GetVersionUUID());
	recordAssetReferencesOfVersion(pNewVersion);
	m_pMachineConfigurationType->SetActiveConfigurationVersion(pNewVersion->GetVersionUUID());

	return new CMachineConfigurationVersion(pNewVersion);
}

AMC::PConfigurationRegistry CMachineConfigurationType::getRegistry()
{
	if (m_pStateMachineData.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "machine configuration registry is not available in this environment");
	return m_pStateMachineData->getConfigurationRegistry();
}

uint32_t CMachineConfigurationType::getRuntimeSchemaVersionInternal()
{
	if (m_pStateMachineData.get() == nullptr)
		return 0;
	return m_pStateMachineData->getConfigurationRegistry()->getRuntimeSchemaVersion(GetSchemaType());
}

LibMCData::PMachineConfigurationVersion CMachineConfigurationType::getEffectiveActiveVersion()
{
	uint32_t nRuntimeSchemaVersion = getRuntimeSchemaVersionInternal();
	if (nRuntimeSchemaVersion == 0)
		return m_pMachineConfigurationType->GetActiveConfigurationVersion();

	// Fast path: the newest edit already has the runtime schema, so nothing has to be migrated.
	std::string sLatestEditUUID = m_pMachineConfigurationType->GetLatestEditedVersionUUID(nRuntimeSchemaVersion);
	if (!sLatestEditUUID.empty()) {
		auto pLatestEdit = m_pMachineConfigurationType->FindConfigurationVersionByUUID(sLatestEditUUID);
		if ((pLatestEdit.get() != nullptr) && (pLatestEdit->GetSchemaVersion() == nRuntimeSchemaVersion)) {
			storeActiveVersion(pLatestEdit);
			return pLatestEdit;
		}
	}

	return openCurrentVersion(nRuntimeSchemaVersion, nullptr);
}

std::string CMachineConfigurationType::transferIntoDocument(const std::string& sSourceXML, const std::string& sChangeBaseXML, const std::string& sTargetXML, const std::vector<AMC::sConfigurationMigrationStep>& steps, uint32_t* pTransferredCount)
{
	std::vector<std::string> transferredPaths;
	std::string sResult = AMC::CConfigurationLineage::transferLeaves(sSourceXML, sChangeBaseXML, sTargetXML, steps, transferredPaths);

	if (pTransferredCount != nullptr)
		*pTransferredCount = (uint32_t)transferredPaths.size();

	return sResult;
}

void CMachineConfigurationType::storeActiveVersion(LibMCData::PMachineConfigurationVersion pVersion)
{
	auto pStoredVersion = m_pMachineConfigurationType->GetActiveConfigurationVersion();
	if ((pStoredVersion.get() == nullptr) || (pStoredVersion->GetVersionUUID() != pVersion->GetVersionUUID()))
		m_pMachineConfigurationType->SetActiveConfigurationVersion(pVersion->GetVersionUUID());
}

LibMCData::PMachineConfigurationVersion CMachineConfigurationType::openCurrentVersion(uint32_t nRuntimeSchemaVersion, std::function<std::string(const std::string&)> postProcess)
{
	auto pRuntimeXSD = m_pMachineConfigurationType->FindXSDByNumericVersion(nRuntimeSchemaVersion);
	if (pRuntimeXSD.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_CONFIGURATIONSCHEMANOTREGISTERED, GetSchemaType() + " v" + std::to_string(nRuntimeSchemaVersion));

	std::map<std::string, uint32_t> schemaOfXSD;
	{
		auto pXSDIterator = m_pMachineConfigurationType->ListXSDVersions();
		while (pXSDIterator->MoveNext()) {
			auto pXSD = pXSDIterator->GetCurrent();
			schemaOfXSD[pXSD->GetUUID()] = pXSD->GetXSDVersion();
		}
	}

	std::string sNilUUID = AMCCommon::CUtils::createEmptyUUID();
	std::vector<AMC::sLineageVersion> lineageVersions;
	std::map<std::string, LibMCData::PMachineConfigurationVersion> versionsByUUID;
	LibMCData::PMachineConfigurationVersion pDefaultVersion;
	{
		auto pVersionIterator = m_pMachineConfigurationType->ListAllConfigurationVersions();
		while (pVersionIterator->MoveNext()) {
			auto pVersion = pVersionIterator->GetCurrent();
			std::string sParentUUID = pVersion->GetParentUUID();

			AMC::sLineageVersion lineageVersion;
			lineageVersion.m_sUUID = pVersion->GetVersionUUID();
			lineageVersion.m_nSchemaVersion = schemaOfXSD[pVersion->GetXSDUUID()];
			lineageVersion.m_nVersionNumber = pVersion->GetNumericVersion();
			lineageVersion.m_bIsDefault = (sParentUUID.empty() || (sParentUUID == sNilUUID));
			lineageVersions.push_back(lineageVersion);

			if (lineageVersion.m_bIsDefault && (lineageVersion.m_nSchemaVersion == nRuntimeSchemaVersion)) {
				if ((pDefaultVersion.get() == nullptr) || (pVersion->GetNumericVersion() > pDefaultVersion->GetNumericVersion()))
					pDefaultVersion = pVersion;
			}

			versionsByUUID.insert(std::make_pair(lineageVersion.m_sUUID, pVersion));
		}
	}

	auto findVersion = [&versionsByUUID](const std::string& sUUID) -> LibMCData::PMachineConfigurationVersion {
		auto iIter = versionsByUUID.find(sUUID);
		if (iIter == versionsByUUID.end())
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, sUUID);
		return iIter->second;
	};

	auto plan = AMC::CConfigurationLineage::planOpening(nRuntimeSchemaVersion, lineageVersions);

	LibMCData::PMachineConfigurationVersion pCurrentVersion;
	switch (plan.m_Action) {
	case AMC::eLineageAction::UseVersion:
		pCurrentVersion = findVersion(plan.m_sSourceUUID);
		break;

	case AMC::eLineageAction::UseDefaults:
		if (pDefaultVersion.get() == nullptr)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, "no default configuration for " + GetSchemaType() + " v" + std::to_string(nRuntimeSchemaVersion));
		pCurrentVersion = pDefaultVersion;
		break;

	case AMC::eLineageAction::Migrate: {
		auto pSource = findVersion(plan.m_sSourceUUID);
		auto pBase = plan.m_sBaseUUID.empty() ? pDefaultVersion : findVersion(plan.m_sBaseUUID);
		if (pBase.get() == nullptr)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_NOCONFIGURATIONVERSIONFOUND, "no default configuration for " + GetSchemaType() + " v" + std::to_string(nRuntimeSchemaVersion));
		uint32_t nSourceSchemaVersion = schemaOfXSD[pSource->GetXSDUUID()];

		std::string sName = "Migrated version " + std::to_string(pSource->GetNumericVersion()) + " from schema v" + std::to_string(nSourceSchemaVersion);
		std::string sXML;
		try {
			std::string sChangeBaseXML;
			if (!plan.m_sChangeBaseUUID.empty())
				sChangeBaseXML = findVersion(plan.m_sChangeBaseUUID)->GetConfigurationXMLString();

			std::vector<AMC::sConfigurationMigrationStep> steps;
			if (m_pStateMachineData.get() != nullptr)
				steps = m_pStateMachineData->getConfigurationRegistry()->getMigrationSteps(GetSchemaType(), nSourceSchemaVersion, nRuntimeSchemaVersion);

			sXML = transferIntoDocument(pSource->GetConfigurationXMLString(), sChangeBaseXML, pBase->GetConfigurationXMLString(), steps, nullptr);
			if (postProcess)
				sXML = postProcess(sXML);

			CMachineConfigurationLeaf::collectAndValidateAssetLeaves(m_pMachineConfigurationType, sXML);
		}
		catch (std::exception& E) {
			// Old data must not stop the machine from starting: continue with the settings of the runtime schema.
			if (m_pStateMachineData.get() != nullptr)
				m_pStateMachineData->reportWarning(GetSchemaType() + ": could not migrate version " + std::to_string(pSource->GetNumericVersion()) + " from schema v" + std::to_string(nSourceSchemaVersion) + ": " + E.what());
			sXML = pBase->GetConfigurationXMLString();
			sName = "Version " + std::to_string(pSource->GetNumericVersion()) + " of schema v" + std::to_string(nSourceSchemaVersion) + " could not be migrated";
		}

		pCurrentVersion = pSource->CreateChildVersion(pRuntimeXSD->GetUUID(), sXML, MACHINECONFIGURATIONTYPE_SYSTEMUSERUUID, sName, "");
		recordAssetReferencesOfVersion(pCurrentVersion);
		break;
	}

	default:
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "invalid configuration lineage plan");
	}

	storeActiveVersion(pCurrentVersion);
	return pCurrentVersion;
}

std::string CMachineConfigurationType::buildDocumentFromParameterDefaults(AMC::PStateMachineData pStateMachineData, const std::string& sSchemaType, const std::string& sTypeName, const std::string& sXSDString, uint32_t nSchemaVersion)
{
	return buildConfigurationFromParameterDefaults(pStateMachineData, sSchemaType, sTypeName, sXSDString, nSchemaVersion, {}, nullptr, true);
}

uint32_t CMachineConfigurationType::applyDocumentToParameters(AMC::PStateMachineData pStateMachineData, const std::string& sSchemaType, const std::string& sXMLString, const std::string& sSourceDescription)
{
	CMachineConfiguration configuration(sSchemaType, sXMLString, pStateMachineData);
	return applyConfigurationToParameters(pStateMachineData, sSchemaType, configuration, sSourceDescription, true);
}

std::vector<CMachineConfigurationType::sDocumentParameter> CMachineConfigurationType::describeDocumentParameters(AMC::PStateMachineData pStateMachineData, const std::string& sSchemaType, const std::string& sXMLString)
{
	CMachineConfiguration configuration(sSchemaType, sXMLString, pStateMachineData);

	std::vector<sDocumentParameter> parameters;
	for (auto& mapping : collectConfigurationParameterMappings(pStateMachineData, sSchemaType, true)) {
		sDocumentParameter parameter;
		parameter.m_sPath = mapping.m_sPath;
		parameter.m_sStateMachine = mapping.m_sStateMachine;
		parameter.m_sGroup = mapping.m_sGroup;
		parameter.m_sParameter = mapping.m_sParameter;
		parameter.m_sDescription = mapping.m_sDescription;
		parameter.m_DataType = mapping.m_DataType;
		parameter.m_sDefaultValue = mapping.m_sDefaultValue;
		parameter.m_pEnumDefinition = mapping.m_pEnumDefinition;
		parameter.m_bPresent = configurationHasLeaf(configuration, mapping);
		parameter.m_sValue = parameter.m_bPresent ? readConfigurationValueAsString(configuration, mapping) : mapping.m_sDefaultValue;
		parameters.push_back(parameter);
	}

	std::sort(parameters.begin(), parameters.end(), [](const sDocumentParameter& left, const sDocumentParameter& right) {
		return left.m_sPath < right.m_sPath;
	});

	return parameters;
}

std::string CMachineConfigurationType::setDocumentParameterValues(AMC::PStateMachineData pStateMachineData, const std::string& sSchemaType, const std::string& sXMLString, const std::map<std::string, std::string>& values)
{
	std::map<std::string, SConfigurationParameterMapping> mappingsByPath;
	for (auto& mapping : collectConfigurationParameterMappings(pStateMachineData, sSchemaType, true))
		mappingsByPath.insert(std::make_pair(mapping.m_sPath, mapping));

	CMachineConfiguration configuration(sSchemaType, sXMLString, pStateMachineData);

	for (auto& value : values) {
		auto iMapping = mappingsByPath.find(value.first);
		if (iMapping == mappingsByPath.end())
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, sSchemaType + " has no parameter " + value.first);

		auto& mapping = iMapping->second;
		const std::string& sValue = value.second;
		std::string sContext = sSchemaType + "/" + mapping.m_sPath + ": ";

		switch (mapping.m_DataType) {
		case AMC::eParameterDataType::String:
			configuration.SetStringParameter(mapping.m_sPath, sValue);
			break;

		case AMC::eParameterDataType::UUID:
			if (!AMCCommon::CUtils::stringIsUUIDString(sValue))
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, sContext + "invalid UUID " + sValue);
			configuration.SetStringParameter(mapping.m_sPath, AMCCommon::CUtils::normalizeUUIDString(sValue));
			break;

		case AMC::eParameterDataType::Enum:
			configuration.SetStringParameter(mapping.m_sPath, sValue);
			break;

		case AMC::eParameterDataType::Integer: {
			size_t nParsedLength = 0;
			int64_t nValue = 0;
			try {
				nValue = std::stoll(sValue, &nParsedLength);
			}
			catch (std::logic_error&) {
				nParsedLength = 0;
			}
			if ((nParsedLength == 0) || (nParsedLength != sValue.length()))
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, sContext + "invalid integer " + sValue);
			configuration.SetIntegerParameter(mapping.m_sPath, nValue);
			break;
		}

		case AMC::eParameterDataType::Double: {
			size_t nParsedLength = 0;
			double dValue = 0.0;
			try {
				dValue = std::stod(sValue, &nParsedLength);
			}
			catch (std::logic_error&) {
				nParsedLength = 0;
			}
			if ((nParsedLength == 0) || (nParsedLength != sValue.length()) || !std::isfinite(dValue))
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, sContext + "invalid number " + sValue);
			configuration.SetDoubleParameter(mapping.m_sPath, dValue);
			break;
		}

		case AMC::eParameterDataType::Bool: {
			std::string sLowerValue = AMCCommon::CUtils::toLowerString(sValue);
			if ((sLowerValue == "1") || (sLowerValue == "true"))
				configuration.SetBoolParameter(mapping.m_sPath, true);
			else if ((sLowerValue == "0") || (sLowerValue == "false"))
				configuration.SetBoolParameter(mapping.m_sPath, false);
			else
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, sContext + "invalid boolean " + sValue);
			break;
		}

		case AMC::eParameterDataType::ScalarFunction: {
			AMC::PScalarFunction pScalarFunction;
			CScalarFunction::translateScalarFunctionErrors([&]() {
				pScalarFunction = AMC::CScalarFunction::makeFromJSON(sValue, mapping.m_pScalarFunctionDefinition);
			});
			CScalarFunction scalarFunction(pScalarFunction);
			configuration.SetScalarFunction(mapping.m_sPath, &scalarFunction);
			break;
		}

		case AMC::eParameterDataType::UUIDList: {
			AMC::PUUIDList pUUIDList;
			CUUIDList::translateUUIDListErrors([&]() {
				pUUIDList = AMC::CUUIDList::makeFromJSON(sValue, mapping.m_pUUIDListDefinition.get());
			});
			CUUIDList uuidList(pUUIDList);
			configuration.SetUUIDList(mapping.m_sPath, &uuidList);
			break;
		}

		default:
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, sContext + "this parameter type can not be edited here");
		}
	}

	return configuration.getXMLString();
}

std::string CMachineConfigurationType::GetSynchronizedVersionUUID()
{
	if (m_pStateMachineData.get() == nullptr)
		return AMCCommon::CUtils::createEmptyUUID();

	return m_pStateMachineData->getSynchronizedConfigurationVersion(GetSchemaType());
}

LibMCData::PMachineConfigurationAsset CMachineConfigurationType::importAssetFromData(const std::string& sAssetClass, const std::string& sFileName, const std::string& sMimeType, const uint8_t* pData, uint64_t nDataSize, const std::string& sUserUUID, const std::string& sOrigin)
{
	if (m_pDataModel.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "asset import requires a data model");
	if (!AMC::CAssetDefinition::assetClassIsValid(sAssetClass))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "invalid asset class: " + sAssetClass);
	if ((pData == nullptr) || (nDataSize == 0))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "asset content is empty");

	std::string sSHA256 = AMCCommon::CUtils::calculateSHA256FromData(pData, nDataSize);

	// Identical content is stored only once per type.
	auto pExistingAsset = m_pMachineConfigurationType->FindAssetBySHA256(sSHA256);
	if (pExistingAsset.get() != nullptr) {
		if (pExistingAsset->GetAssetClass() != sAssetClass)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETMISMATCH, "identical content is already registered with asset class " + pExistingAsset->GetAssetClass());
		return pExistingAsset;
	}

	std::string sStreamUUID = AMCCommon::CUtils::createUUID();
	std::string sMimeTypeToUse = sMimeType.empty() ? "application/octet-stream" : sMimeType;

	AMCCommon::CChrono chrono;
	auto pStorage = m_pDataModel->CreateStorage();
	pStorage->StoreNewStream(sStreamUUID, sFileName, sMimeTypeToUse, LibMCData::CInputVector<uint8_t>(pData, (size_t)nDataSize), sUserUUID, chrono.getUTCTimeStampInMicrosecondsSince1970());

	return m_pMachineConfigurationType->CreateAsset(sStreamUUID, sSHA256, sAssetClass, sFileName, sMimeTypeToUse, nDataSize, "", sOrigin, sUserUUID);
}

LibMCData::PMachineConfigurationAsset CMachineConfigurationType::importAssetFromResourceInternal(const std::string& sAssetClass, const std::string& sResourceName)
{
	if (m_pResourcePackage.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "asset import from resource requires a resource package");

	auto pEntry = m_pResourcePackage->findEntryByName(sResourceName, true);

	std::vector<uint8_t> buffer;
	m_pResourcePackage->readEntry(sResourceName, buffer);

	return importAssetFromData(sAssetClass, pEntry->getFileName(), pEntry->getContentType(), buffer.data(), buffer.size(), MACHINECONFIGURATIONTYPE_SYSTEMUSERUUID, "resource:" + sResourceName);
}

LibMCData::PMachineConfigurationAsset CMachineConfigurationType::importAssetFromStreamInternal(const std::string& sAssetClass, const std::string& sStreamUUID, const std::string& sUserUUID, const std::string& sOrigin)
{
	if (m_pDataModel.get() == nullptr)
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "asset import requires a data model");

	auto pStorage = m_pDataModel->CreateStorage();
	std::string sNormalizedStreamUUID = AMCCommon::CUtils::normalizeUUIDString(sStreamUUID);
	if (!pStorage->StreamIsReady(sNormalizedStreamUUID))
		throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "storage stream is not ready: " + sNormalizedStreamUUID);

	auto pStream = pStorage->RetrieveStream(sNormalizedStreamUUID);
	std::vector<uint8_t> buffer;
	pStream->GetContent(buffer);

	return importAssetFromData(sAssetClass, pStream->GetName(), pStream->GetMIMEType(), buffer.data(), buffer.size(), sUserUUID, sOrigin);
}

IMachineConfigurationAsset* CMachineConfigurationType::ImportAssetFromBuffer(const std::string& sAssetClass, const std::string& sFileName, const std::string& sMimeType, const LibMCEnv_uint64 nBufferBufferSize, const LibMCEnv_uint8* pBufferBuffer, const std::string& sUserUUID)
{
	auto pAsset = importAssetFromData(sAssetClass, sFileName, sMimeType, pBufferBuffer, nBufferBufferSize, sUserUUID, "import");
	return new CMachineConfigurationAsset(pAsset, m_pDataModel);
}

IMachineConfigurationAsset* CMachineConfigurationType::ImportAssetFromStream(const std::string& sAssetClass, const std::string& sStreamUUID, const std::string& sUserUUID)
{
	auto pAsset = importAssetFromStreamInternal(sAssetClass, sStreamUUID, sUserUUID, "stream");
	return new CMachineConfigurationAsset(pAsset, m_pDataModel);
}

IMachineConfigurationAsset* CMachineConfigurationType::ImportAssetFromResource(const std::string& sAssetClass, const std::string& sResourceName)
{
	auto pAsset = importAssetFromResourceInternal(sAssetClass, sResourceName);
	return new CMachineConfigurationAsset(pAsset, m_pDataModel);
}

IMachineConfigurationAsset* CMachineConfigurationType::FindAssetByUUID(const std::string& sAssetUUID)
{
	auto pAsset = m_pMachineConfigurationType->FindAssetByUUID(AMCCommon::CUtils::normalizeUUIDString(sAssetUUID));
	if (pAsset.get() == nullptr)
		return nullptr;

	return new CMachineConfigurationAsset(pAsset, m_pDataModel);
}

IMachineConfigurationAssetIterator* CMachineConfigurationType::ListAssets(const std::string& sAssetClass)
{
	return new CMachineConfigurationAssetIterator(m_pMachineConfigurationType->ListAssets(sAssetClass), m_pDataModel);
}

IMachineConfigurationVersionIterator* CMachineConfigurationType::ListVersionsReferencingAsset(const std::string& sAssetUUID)
{
	return new CMachineConfigurationVersionIterator(m_pMachineConfigurationType->ListVersionsReferencingAsset(AMCCommon::CUtils::normalizeUUIDString(sAssetUUID)));
}

