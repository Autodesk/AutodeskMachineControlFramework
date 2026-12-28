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

#include "amc_unittests.hpp"

#include "amc_unittests_libmcdata_storage.hpp"
#include "amc_unittests_libmcdata_logging.hpp"
#include "amc_unittests_libmcdata_journal.hpp"
#include "amc_unittests_libmcdata_alerts.hpp"
#include "amc_unittests_libmcdata_telemetryreader.hpp"
#include "amc_unittests_libmcdata_buildjobs.hpp"
#include "amc_unittests_libmcdata_users.hpp"
#include "amc_unittests_libmcdata_persistency.hpp"

#include "amc_unittests_libmcdata_datamodel.hpp"
#include "amc_unittests_libmcdata_installationinfo.hpp"
#include "amc_unittests_libmcdata_machineconfig.hpp"
#include "amc_unittests_libmcdata_library.hpp"
#include "amc_unittests_configurationlineage.hpp"
#include "amc_unittests_libmcdata_customdata.hpp"
#include "amc_unittests_libmcdata_datacapture.hpp"
#include "amc_unittests_libmcdata_executiondeletion.hpp"

using namespace AMCUnitTest;

void CUnitTests::registerDataTests()
{
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_Storage>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_Logging>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_Journal>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_Alerts>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_TelemetryReader>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_BuildJobs>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_Users>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_Persistency>());

	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_DataModel>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_InstallationInfo>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_MachineConfig>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_Library>());
	registerTestGroup(std::make_shared <CUnitTestGroup_ConfigurationLineage>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_CustomData>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_DataCapture>());
	registerTestGroup(std::make_shared <CUnitTestGroup_LibMCData_ExecutionDeletion>());
}
