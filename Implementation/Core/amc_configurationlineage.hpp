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

#ifndef __AMC_CONFIGURATIONLINEAGE
#define __AMC_CONFIGURATIONLINEAGE

#include "amc_configurationregistry.hpp"
#include "amc_xmldocument.hpp"
#include "amc_xmldocumentnode.hpp"

#include <memory>
#include <string>
#include <vector>
#include <map>
#include <set>

namespace AMC {

	// One version of a lineage (a machine configuration type or a library entry).
	struct sLineageVersion {
		std::string m_sUUID;
		std::string m_sParentUUID;
		std::string m_sElevatedFromUUID;
		uint32_t m_nSchemaVersion = 0;
		uint32_t m_nMinReaderVersion = 0;
		// Unique within the lineage and increasing with creation.
		uint32_t m_nVersionNumber = 0;
		// Generated default versions never act as a source for elevation.
		bool m_bIsDefault = false;
	};

	enum class eLineageAction : uint32_t {
		// Branch head is up to date.
		UseHead = 1,
		// A newer version on an older branch is elevated on top of the branch head.
		ElevateIntoHead = 2,
		// No branch head yet. The newest version is of an older schema and is elevated onto the defaults.
		ElevateIntoDefaults = 3,
		// No branch head yet. The newest version is of a newer schema that this schema can read.
		DeriveIntoDefaults = 4,
		// No branch head yet, and nothing that can be carried over.
		UseDefaults = 5,
		// No branch head yet, but the newest version already has this schema (e.g. a database from before branches).
		AdoptAsHead = 6
	};

	struct sLineagePlan {
		eLineageAction m_Action = eLineageAction::UseDefaults;
		std::string m_sSourceUUID;
		// If not empty, only leaves that differ between this version and the source are carried over.
		std::string m_sChangeBaseUUID;
	};

	class CConfigurationLineage {
	public:

		// Decides how a lineage is opened on the branch of nRuntimeSchemaVersion. sHeadUUID is the current head of that
		// branch, or empty.
		static sLineagePlan planBranchOpening(uint32_t nRuntimeSchemaVersion, const std::string& sHeadUUID, const std::vector<sLineageVersion>& versions);

		// A leaf is an element without element children, or an element whose children form a list
		// (Point or Item children, or repeated child names). Lists are always carried over as a whole.
		static bool isLeafNode(CXMLDocumentNodeInstance* pNode);

		static std::map<std::string, PXMLDocumentNodeInstance> collectLeaves(CXMLDocumentInstance* pDocument);

		// Canonical text of a leaf (attributes, text and children) for change detection.
		static std::string serializeLeaf(CXMLDocumentNodeInstance* pNode);

		// Copies the leaves of sSourceXML into sBaseXML and returns the result. Migration steps are applied to the
		// source leaves first. Leaves whose (migrated) path does not exist in the base are dropped.
		// If sChangeBaseXML is not empty, only leaves that differ from sChangeBaseXML (same schema as the source) are copied.
		static std::string transferLeaves(const std::string& sSourceXML, const std::string& sChangeBaseXML, const std::string& sBaseXML, const std::vector<sConfigurationMigrationStep>& steps, std::vector<std::string>& transferredPaths);

		static void copyNodeContent(CXMLDocumentNodeInstance* pSource, CXMLDocumentInstance* pTargetDocument, CXMLDocumentNodeInstance* pTarget, const std::string& sSourceDefaultNamespace);

	};

}

#endif //__AMC_CONFIGURATIONLINEAGE
