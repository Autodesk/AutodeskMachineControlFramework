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

#include "amc_xmldocumentnode.hpp"
#include "amc_xmldocument.hpp"

#include "libmc_exceptiontypes.hpp"
#include "PugiXML/pugixml.hpp"

#include <algorithm>

using namespace AMC;

CXMLDocumentNodeInstance::CXMLDocumentNodeInstance(CXMLDocumentInstance* pDocument, CXMLDocumentNodeInstance* pParentNode, PXMLDocumentNameSpace pNameSpace, const std::string& sNodeName)
	: m_pDocument (pDocument), m_sNodeName(sNodeName), m_pParentNode (pParentNode), m_pNameSpace (pNameSpace)
{
	if (pDocument == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
	if (!checkXMLNodeName (sNodeName)) 
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDXMLNODENAME, sNodeName);
	if (pNameSpace.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_XMLNODEHASNULLNAMESPACE, sNodeName);

}

CXMLDocumentNodeInstance::~CXMLDocumentNodeInstance()
{
}

bool CXMLDocumentNodeInstance::checkXMLNodeName(const std::string& sNodeName)
{
	// Match the XML parser's name character rules, including UTF-8 bytes.
	auto isStart = [](unsigned char ch) {
		return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_' || ch == ':' || ch >= 0x80;
	};
	if (sNodeName.empty() || !isStart(sNodeName.front()))
		return false;

	return std::all_of(sNodeName.begin() + 1, sNodeName.end(), [isStart](unsigned char ch) {
		return isStart(ch) || (ch >= '0' && ch <= '9') || ch == '-' || ch == '.';
	});
}

void CXMLDocumentNodeInstance::extractFromPugiNode(pugi::xml_document* pXMLDocument, pugi::xml_node* pXMLNode, bool bIsRoot)
{
	if (pXMLDocument == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
	if (pXMLNode == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	std::string sFullName = pXMLNode->name();
	std::string sNodeName;
	std::string sNameSpacePrefix;
	splitNameSpaceName(sFullName, sNodeName, sNameSpacePrefix);

	PXMLDocumentNameSpace pNameSpace;
	if (sNameSpacePrefix.empty()) {
		pNameSpace = m_pNameSpace;
	}
	else {
		pNameSpace = m_pDocument->FindNamespaceByPrefix(sNameSpacePrefix, true);
	}

	m_sNodeName = sNodeName;
	m_pNameSpace = pNameSpace;

	auto attributes = pXMLNode->attributes();
	for (auto attribute : attributes) {

		std::string sAttributeName;
		std::string sNameSpacePrefix;		
		splitNameSpaceName (attribute.name(), sAttributeName, sNameSpacePrefix);

		if (sNameSpacePrefix != "xmlns") {

			PXMLDocumentNameSpace pNameSpace;
			if (sNameSpacePrefix.empty()) {
				pNameSpace = m_pNameSpace;
			}
			else {
				pNameSpace = m_pDocument->FindNamespaceByPrefix(sNameSpacePrefix, true);
			}

			std::string sAttributeValue = attribute.as_string();

			bool bIsValidAttribute = true;
			if (bIsRoot) {
				if (sAttributeName == "xmlns")
					bIsValidAttribute = false;
			}

			if (bIsValidAttribute)
				AddAttribute(m_pNameSpace, sAttributeName, sAttributeValue);
		}
	}

	size_t nChildIndex = 0;
	auto children = pXMLNode->children();
	for (auto child : children) {
		std::string sChildFullName(child.name ());
		if (sChildFullName.empty ()) { // Content text
			if (nChildIndex != 0)
				throw ELibMCInterfaceException(LIBMC_ERROR_XMLNODECONTAINSAMBIGOUSCONTENTDATA);

			std::string sTextContent (child.value());
			SetTextContent(sTextContent);
		}
		else {
			std::string sChildName;
			std::string sNameSpacePrefix;
			splitNameSpaceName(sChildFullName, sChildName, sNameSpacePrefix);

			PXMLDocumentNameSpace pNameSpace;
			if (sNameSpacePrefix.empty()) {
				pNameSpace = m_pNameSpace;
			}
			else {
				pNameSpace = m_pDocument->FindNamespaceByPrefix(sNameSpacePrefix, true);
			}

			auto pChildNode = std::make_shared<CXMLDocumentNodeInstance>(m_pDocument, this, pNameSpace, sChildName);

			addChildEx(pChildNode);

			pChildNode->extractFromPugiNode(pXMLDocument, &child, false);
		}
	}

}

void CXMLDocumentNodeInstance::storeToPugiNode(pugi::xml_document* pXMLDocument, pugi::xml_node* pXMLNode)
{
	if (pXMLDocument == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);
	if (pXMLNode == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	for (auto pAttribute : m_Attributes) {
		std::string sAttributeName = pAttribute->getPrefixedName();
		std::string sAttributeValue = pAttribute->getValue();

		auto attribute = pXMLNode->append_attribute(sAttributeName.c_str());
		attribute.set_value(sAttributeValue.c_str());
	}

	if (m_sTextContent.empty()) {
		for (auto pChild : m_Children) {
			std::string sChildName = pChild->getPrefixedName();

			auto child = pXMLNode->append_child(sChildName.c_str());
			pChild->storeToPugiNode(pXMLDocument, &child);
		}
	}
	else {
		pXMLNode->text().set (m_sTextContent.c_str());
	}

	
}

CXMLDocumentInstance* CXMLDocumentNodeInstance::getDocument()
{
	return m_pDocument;
}


std::vector<PXMLDocumentNodeInstance> CXMLDocumentNodeInstance::getChildren()
{
	return m_Children;
}


std::string CXMLDocumentNodeInstance::GetName()
{
	return m_sNodeName;
}

PXMLDocumentNameSpace CXMLDocumentNodeInstance::GetNameSpace()
{
	return m_pNameSpace;
}


std::string CXMLDocumentNodeInstance::GetTextContent()
{
	return m_sTextContent;
}

void CXMLDocumentNodeInstance::SetTextContent(const std::string& sTextContent)
{
	if (sTextContent.empty())
	{
		m_sTextContent = "";
	}
	else {
		if (m_Children.size() > 0)
			throw ELibMCInterfaceException(LIBMC_ERROR_XMLNODEHASCHILDREN);

		m_sTextContent = sTextContent;

	}
}


uint64_t CXMLDocumentNodeInstance::GetAttributeCount()
{	
	return m_Attributes.size ();
}

bool CXMLDocumentNodeInstance::HasAttribute(CXMLDocumentNameSpace* pNameSpace, const std::string& sName)
{
	if (pNameSpace == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto iIter = m_AttributeMap.find(std::make_pair(pNameSpace, sName));
	return iIter != m_AttributeMap.end();
}

void CXMLDocumentNodeInstance::RemoveAttribute(CXMLDocumentNameSpace* pNameSpace, const std::string& sName)
{
	if (pNameSpace == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto iIter = m_AttributeMap.find(std::make_pair(pNameSpace, sName));
	if (iIter != m_AttributeMap.end()) {

		auto lastIterator =std::remove_if(m_Attributes.begin(), m_Attributes.end(), [this, pNameSpace, sName](PXMLDocumentAttributeInstance pAttribute) {
			auto pAttributeCopy = pAttribute;
			bool bDelete = ((pAttributeCopy->getNameSpace().get() == pNameSpace) && (pAttributeCopy->getAttributeName() == sName));
			return bDelete;
		});

		m_Attributes.erase(lastIterator, m_Attributes.end());

		m_AttributeMap.erase(std::make_pair(pNameSpace, sName));
	}

}

void CXMLDocumentNodeInstance::RemoveAttributeByIndex(uint64_t nIndex)
{
	if (nIndex >= m_Attributes.size ())
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDATTRIBUTEINDEX, std::to_string(nIndex));

	auto pAttribute = m_Attributes.at(nIndex);
	m_Attributes.erase(m_Attributes.begin () + nIndex);
	m_AttributeMap.erase(std::make_pair(pAttribute->getNameSpace ().get(), pAttribute->getAttributeName ()));

}


PXMLDocumentAttributeInstance CXMLDocumentNodeInstance::GetAttribute(uint64_t nIndex)
{
	if (nIndex >= m_Attributes.size())
		throw ELibMCCustomException(LIBMC_ERROR_INVALIDATTRIBUTEINDEX, std::to_string(nIndex));

	return m_Attributes.at(nIndex);

}

PXMLDocumentAttributeInstance CXMLDocumentNodeInstance::FindAttribute(CXMLDocumentNameSpace* pNameSpace, const std::string& sName, const bool bMustExist)
{
	if (pNameSpace == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto iIter = m_AttributeMap.find(std::make_pair(pNameSpace, sName));
	if (iIter != m_AttributeMap.end()) {
		return iIter->second;
	}
	else {
		if (bMustExist) 
			throw ELibMCCustomException(LIBMC_ERROR_COULDNOTFINDATTRIBUTE, sName);

		return nullptr;

	}

}

PXMLDocumentAttributeInstance CXMLDocumentNodeInstance::AddAttribute(PXMLDocumentNameSpace pNameSpace, const std::string& sName, const std::string& sValue)
{
	if (pNameSpace == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto mapKey = std::make_pair(pNameSpace.get(), sName);
	auto iIter = m_AttributeMap.find(mapKey);
	if (iIter != m_AttributeMap.end()) 
		throw ELibMCCustomException(LIBMC_ERROR_DUPLICATEATTRIBUTE, sName);

	auto pAttribute = std::make_shared<CXMLDocumentAttributeInstance>(m_pDocument, this, pNameSpace, sName);
	pAttribute->setValue(sValue);

	m_AttributeMap.insert(std::make_pair(mapKey, pAttribute));
	m_Attributes.push_back(pAttribute);

	return pAttribute;
}

uint64_t CXMLDocumentNodeInstance::CountChildrenByName(CXMLDocumentNameSpace* pNameSpace, const std::string& sName)
{
	if (pNameSpace == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	uint64_t nCount = 0;
	for (auto child : m_Children) {
		if ((child->GetNameSpace ().get() == pNameSpace) && (child->GetName() == sName))
			nCount++;
	}

	return nCount;
}

bool CXMLDocumentNodeInstance::HasChild(CXMLDocumentNameSpace* pNameSpace, const std::string& sName)
{
	if (pNameSpace == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto iIter = m_ChildMapCounter.find(std::make_pair (pNameSpace, sName));
	return (iIter != m_ChildMapCounter.end());
}

bool CXMLDocumentNodeInstance::HasUniqueChild(CXMLDocumentNameSpace* pNameSpace, const std::string& sName)
{
	if (pNameSpace == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto iIter = m_ChildMapCounter.find(std::make_pair(pNameSpace, sName));
	if (iIter != m_ChildMapCounter.end()) {
		return (iIter->second == 1);
	}
	else {
		return false;
	}

}

PXMLDocumentNodeInstance CXMLDocumentNodeInstance::FindChild(CXMLDocumentNameSpace* pNameSpace, const std::string& sName, const bool bMustExist)
{
	if (pNameSpace == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto iIter = m_ChildMapCounter.find(std::make_pair(pNameSpace, sName));
	if (iIter != m_ChildMapCounter.end()) {
		if (iIter->second == 1)
		{
			auto iChildIter = m_ChildMap.find(std::make_pair(pNameSpace, sName));
			if (iChildIter == m_ChildMap.end ())
				throw ELibMCCustomException(LIBMC_ERROR_INTERNALNODEERROR, sName);

			return iChildIter->second;

		}
	}

	if (bMustExist)
		throw ELibMCCustomException(LIBMC_ERROR_XMLNODECHILDNOTFOUND, sName);

	return nullptr;
}

PXMLDocumentNodeInstance CXMLDocumentNodeInstance::AddChild(PXMLDocumentNameSpace pNameSpace, const std::string& sName)
{
	if (pNameSpace.get() == nullptr)
		throw ELibMCCustomException(LIBMC_ERROR_XMLNODEHASNULLNAMESPACE, sName);

	if (!m_sTextContent.empty ())
		throw ELibMCInterfaceException(LIBMC_ERROR_XMLNODEHASTEXTCONTENT);

	auto pNode = std::make_shared<CXMLDocumentNodeInstance>(m_pDocument, this, pNameSpace, sName);

	addChildEx(pNode);

	return pNode;
}

void CXMLDocumentNodeInstance::splitNameSpaceName(const std::string& sPrefixedName, std::string& sUnprefixedName, std::string& sNameSpacePrefix)
{
	auto pos = sPrefixedName.find(":");
	if (pos != std::string::npos) {
		sNameSpacePrefix = sPrefixedName.substr(0, pos);
		sUnprefixedName = sPrefixedName.substr(pos + 1);
		
		auto nextpos = sUnprefixedName.find(":");
		if (nextpos != std::string::npos) {
			throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDXMLNODEORATTRIBUTENAME, sPrefixedName);
		}

	}
	else {
		sUnprefixedName = sPrefixedName;
		sNameSpacePrefix = "";
	}

}


void CXMLDocumentNodeInstance::addChildEx (PXMLDocumentNodeInstance pNode)
{

	if (pNode.get () == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto mapKey = std::make_pair(pNode->GetNameSpace().get(), pNode->GetName());

	m_Children.push_back(pNode);
	m_ChildMap.insert(std::make_pair (mapKey, pNode));

	auto iChildIter = m_ChildMapCounter.find(mapKey);
	if (iChildIter != m_ChildMapCounter.end()) {
		iChildIter->second++;
	}
	else
	{
		m_ChildMapCounter.insert(std::make_pair (mapKey, 1));
	}

}


void CXMLDocumentNodeInstance::RemoveChild(CXMLDocumentNodeInstance* pChildInstance)
{
	if (pChildInstance == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	auto mapKey = std::make_pair(pChildInstance->GetNameSpace().get(), pChildInstance->GetName());

	m_Children.erase(std::remove_if(m_Children.begin(), m_Children.end(),
		[pChildInstance](const std::shared_ptr<CXMLDocumentNodeInstance>& ptr) {
			return ptr.get() == pChildInstance;
		}),
		m_Children.end());

	auto iChildIter = m_ChildMapCounter.find(mapKey);
	if (iChildIter != m_ChildMapCounter.end()) {
		if (iChildIter->second <= 1) {
			m_ChildMapCounter.erase(iChildIter);
			m_ChildMap.erase(mapKey);
		}
		else {
			iChildIter->second--;
			if (iChildIter->second == 1) {
				for (auto& child : m_Children) {
					if ((child->GetNameSpace().get() == mapKey.first) && (child->GetName() == mapKey.second)) {
						auto iMapIter = m_ChildMap.find(mapKey);
						if (iMapIter != m_ChildMap.end())
							iMapIter->second = child;
						else
							m_ChildMap.insert(std::make_pair(mapKey, child));
						break;
					}
				}
			}
		}
	}
}

void CXMLDocumentNodeInstance::RemoveChildrenWithName(CXMLDocumentNameSpace* pNameSpace, const std::string& sName)
{
	if (pNameSpace == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	m_Children.erase(std::remove_if(m_Children.begin(), m_Children.end(),
		[pNameSpace, sName](const std::shared_ptr<CXMLDocumentNodeInstance>& ptr) {
			return (ptr->GetNameSpace().get() == pNameSpace) && (ptr->GetName () == sName);
		}),
		m_Children.end());


	auto mapKey = std::make_pair(pNameSpace, sName);

	m_ChildMap.erase(mapKey);
	m_ChildMapCounter.erase(mapKey);

}

std::string CXMLDocumentNodeInstance::getPrefixedName()
{
	if (m_sNodeName.find(':') != std::string::npos)
		return m_sNodeName;

	std::string sNameSpacePrefix = m_pNameSpace->getPrefix();
	if (!sNameSpacePrefix.empty())
		return sNameSpacePrefix + ":" + m_sNodeName;
	else
		return m_sNodeName;
}

bool CXMLDocumentNodeInstance::compareName(const std::string& sNameSpace, const std::string& sName)
{
	auto pNameSpace = m_pDocument->FindNamespace(sNameSpace, true);
	return ((pNameSpace.get() == m_pNameSpace.get()) && (m_sNodeName == sName));
}

void CXMLDocumentNodeInstance::CopyFrom(CXMLDocumentNodeInstance* pFromInstance)
{
	if (pFromInstance == nullptr)
		throw ELibMCInterfaceException(LIBMC_ERROR_INVALIDPARAM);

	uint64_t nAttributeCount = pFromInstance->GetAttributeCount();
	for (uint64_t nIndex = 0; nIndex < nAttributeCount; nIndex++) {
		auto pAttribute = pFromInstance->GetAttribute(nIndex);
		std::string sAttributeNameSpace = pAttribute->getNameSpace()->getNameSpaceName ();

		auto pNewNameSpace = m_pDocument->FindNamespace(sAttributeNameSpace, true);
		AddAttribute(pNewNameSpace, pAttribute->getAttributeName(), pAttribute->getValue());
	}

	auto children = pFromInstance->getChildren();
	for (auto child : children) {
		std::string sChildName = child->GetName();
		std::string sChildNameSpace = child->GetNameSpace()->getNameSpaceName();

		auto pNewNameSpace = m_pDocument->FindNamespace(sChildNameSpace, true);
		auto pNewNode = std::make_shared<CXMLDocumentNodeInstance>(m_pDocument, this, pNewNameSpace, sChildName);
		addChildEx  (pNewNode);

		pNewNode->CopyFrom(child.get());
	}

	std::string sTextContent = pFromInstance->GetTextContent();
	if (!sTextContent.empty ())
		SetTextContent (sTextContent);

}
