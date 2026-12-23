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

#include "libmcenv_machineconfigurationleaf.hpp"
#include "libmcenv_interfaceexception.hpp"

#include "amc_xmldocumentattribute.hpp"
#include "amc_uuidlist.hpp"
#include "common_utils.hpp"

#include <cmath>
#include <cstdlib>

#define MACHINECONFIGURATIONLEAF_POINT "Point"
#define MACHINECONFIGURATIONLEAF_X "x"
#define MACHINECONFIGURATIONLEAF_Y "y"
#define MACHINECONFIGURATIONLEAF_XUNIT "xunit"
#define MACHINECONFIGURATIONLEAF_YUNIT "yunit"
#define MACHINECONFIGURATIONLEAF_VALUE "value"
#define MACHINECONFIGURATIONLEAF_ASSET "asset"
#define MACHINECONFIGURATIONLEAF_SHA256 "sha256"
#define MACHINECONFIGURATIONLEAF_FILENAME "filename"
#define MACHINECONFIGURATIONLEAF_SIZE "size"
#define MACHINECONFIGURATIONLEAF_MIMETYPE "mimetype"
#define MACHINECONFIGURATIONLEAF_ITEM "Item"
#define MACHINECONFIGURATIONLEAF_UUID "uuid"

namespace LibMCEnv {
namespace Impl {

	static std::string getLeafAttribute(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::string& sName)
	{
		auto pNameSpace = pDocument->GetDefaultNamespace();
		auto pAttribute = pNode->FindAttribute(pNameSpace.get(), sName, false);
		if (pAttribute.get() == nullptr)
			return "";
		return pAttribute->getValue();
	}

	static void setLeafAttribute(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::string& sName, const std::string& sValue)
	{
		auto pNameSpace = pDocument->GetDefaultNamespace();
		auto pAttribute = pNode->FindAttribute(pNameSpace.get(), sName, false);
		if (pAttribute.get() != nullptr)
			pAttribute->setValue(sValue);
		else
			pNode->AddAttribute(pNameSpace, sName, sValue);
	}

	static void removeLeafAttribute(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::string& sName)
	{
		auto pNameSpace = pDocument->GetDefaultNamespace();
		if (pNode->HasAttribute(pNameSpace.get(), sName))
			pNode->RemoveAttribute(pNameSpace.get(), sName);
	}

	static double parseLeafNumber(const std::string& sValue, const std::string& sContext)
	{
		const char* pStart = sValue.c_str();
		char* pEnd = nullptr;
		double dValue = strtod(pStart, &pEnd);
		if (sValue.empty() || (pEnd == pStart) || (*pEnd != 0) || !std::isfinite(dValue))
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, sContext + ": invalid number '" + sValue + "'");
		return dValue;
	}

	bool CMachineConfigurationLeaf::hasScalarFunctionPoints(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode)
	{
		if ((pDocument == nullptr) || (pNode == nullptr))
			return false;

		auto pNameSpace = pDocument->GetDefaultNamespace();
		return pNode->HasChild(pNameSpace.get(), MACHINECONFIGURATIONLEAF_POINT);
	}

	std::vector<AMC::sScalarFunctionPoint> CMachineConfigurationLeaf::readScalarFunctionPoints(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::string& sPath)
	{
		if ((pDocument == nullptr) || (pNode == nullptr))
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "scalar function not found: " + sPath);

		auto pNameSpace = pDocument->GetDefaultNamespace();
		std::vector<AMC::sScalarFunctionPoint> points;

		for (auto pChild : pNode->getChildren()) {
			if ((pChild->GetNameSpace().get() != pNameSpace.get()) || (pChild->GetName() != MACHINECONFIGURATIONLEAF_POINT))
				continue;

			if (points.size() >= AMC_SCALARFUNCTION_MAXPOINTS)
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, sPath + ": too many points");

			std::string sContext = sPath + " point " + std::to_string(points.size() + 1);
			AMC::sScalarFunctionPoint point;
			point.m_dX = parseLeafNumber(getLeafAttribute(pDocument, pChild.get(), MACHINECONFIGURATIONLEAF_X), sContext);
			point.m_dY = parseLeafNumber(getLeafAttribute(pDocument, pChild.get(), MACHINECONFIGURATIONLEAF_Y), sContext);
			points.push_back(point);
		}

		if (points.empty())
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDSCALARFUNCTION, sPath + ": scalar function has no points");

		return points;
	}

	void CMachineConfigurationLeaf::writeScalarFunction(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::vector<AMC::sScalarFunctionPoint>& points, const std::string& sXUnit, const std::string& sYUnit)
	{
		if ((pDocument == nullptr) || (pNode == nullptr))
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

		auto pNameSpace = pDocument->GetDefaultNamespace();
		pNode->RemoveChildrenWithName(pNameSpace.get(), MACHINECONFIGURATIONLEAF_POINT);
		removeLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_VALUE);

		if (!sXUnit.empty())
			setLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_XUNIT, sXUnit);
		else
			removeLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_XUNIT);

		if (!sYUnit.empty())
			setLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_YUNIT, sYUnit);
		else
			removeLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_YUNIT);

		for (auto& point : points) {
			auto pPointNode = pNode->AddChild(pNameSpace, MACHINECONFIGURATIONLEAF_POINT);
			pPointNode->AddAttribute(pNameSpace, MACHINECONFIGURATIONLEAF_X, AMC::CScalarFunction::formatNumber(point.m_dX));
			pPointNode->AddAttribute(pNameSpace, MACHINECONFIGURATIONLEAF_Y, AMC::CScalarFunction::formatNumber(point.m_dY));
		}
	}

	bool CMachineConfigurationLeaf::hasAssetReference(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode)
	{
		if ((pDocument == nullptr) || (pNode == nullptr))
			return false;

		return AMCCommon::CUtils::stringIsNonEmptyUUIDString(getLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_ASSET));
	}

	std::string CMachineConfigurationLeaf::readAssetUUID(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode)
	{
		if (!hasAssetReference(pDocument, pNode))
			return AMCCommon::CUtils::createEmptyUUID();

		return AMCCommon::CUtils::normalizeUUIDString(getLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_ASSET));
	}

	std::string CMachineConfigurationLeaf::readAssetSHA256(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode)
	{
		return getLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_SHA256);
	}

	void CMachineConfigurationLeaf::writeAssetReference(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, LibMCData::PMachineConfigurationAsset pAsset)
	{
		if ((pDocument == nullptr) || (pNode == nullptr))
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

		removeLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_VALUE);

		if (pAsset.get() == nullptr) {
			removeLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_ASSET);
			removeLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_SHA256);
			removeLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_FILENAME);
			removeLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_SIZE);
			removeLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_MIMETYPE);
			return;
		}

		setLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_ASSET, pAsset->GetUUID());
		setLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_SHA256, pAsset->GetSHA256());
		setLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_FILENAME, pAsset->GetFileName());
		setLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_SIZE, std::to_string(pAsset->GetSize()));
		setLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_MIMETYPE, pAsset->GetMimeType());
	}

	static void collectAssetLeavesRecursive(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::string& sPath, std::vector<sMachineConfigurationAssetLeaf>& leaves)
	{
		for (auto pChild : pNode->getChildren()) {
			std::string sChildPath = sPath.empty() ? pChild->GetName() : (sPath + "/" + pChild->GetName());

			auto pAssetAttribute = pChild->FindAttribute(pDocument->GetDefaultNamespace().get(), MACHINECONFIGURATIONLEAF_ASSET, false);
			if (pAssetAttribute.get() != nullptr) {
				std::string sAssetUUID = pAssetAttribute->getValue();
				if (!sAssetUUID.empty() && AMCCommon::CUtils::stringIsNonEmptyUUIDString(sAssetUUID)) {
					sMachineConfigurationAssetLeaf leaf;
					leaf.m_sPath = sChildPath;
					leaf.m_sAssetUUID = AMCCommon::CUtils::normalizeUUIDString(sAssetUUID);
					leaf.m_sSHA256 = getLeafAttribute(pDocument, pChild.get(), MACHINECONFIGURATIONLEAF_SHA256);
					leaves.push_back(leaf);
				}
				else if (!sAssetUUID.empty() && !AMCCommon::CUtils::stringIsUUIDString(sAssetUUID)) {
					throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETMISMATCH, sChildPath + ": invalid asset reference " + sAssetUUID);
				}
			}

			collectAssetLeavesRecursive(pDocument, pChild.get(), sChildPath, leaves);
		}
	}

	std::vector<sMachineConfigurationAssetLeaf> CMachineConfigurationLeaf::collectAssetLeaves(AMC::CXMLDocumentInstance* pDocument)
	{
		if (pDocument == nullptr)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

		std::vector<sMachineConfigurationAssetLeaf> leaves;
		collectAssetLeavesRecursive(pDocument, pDocument->GetRootNode().get(), "", leaves);
		return leaves;
	}

	void CMachineConfigurationLeaf::validateAssetLeaves(LibMCData::PMachineConfigurationType pDataType, const std::vector<sMachineConfigurationAssetLeaf>& leaves)
	{
		if (leaves.empty())
			return;

		if (pDataType.get() == nullptr)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "asset references require a machine configuration type");

		for (auto& leaf : leaves) {
			if (leaf.m_sSHA256.empty())
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETMISMATCH, leaf.m_sPath + ": asset reference has no sha256");

			auto pAsset = pDataType->FindAssetByUUID(leaf.m_sAssetUUID);
			if (pAsset.get() == nullptr)
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETNOTFOUND, leaf.m_sPath + ": " + leaf.m_sAssetUUID);

			if (AMCCommon::CUtils::normalizeSHA256String(leaf.m_sSHA256) != AMCCommon::CUtils::normalizeSHA256String(pAsset->GetSHA256()))
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_MACHINECONFIGURATIONASSETMISMATCH, leaf.m_sPath + ": sha256 does not match asset " + leaf.m_sAssetUUID);
		}
	}

	void CMachineConfigurationLeaf::recordAssetReferences(LibMCData::PMachineConfigurationVersion pVersion, const std::vector<sMachineConfigurationAssetLeaf>& leaves)
	{
		if (pVersion.get() == nullptr)
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

		for (auto& leaf : leaves)
			pVersion->AddAssetReference(leaf.m_sPath, leaf.m_sAssetUUID);
	}

	std::vector<sMachineConfigurationAssetLeaf> CMachineConfigurationLeaf::collectAndValidateAssetLeaves(LibMCData::PMachineConfigurationType pDataType, const std::string& sXMLString)
	{
		auto pDocument = std::make_shared<AMC::CXMLDocumentInstance>();
		pDocument->parseXMLString(sXMLString);

		auto leaves = collectAssetLeaves(pDocument.get());
		validateAssetLeaves(pDataType, leaves);
		return leaves;
	}

	bool CMachineConfigurationLeaf::isUUIDListLeaf(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode)
	{
		if ((pDocument == nullptr) || (pNode == nullptr))
			return false;

		auto pNameSpace = pDocument->GetDefaultNamespace();
		return !pNode->HasAttribute(pNameSpace.get(), MACHINECONFIGURATIONLEAF_VALUE);
	}

	std::vector<std::string> CMachineConfigurationLeaf::readUUIDListItems(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::string& sPath)
	{
		if ((pDocument == nullptr) || (pNode == nullptr))
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM, "UUID list not found: " + sPath);

		auto pNameSpace = pDocument->GetDefaultNamespace();
		std::vector<std::string> items;

		for (auto pChild : pNode->getChildren()) {
			if ((pChild->GetNameSpace().get() != pNameSpace.get()) || (pChild->GetName() != MACHINECONFIGURATIONLEAF_ITEM))
				continue;

			if (items.size() >= AMC_UUIDLIST_MAXITEMS)
				throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDUUIDLIST, sPath + ": too many items");

			items.push_back(getLeafAttribute(pDocument, pChild.get(), MACHINECONFIGURATIONLEAF_UUID));
		}

		return items;
	}

	void CMachineConfigurationLeaf::writeUUIDList(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::vector<std::string>& items)
	{
		if ((pDocument == nullptr) || (pNode == nullptr))
			throw ELibMCEnvInterfaceException(LIBMCENV_ERROR_INVALIDPARAM);

		auto pNameSpace = pDocument->GetDefaultNamespace();
		pNode->RemoveChildrenWithName(pNameSpace.get(), MACHINECONFIGURATIONLEAF_ITEM);
		removeLeafAttribute(pDocument, pNode, MACHINECONFIGURATIONLEAF_VALUE);

		for (auto& sItem : items) {
			auto pItemNode = pNode->AddChild(pNameSpace, MACHINECONFIGURATIONLEAF_ITEM);
			pItemNode->AddAttribute(pNameSpace, MACHINECONFIGURATIONLEAF_UUID, sItem);
		}
	}

} // namespace Impl
} // namespace LibMCEnv
