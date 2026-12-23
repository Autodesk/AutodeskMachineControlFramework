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


Abstract: Reading and writing of scalar function and asset leaves in machine configuration XML.

	Scalar function leaf: <Leaf xunit="%" yunit="W"><Point x="0" y="0"/>...</Leaf>
	Asset leaf: <Leaf asset="uuid" sha256="..." filename="..." size="..." mimetype="..."/>
	An asset leaf without asset attribute (or with the nil UUID) has no asset assigned.

*/


#ifndef __LIBMCENV_MACHINECONFIGURATIONLEAF
#define __LIBMCENV_MACHINECONFIGURATIONLEAF

#include "amc_xmldocument.hpp"
#include "amc_xmldocumentnode.hpp"
#include "amc_scalarfunction.hpp"
#include "libmcdata_dynamic.hpp"

#include <string>
#include <vector>

namespace LibMCEnv {
namespace Impl {

	typedef struct _sMachineConfigurationAssetLeaf {
		std::string m_sPath;
		std::string m_sAssetUUID;
		std::string m_sSHA256;
	} sMachineConfigurationAssetLeaf;

	class CMachineConfigurationLeaf {
	public:

		static bool hasScalarFunctionPoints(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode);
		static std::vector<AMC::sScalarFunctionPoint> readScalarFunctionPoints(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::string& sPath);
		static void writeScalarFunction(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::vector<AMC::sScalarFunctionPoint>& points, const std::string& sXUnit, const std::string& sYUnit);

		static bool hasAssetReference(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode);
		// Returns the nil UUID if no asset is assigned.
		static std::string readAssetUUID(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode);
		static std::string readAssetSHA256(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode);
		// A null asset writes a leaf without asset assigned.
		static void writeAssetReference(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, LibMCData::PMachineConfigurationAsset pAsset);

		static std::vector<sMachineConfigurationAssetLeaf> collectAssetLeaves(AMC::CXMLDocumentInstance* pDocument);

		// Every referenced asset must exist for the type and match the recorded SHA256.
		static void validateAssetLeaves(LibMCData::PMachineConfigurationType pDataType, const std::vector<sMachineConfigurationAssetLeaf>& leaves);
		static void recordAssetReferences(LibMCData::PMachineConfigurationVersion pVersion, const std::vector<sMachineConfigurationAssetLeaf>& leaves);

		static std::vector<sMachineConfigurationAssetLeaf> collectAndValidateAssetLeaves(LibMCData::PMachineConfigurationType pDataType, const std::string& sXMLString);

		// A UUID list leaf holds one <Item uuid="..."/> child per entry and no value attribute.
		static bool isUUIDListLeaf(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode);
		static std::vector<std::string> readUUIDListItems(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::string& sPath);
		static void writeUUIDList(AMC::CXMLDocumentInstance* pDocument, AMC::CXMLDocumentNodeInstance* pNode, const std::vector<std::string>& items);

	};

} // namespace Impl
} // namespace LibMCEnv

#endif // __LIBMCENV_MACHINECONFIGURATIONLEAF
