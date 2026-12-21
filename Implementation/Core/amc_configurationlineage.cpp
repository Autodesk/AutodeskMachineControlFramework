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

#include "amc_configurationlineage.hpp"
#include "amc_xmldocumentattribute.hpp"
#include "libmc_exceptiontypes.hpp"

#include <algorithm>
#include <functional>
#include <sstream>
#include <iomanip>
#include <limits>

namespace AMC {

	sLineagePlan CConfigurationLineage::planOpening(uint32_t nRuntimeSchemaVersion, const std::vector<sLineageVersion>& versions)
	{
		if (nRuntimeSchemaVersion == 0)
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		auto findNewest = [&versions](const std::function<bool(const sLineageVersion&)>& filter) -> const sLineageVersion* {
			const sLineageVersion* pNewest = nullptr;
			for (auto& version : versions) {
				if (filter(version) && ((pNewest == nullptr) || (version.m_nVersionNumber > pNewest->m_nVersionNumber)))
					pNewest = &version;
			}
			return pNewest;
		};

		// A default version that is generated when a newer schema is registered must not hide the edits of an older schema.
		const sLineageVersion* pCurrent = findNewest([nRuntimeSchemaVersion](const sLineageVersion& version) {
			return !version.m_bIsDefault && (version.m_nSchemaVersion <= nRuntimeSchemaVersion);
		});
		if (pCurrent == nullptr) {
			pCurrent = findNewest([nRuntimeSchemaVersion](const sLineageVersion& version) {
				return version.m_nSchemaVersion == nRuntimeSchemaVersion;
			});
		}
		if (pCurrent == nullptr) {
			pCurrent = findNewest([nRuntimeSchemaVersion](const sLineageVersion& version) {
				return version.m_nSchemaVersion <= nRuntimeSchemaVersion;
			});
		}

		sLineagePlan plan;
		if (pCurrent == nullptr) {
			plan.m_Action = eLineageAction::UseDefaults;
			return plan;
		}

		plan.m_sSourceUUID = pCurrent->m_sUUID;
		if (pCurrent->m_nSchemaVersion == nRuntimeSchemaVersion) {
			plan.m_Action = eLineageAction::UseVersion;
			return plan;
		}

		plan.m_Action = eLineageAction::Migrate;

		// Settings that only exist in the runtime schema keep the values of its newest version.
		auto pBase = findNewest([nRuntimeSchemaVersion](const sLineageVersion& version) {
			return version.m_nSchemaVersion == nRuntimeSchemaVersion;
		});
		if (pBase != nullptr)
			plan.m_sBaseUUID = pBase->m_sUUID;

		uint32_t nSourceSchemaVersion = pCurrent->m_nSchemaVersion;
		auto pChangeBase = findNewest([nSourceSchemaVersion](const sLineageVersion& version) {
			return version.m_bIsDefault && (version.m_nSchemaVersion == nSourceSchemaVersion);
		});
		if ((pChangeBase != nullptr) && (pChangeBase != pCurrent))
			plan.m_sChangeBaseUUID = pChangeBase->m_sUUID;

		return plan;
	}

	bool CConfigurationLineage::isLeafNode(CXMLDocumentNodeInstance* pNode)
	{
		if (pNode == nullptr)
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		auto children = pNode->getChildren();
		if (children.empty())
			return true;

		std::set<std::string> childNames;
		for (auto& pChild : children) {
			std::string sName = pChild->GetName();
			if ((sName == "Point") || (sName == "Item"))
				return true;
			if (childNames.count(sName) > 0)
				return true;
			childNames.insert(sName);
		}

		return false;
	}

	static void collectLeavesRecursive(PXMLDocumentNodeInstance pNode, const std::string& sPrefix, std::map<std::string, PXMLDocumentNodeInstance>& leaves)
	{
		for (auto& pChild : pNode->getChildren()) {
			std::string sPath = sPrefix.empty() ? pChild->GetName() : (sPrefix + "/" + pChild->GetName());
			if (CConfigurationLineage::isLeafNode(pChild.get()))
				leaves.insert(std::make_pair(sPath, pChild));
			else
				collectLeavesRecursive(pChild, sPath, leaves);
		}
	}

	std::map<std::string, PXMLDocumentNodeInstance> CConfigurationLineage::collectLeaves(CXMLDocumentInstance* pDocument)
	{
		if (pDocument == nullptr)
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		std::map<std::string, PXMLDocumentNodeInstance> leaves;
		collectLeavesRecursive(pDocument->GetRootNode(), "", leaves);
		return leaves;
	}

	std::string CConfigurationLineage::serializeLeaf(CXMLDocumentNodeInstance* pNode)
	{
		if (pNode == nullptr)
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		std::map<std::string, std::string> attributes;
		uint64_t nAttributeCount = pNode->GetAttributeCount();
		for (uint64_t nIndex = 0; nIndex < nAttributeCount; nIndex++) {
			auto pAttribute = pNode->GetAttribute(nIndex);
			attributes[pAttribute->getAttributeName()] = pAttribute->getValue();
		}

		std::stringstream sStream;
		sStream << "<" << pNode->GetName();
		for (auto& attribute : attributes)
			sStream << " " << attribute.first << "=\"" << attribute.second << "\"";
		sStream << ">" << pNode->GetTextContent();
		for (auto& pChild : pNode->getChildren())
			sStream << serializeLeaf(pChild.get());
		sStream << "</" << pNode->GetName() << ">";

		return sStream.str();
	}

	void CConfigurationLineage::copyNodeContent(CXMLDocumentNodeInstance* pSource, CXMLDocumentInstance* pTargetDocument, CXMLDocumentNodeInstance* pTarget, const std::string& sSourceDefaultNamespace)
	{
		if ((pSource == nullptr) || (pTargetDocument == nullptr) || (pTarget == nullptr))
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

		auto pTargetDefaultNamespace = pTargetDocument->GetDefaultNamespace();

		// Schema versions may use different namespaces; content of the source default namespace moves to the target default namespace.
		auto mapNamespace = [&](PXMLDocumentNameSpace pSourceNamespace) -> PXMLDocumentNameSpace {
			if ((pSourceNamespace.get() == nullptr) || (pSourceNamespace->getNameSpaceName() == sSourceDefaultNamespace))
				return pTargetDefaultNamespace;
			return pTargetDocument->FindNamespace(pSourceNamespace->getNameSpaceName(), false);
		};

		while (pTarget->GetAttributeCount() > 0)
			pTarget->RemoveAttributeByIndex(0);
		for (auto& pChild : pTarget->getChildren())
			pTarget->RemoveChild(pChild.get());
		pTarget->SetTextContent("");

		uint64_t nAttributeCount = pSource->GetAttributeCount();
		for (uint64_t nIndex = 0; nIndex < nAttributeCount; nIndex++) {
			auto pAttribute = pSource->GetAttribute(nIndex);
			auto pNamespace = mapNamespace(pAttribute->getNameSpace());
			if (pNamespace.get() != nullptr)
				pTarget->AddAttribute(pNamespace, pAttribute->getAttributeName(), pAttribute->getValue());
		}

		for (auto& pSourceChild : pSource->getChildren()) {
			auto pNamespace = mapNamespace(pSourceChild->GetNameSpace());
			if (pNamespace.get() == nullptr)
				continue;
			auto pTargetChild = pTarget->AddChild(pNamespace, pSourceChild->GetName());
			copyNodeContent(pSourceChild.get(), pTargetDocument, pTargetChild.get(), sSourceDefaultNamespace);
		}

		std::string sTextContent = pSource->GetTextContent();
		if (!sTextContent.empty() && pSource->getChildren().empty())
			pTarget->SetTextContent(sTextContent);
	}

	static std::string formatConvertedDouble(double dValue)
	{
		std::stringstream sStream;
		sStream << std::setprecision(15) << dValue;
		return sStream.str();
	}

	static void applyLinearConversion(CXMLDocumentNodeInstance* pNode, double dFactor, double dOffset)
	{
		uint64_t nAttributeCount = pNode->GetAttributeCount();
		for (uint64_t nIndex = 0; nIndex < nAttributeCount; nIndex++) {
			auto pAttribute = pNode->GetAttribute(nIndex);
			if (pAttribute->getAttributeName() != "value")
				continue;

			double dValue = 0.0;
			try {
				size_t nParsed = 0;
				std::string sValue = pAttribute->getValue();
				dValue = std::stod(sValue, &nParsed);
				if (nParsed != sValue.length())
					return;
			}
			catch (std::exception&) {
				return;
			}

			pAttribute->setValue(formatConvertedDouble(dValue * dFactor + dOffset));
			return;
		}
	}

	std::string CConfigurationLineage::transferLeaves(const std::string& sSourceXML, const std::string& sChangeBaseXML, const std::string& sBaseXML, const std::vector<sConfigurationMigrationStep>& steps, std::vector<std::string>& transferredPaths)
	{
		transferredPaths.clear();

		auto pSourceDocument = std::make_shared<CXMLDocumentInstance>();
		pSourceDocument->parseXMLString(sSourceXML);
		auto sourceLeaves = collectLeaves(pSourceDocument.get());

		if (!sChangeBaseXML.empty()) {
			auto pChangeBaseDocument = std::make_shared<CXMLDocumentInstance>();
			pChangeBaseDocument->parseXMLString(sChangeBaseXML);
			auto changeBaseLeaves = collectLeaves(pChangeBaseDocument.get());

			for (auto iLeaf = sourceLeaves.begin(); iLeaf != sourceLeaves.end(); ) {
				auto iBaseLeaf = changeBaseLeaves.find(iLeaf->first);
				if ((iBaseLeaf != changeBaseLeaves.end()) && (serializeLeaf(iBaseLeaf->second.get()) == serializeLeaf(iLeaf->second.get())))
					iLeaf = sourceLeaves.erase(iLeaf);
				else
					iLeaf++;
			}
		}

		for (auto& step : steps) {
			switch (step.m_Type) {
			case eConfigurationMigrationStepType::Move: {
				std::map<std::string, PXMLDocumentNodeInstance> movedLeaves;
				for (auto& leaf : sourceLeaves) {
					const std::string& sPath = leaf.first;
					if (sPath == step.m_sPath)
						movedLeaves[step.m_sTargetPath] = leaf.second;
					else if ((sPath.length() > step.m_sPath.length()) && (sPath.compare(0, step.m_sPath.length(), step.m_sPath) == 0) && (sPath[step.m_sPath.length()] == '/'))
						movedLeaves[step.m_sTargetPath + sPath.substr(step.m_sPath.length())] = leaf.second;
					else
						movedLeaves.insert(leaf);
				}
				sourceLeaves = movedLeaves;
				break;
			}

			case eConfigurationMigrationStepType::LinearConversion: {
				auto iLeaf = sourceLeaves.find(step.m_sPath);
				if (iLeaf != sourceLeaves.end())
					applyLinearConversion(iLeaf->second.get(), step.m_dFactor, step.m_dOffset);
				break;
			}

			default:
				throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
			}
		}

		auto pBaseDocument = std::make_shared<CXMLDocumentInstance>();
		pBaseDocument->parseXMLString(sBaseXML);
		auto baseLeaves = collectLeaves(pBaseDocument.get());

		std::string sSourceDefaultNamespace;
		auto pSourceDefaultNamespace = pSourceDocument->GetDefaultNamespace();
		if (pSourceDefaultNamespace.get() != nullptr)
			sSourceDefaultNamespace = pSourceDefaultNamespace->getNameSpaceName();

		for (auto& leaf : sourceLeaves) {
			auto iBaseLeaf = baseLeaves.find(leaf.first);
			if (iBaseLeaf == baseLeaves.end())
				continue;

			copyNodeContent(leaf.second.get(), pBaseDocument.get(), iBaseLeaf->second.get(), sSourceDefaultNamespace);
			transferredPaths.push_back(leaf.first);
		}

		return pBaseDocument->SaveToString(true);
	}

}
