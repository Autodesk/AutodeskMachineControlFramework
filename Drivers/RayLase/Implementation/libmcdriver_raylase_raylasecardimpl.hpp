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


Abstract: This is the class declaration of CRaylaseCard

*/


#ifndef __LIBMCDRIVER_RAYLASE_RAYLASECARDIMPL
#define __LIBMCDRIVER_RAYLASE_RAYLASECARDIMPL

#include "libmcdriver_raylase_interfaces.hpp"
#include "libmcdriver_raylase_sdk.hpp"
#include "libmcdriver_raylase_raylasecardlist.hpp"
#include "libmcdriver_raylase_nlightdriverimpl.hpp"
#include "libmcdriver_raylase_raylaseiocyclemapping.hpp"

namespace LibMCDriver_Raylase {
namespace Impl {

#define RAYLASE_LISTONCARDNOTSET 0xffffffff
#define RAYLASE_MAXLISTONCARDID 256



class CRaylaseCardImpl;
typedef std::shared_ptr<CRaylaseCardImpl> PRaylaseCardImpl;

typedef struct _ScanningTimeoutData {
	LibMCEnv::CDriverEnvironment* m_pDriverEnvironment;
	uint64_t m_nTimeOutInMilliseconds;
} sScanningTimeoutData;



class CRaylaseCardImpl {
private:

	LibMCEnv::PWorkingDirectory m_pWorkingDirectory;

	LibMCEnv::PDriverEnvironment m_pDriverEnvironment;
	LibMCEnv::PWorkingFile m_pLoggingFile;

	PRaylaseSDK m_pSDK;
	std::string m_sCardName;
	std::string m_sCardIP;
	uint32_t m_nPort;

	uint32_t m_nAssignedLaserIndex;

	double m_dMaxLaserPowerInWatts;
	LibMCDriver_Raylase::eLaserPowerPolicy m_LaserPowerPolicy;

	rlHandle m_Handle;
	bool m_bSimulationMode;

	bool m_bSimulatedPilotIsEnabled;
	bool m_bSimulatedPilotIsArmed;
	bool m_bSimulatedPilotIsAlarm;

	PRaylaseCoordinateTransform m_pCoordinateTransform;
	PNLightDriverImpl m_pNLightDriverImpl;

	std::map<std::string, ePartSuppressionMode> m_PartSuppressions;
	PRaylaseCardIOCycleMapping m_pIOCycleMapping;

public:
	
	static PRaylaseCardImpl connectByIP(PRaylaseSDK pSDK, const std::string& sCardName, const std::string& sCardIP, uint32_t nPort, double dMaxLaserPowerInWatts, bool bSimulationMode, LibMCEnv::PDriverEnvironment pDriverEnvironment, LibMCEnv::PWorkingDirectory pWorkingDirectory);

	CRaylaseCardImpl(PRaylaseSDK pSDK, const std::string& sCardName, const std::string& sCardIP, uint32_t nPort, double dMaxLaserPowerInWatts, bool bSimulationMode, LibMCEnv::PDriverEnvironment pDriverEnvironment, LibMCEnv::PWorkingDirectory pWorkingDirectory);
	
	virtual ~CRaylaseCardImpl();

	std::string getCardName();

	void ResetToSystemDefaults();

	void EnableCommandLogging();

	void DisableCommandLogging();

	void LaserOn();

	void LaserOff();

	void ArmLaser(const bool bShallBeArmed);

	bool IsLaserArmed();

	void EnablePilot(const bool bShallBeEnabled);

	bool PilotIsEnabled();

	void GetLaserStatus(bool& bPilotIsEnabled, bool& bLaserIsArmed, bool& bLaserAlarm);

	bool IsConnected();

	void Disconnect();

	void addPartSuppression(const std::string& sPartUUID, const LibMCDriver_Raylase::ePartSuppressionMode eSuppressionMode);

	void clearAllPartSuppressions();

	void setLaserPowerPolicy(const LibMCDriver_Raylase::eLaserPowerPolicy ePolicy);

	LibMCDriver_Raylase::eLaserPowerPolicy getLaserPowerPolicy();

	bool checkBuildLaserPowerRange(LibMCEnv::PBuild pBuild, double& dMinPowerInWatts, double& dMaxPowerInWatts);

	void removePartSuppression(const std::string& sPartUUID);

	LibMCDriver_Raylase::ePartSuppressionMode getPartSuppressionMode(const std::string& sPartUUID);

	void assignLaserIndex(uint32_t nLaserIndex);

	uint32_t getAssignedLaserIndex();

	bool isSimulationMode();

	LibMCEnv::PDriverEnvironment getDriverEnvironment ();

	PRaylaseCardList createNewList();

	void abortListExecution();

	rlHandle getHandle ();

	PRaylaseCoordinateTransform getCoordinateTransform();

	PNLightDriverImpl getNlightImplementation ();

	double getMaxLaserPowerInWatts ();

	PRaylaseIOCycleImpl createIOCycle(uint32_t nCycleID);

	bool ioCycleExists(uint32_t nCycleID) const;

	PRaylaseIOCycleImpl getIOCycle(uint32_t nCycleID) const;

	void removeIOCycle(uint32_t nCycleID);

	PRaylaseCardIOCycleMapping getIOCycleMapping();

};

} // namespace Impl
} // namespace LibMCDriver_Raylase

#endif // __LIBMCDRIVER_RAYLASE_RAYLASECARDIMPL
