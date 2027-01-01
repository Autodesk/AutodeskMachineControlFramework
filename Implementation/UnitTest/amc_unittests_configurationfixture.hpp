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

#pragma once

#include "amc_unittests_environmentfixture.hpp"
#include "amc_assetdefinition.hpp"
#include "amc_uuidlist.hpp"
#include "amc_scalarfunction.hpp"
#include <set>

namespace AMCUnitTest {

	// V1 stores speed in m/s. V2 stores mm/s. V3 moves it into the scan group.
	struct CConfigurationFixture : CEnvironmentFixture {
		using CEnvironmentFixture::CEnvironmentFixture;
		static constexpr const char* schema = "com.autodesk.unittest.laser";
		static constexpr const char* xsd = R"(<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:element name="Configuration"/></xs:schema>)";
		std::string operatorID = user->getUUID();
		std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationHandler> handler = own(state.CreateMachineConfigurationHandler());
		std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationType> type = own(handler->RegisterMachineConfigurationType(schema, "Laser"));

		static std::string xml(unsigned version)
		{
			std::string doc = std::string("<Configuration xmlns=\"") + schema + "\"><Power value=\"200\"/>";
			if (version == 1)
				doc += R"(<Speed value="0.5"/>)";
			else if (version == 2)
				doc += R"(<Speed value="500"/><Flow value="15"/>)";
			else
				doc += R"(<Scan><Velocity value="500"/></Scan><Flow value="15"/><Heat value="150"/>)";
			return doc + "</Configuration>";
		}

		void migrations()
		{
			type->AddLinearConversionMigrationStep(2, "Speed", 1000, 0);
			type->AddMoveMigrationStep(3, "Speed", "Scan/Velocity");
		}

		void ensure(unsigned version = 1)
		{
			std::unique_ptr<LibMCEnv::Impl::IMachineConfigurationXSD> added(type->EnsureXSDVersion(xsd, version, xml(version)));
		}

		auto active() { return own(type->GetActiveConfigurationVersion()); }
		auto edit() { return own(type->GetActiveConfiguration()); }

		auto calibrate()
		{
			auto current = edit();
			current->SetDoubleParameter("Speed", 0.8);
			current->SetIntegerParameter("Power", 225);
			return own(current->CommitAndActivate(operatorID, "Calibration"));
		}

		AMC::PParameterGroup mapParameters(const std::string& speedPath = "Speed")
		{
			auto group = parameters->addGroup("laser", "Laser");
			group->setJournal(nullptr, "main");
			group->addNewIntParameter("power", "Power", 200);
			group->addNewDoubleParameter("speed", "Speed", 0.5, 0.001);
			group->setParameterConfigurationMapping("power", schema, "Power");
			group->setParameterConfigurationMapping("speed", schema, speedPath);
			system()->stateMachineData()->registerParameterHandler("main", parameters, clock);
			return group;
		}

		static Bytes payload() { return {0, 17, 255, 0, 23}; }

		auto asset(const Bytes& data = payload(), const std::string& assetClass = "correction")
		{
			return own(type->ImportAssetFromBuffer(assetClass, "lens.ct5", "application/octet-stream", data.size(), data.data(), operatorID));
		}

		auto curve()
		{
			const double x[] = {0, 1, 2}, y[] = {0, 5, 15};
			return own(state.CreateScalarFunction(3, x, 3, y));
		}
	};

	template<class T> size_t configurationCount(std::unique_ptr<T> items)
	{
		size_t count = 0;
		while (items->MoveNext())
			++count;
		return count;
	}
}
