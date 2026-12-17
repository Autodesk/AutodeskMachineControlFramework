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

#include "amcdata_databasemigrator_library.hpp"
#include "libmcdata_interfaceexception.hpp"

namespace AMCData {
		
	void CDatabaseMigrationClass_Library::increaseSchemaVersion(PSQLTransaction pTransaction, uint32_t nCurrentVersionIndex)
	{

		if (pTransaction.get() == nullptr)
			throw ELibMCDataInterfaceException(LIBMCDATA_ERROR_INVALIDPARAM);

		switch (nCurrentVersionIndex) {
		case 28: {
			std::string sKinds = "CREATE TABLE `library_kinds` (";
			sKinds += "`uuid` varchar ( 64 ) UNIQUE NOT NULL,";
			sKinds += "`schematype` varchar ( 256 ) UNIQUE NOT NULL,";
			sKinds += "`name` varchar ( 256 ) NOT NULL,";
			sKinds += "`selectedentryuuid` varchar ( 64 ) NOT NULL,";
			sKinds += "`timestamp` varchar ( 64 ) NOT NULL)";
			pTransaction->executeStatement(sKinds);

			std::string sXSDs = "CREATE TABLE `library_xsds` (";
			sXSDs += "`uuid` varchar ( 64 ) UNIQUE NOT NULL,";
			sXSDs += "`kinduuid` varchar ( 64 ) NOT NULL,";
			sXSDs += "`schemaversion` INTEGER NOT NULL,";
			sXSDs += "`minreaderversion` INTEGER NOT NULL,";
			sXSDs += "`xsdstring` text NOT NULL,";
			sXSDs += "`timestamp` varchar ( 64 ) NOT NULL,";
			sXSDs += "UNIQUE (`kinduuid`, `schemaversion`))";
			pTransaction->executeStatement(sXSDs);

			std::string sGroups = "CREATE TABLE `library_groups` (";
			sGroups += "`uuid` varchar ( 64 ) UNIQUE NOT NULL,";
			sGroups += "`kinduuid` varchar ( 64 ) NOT NULL,";
			sGroups += "`name` varchar ( 256 ) NOT NULL,";
			sGroups += "`sortorder` INTEGER NOT NULL,";
			sGroups += "`timestamp` varchar ( 64 ) NOT NULL)";
			pTransaction->executeStatement(sGroups);

			std::string sEntries = "CREATE TABLE `library_entries` (";
			sEntries += "`uuid` varchar ( 64 ) UNIQUE NOT NULL,";
			sEntries += "`kinduuid` varchar ( 64 ) NOT NULL,";
			sEntries += "`groupuuid` varchar ( 64 ) NOT NULL,";
			sEntries += "`name` varchar ( 256 ) NOT NULL,";
			sEntries += "`description` varchar ( 1024 ) NOT NULL,";
			sEntries += "`archived` INTEGER NOT NULL,";
			sEntries += "`useruuid` varchar ( 64 ) NOT NULL,";
			sEntries += "`timestamp` varchar ( 64 ) NOT NULL)";
			pTransaction->executeStatement(sEntries);

			// Versions are only ever inserted. The tree is formed by the parent links; restored and elevated versions
			// additionally reference the version whose content they took.
			std::string sVersions = "CREATE TABLE `library_entryversions` (";
			sVersions += "`uuid` varchar ( 64 ) UNIQUE NOT NULL,";
			sVersions += "`entryuuid` varchar ( 64 ) NOT NULL,";
			sVersions += "`xsduuid` varchar ( 64 ) NOT NULL,";
			sVersions += "`schemaversion` INTEGER NOT NULL,";
			sVersions += "`versionnumber` INTEGER NOT NULL,";
			sVersions += "`parentversionuuid` varchar ( 64 ) NOT NULL,";
			sVersions += "`restoredfromuuid` varchar ( 64 ) NOT NULL,";
			sVersions += "`elevatedfromuuid` varchar ( 64 ) NOT NULL,";
			sVersions += "`name` varchar ( 256 ) NOT NULL,";
			sVersions += "`released` INTEGER NOT NULL,";
			sVersions += "`settingsxml` text NOT NULL,";
			sVersions += "`sequencesxml` text NOT NULL,";
			sVersions += "`sha256` varchar ( 64 ) NOT NULL,";
			sVersions += "`useruuid` varchar ( 64 ) NOT NULL,";
			sVersions += "`timestamp` varchar ( 64 ) NOT NULL,";
			sVersions += "UNIQUE (`entryuuid`, `versionnumber`))";
			pTransaction->executeStatement(sVersions);

			std::string sBranches = "CREATE TABLE `library_entrybranches` (";
			sBranches += "`entryuuid` varchar ( 64 ) NOT NULL,";
			sBranches += "`schemaversion` INTEGER NOT NULL,";
			sBranches += "`headversionuuid` varchar ( 64 ) NOT NULL,";
			sBranches += "`releasedversionuuid` varchar ( 64 ) NOT NULL,";
			sBranches += "`timestamp` varchar ( 64 ) NOT NULL,";
			sBranches += "UNIQUE (`entryuuid`, `schemaversion`))";
			pTransaction->executeStatement(sBranches);

			std::string sAssets = "CREATE TABLE `library_assets` (";
			sAssets += "`uuid` varchar ( 64 ) UNIQUE NOT NULL,";
			sAssets += "`kinduuid` varchar ( 64 ) NOT NULL,";
			sAssets += "`streamuuid` varchar ( 64 ) NOT NULL,";
			sAssets += "`sha256` varchar ( 64 ) NOT NULL,";
			sAssets += "`filename` varchar ( 256 ) NOT NULL,";
			sAssets += "`mimetype` varchar ( 256 ) NOT NULL,";
			sAssets += "`size` INTEGER NOT NULL,";
			sAssets += "`useruuid` varchar ( 64 ) NOT NULL,";
			sAssets += "`timestamp` varchar ( 64 ) NOT NULL,";
			sAssets += "UNIQUE (`kinduuid`, `sha256`))";
			pTransaction->executeStatement(sAssets);

			pTransaction->executeStatement("CREATE INDEX `idx_library_entryversions_entry` ON `library_entryversions` (`entryuuid`)");
			pTransaction->executeStatement("CREATE INDEX `idx_library_entries_kind` ON `library_entries` (`kinduuid`)");

			break;
		}

		}
	}



}

