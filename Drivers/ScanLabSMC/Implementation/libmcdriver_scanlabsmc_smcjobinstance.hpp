/*++

Copyright (C) 2023 Autodesk Inc.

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


Abstract: This is the class declaration of CSMCJob

*/


#ifndef __LIBMCDRIVER_SCANLABSMC_SMCJOBINSTANCE
#define __LIBMCDRIVER_SCANLABSMC_SMCJOBINSTANCE

#include "libmcdriver_scanlabsmc_interfaces.hpp"

#include "libmcdriver_scanlabsmc_smccontexthandle.hpp"
#include "libmcdriver_scanlabsmc_sdk.hpp"


namespace LibMCDriver_ScanLabSMC {
namespace Impl {



class CSMCJobInstance {
private:
private:

	PSMCContextHandle m_pContextHandle;
	PScanLabSMCSDK m_pSDK;
	LibMCEnv::PDriverEnvironment m_pDriverEnvironment;

	LibMCEnv::PWorkingDirectory m_pWorkingDirectory;
	std::string m_sSimulationSubDirectory;

	slscJobID m_JobID;
	bool m_bIsFinalized;

	bool m_bHasJobDuration;
	double m_dJobDuration;

	bool m_bSendToHardware;
	bool m_bSimulationFileOutputEnabled;
	double m_dMaxPowerInWatts;
	LibMCDriver_ScanLabSMC::eLaserPowerPolicy m_LaserPowerPolicy;

	// Module recording of the planned layer (simulation mode only). Deleted as soon as
	// LoadRawSimulationData has handed the content to the caller, or in the destructor.
	LibMCEnv::PWorkingFile m_tmpSimulationFile;

	// Returns the analog output factor between 0 and 1. Fails out of range with the Strict laser power policy.
	double convertPowerToFactor(double dPowerInWatts);

	// Absolute path of the directory SMC writes its simulation output into (no trailing slash).
	std::string m_sSimulationOutputDirectory;

	// Base name of the SMC simulation output without extension, e.g. Simulation_ID_1_TS_1791536807083.
	// SMC rotates its output into <base>.csv, <base>.1.csv, <base>.2.csv, ... plus <base>.xml, so the
	// whole set is deleted by this prefix. Empty while unknown or if the file output is disabled.
	std::string m_sSimulationOutputFilePrefix;

	// End point of the last hatch mark, valid while the scanner is known to stand there (from the
	// end of a hatch mark until the next polyline or the end of the job). A hatch that starts at
	// this point continues the mark without a jump, see jumpToHatchStart.
	bool m_bHasHatchMarkEnd;
	double m_dHatchMarkEndX;
	double m_dHatchMarkEndY;

	// Moves the scanner to the start of a hatch. Toolpaths with power optimisation split a line into
	// consecutive hatches that each start where the previous one ended. A jump to the current position
	// becomes a zero-length segment that SCANmotionControl has to pass at mark speed, which ruckig
	// cannot plan ("Failed to calculate optimal profile with ruckig", ErrorSynchronizationCalculation).
	// Such a hatch is therefore marked on from the current position without a jump.
	void jumpToHatchStart(slscHandle contextHandle, double dStartX, double dStartY);

	// Records where a hatch mark ended (see m_bHasHatchMarkEnd).
	void setHatchMarkEnd(double dEndX, double dEndY);

	// Forgets the end point of the last hatch mark, so that the next hatch starts with a jump.
	void clearHatchMarkEnd();

	// Deletes a managed working file if it exists. A failure is logged as a warning and never thrown:
	// the file stays managed and is removed with the working directory at the latest.
	void deleteWorkingFileQuietly(LibMCEnv::PWorkingFile& pFile, const std::string& sPurpose);

	// Asks SMC for the simulation output file name of this job. Never throws; an SMC error leaves the
	// prefix empty. Idempotent.
	void resolveSimulationOutputFilePrefix();

	// Absolute name of the SMC simulation output file as reported by SMC (for the parsers).
	std::string getSimulationOutputFileName();

	// Deletes every simulation output file of this job (see m_sSimulationOutputFilePrefix). Never throws.
	void deleteSimulationOutputFilesQuietly();

	void drawPolylineEx(slscHandle contextHandle, const uint64_t nPointsBufferSize, const LibMCDriver_ScanLabSMC::sPoint2D* pPointsBuffer, bool bIsClosed, double dPowerInWatts);
	void drawHatchesEx(const LibMCDriver_ScanLabSMC_uint64 nHatchesBufferSize, const LibMCDriver_ScanLabSMC::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dZValue);
	void drawHatchesExLinearPower(const LibMCDriver_ScanLabSMC_uint64 nHatchesBufferSize, const LibMCDriver_ScanLabSMC::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dZValue, std::vector<double>& PowerValues1, std::vector<double>& PowerValues2);
	void drawHatchesExNonLinearPower(const LibMCDriver_ScanLabSMC_uint64 nHatchesBufferSize, const LibMCDriver_ScanLabSMC::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dZValue, std::vector<double>& PowerValues1, std::vector<double>& PowerValues2, std::vector<uint32_t> SubInterpolationCounts, std::vector<LibMCEnv::sHatch2DSubInterpolationData> SubInterpolationData);

public:

	CSMCJobInstance(PSMCContextHandle pContextHandle, LibMCEnv::PDriverEnvironment pDriverEnvironment, double dStartPositionX, double dStartPositionY, LibMCEnv::PWorkingDirectory pWorkingDirectory, std::string sSimulationSubDirectory, bool bSendToHardware, bool bSimulationFileOutputEnabled, double dMaxPowerInWatts, LibMCDriver_ScanLabSMC::eLaserPowerPolicy laserPowerPolicy);

	virtual ~CSMCJobInstance();


	LibMCDriver_ScanLabSMC_uint64 GetJobID();

	void Finalize();

	bool IsFinalized();

	void DrawPolyline(const LibMCDriver_ScanLabSMC_uint64 nPointsBufferSize, const LibMCDriver_ScanLabSMC::sPoint2D * pPointsBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dMinimalMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dCornerTolerance, const LibMCDriver_ScanLabSMC_double dZValue);

	void DrawLoop(const LibMCDriver_ScanLabSMC_uint64 nPointsBufferSize, const LibMCDriver_ScanLabSMC::sPoint2D * pPointsBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dMinimalMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dCornerTolerance, const LibMCDriver_ScanLabSMC_double dZValue);

	void DrawHatches(const LibMCDriver_ScanLabSMC_uint64 nHatchesBufferSize, const LibMCDriver_ScanLabSMC::sHatch2D * pHatchesBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dZValue);

	bool IsReady();

	void Execute(const bool bBlocking);

	bool IsExecuting();

	void WaitForExecution(const LibMCDriver_ScanLabSMC_uint32 nTimeOutInMilliseconds);

	void StopExecution();

	void AddLayerToList(LibMCEnv::PToolpathLayer pLayer);

	void ReadSimulationFile(LibMCEnv::PDataTable pDataTable);

	double GetJobCharacteristic(const LibMCDriver_ScanLabSMC::eJobCharacteristic eValueType);

	double GetJobDuration();

	void ExecuteLaserInitSequence();
	
	void ExecuteLaserShutdownSequence();

	void LoadRawSimulationData(LibMCDriver_ScanLabSMC_uint64 nDataBufferSize, LibMCDriver_ScanLabSMC_uint64* pDataNeededCount, LibMCDriver_ScanLabSMC_uint8* pDataBuffer);

private:

	void ReadSimulationFile_SMC_v0_8(LibMCEnv::PDataTable pDataTable);

	void ReadSimulationFile_SMC_v1_0(LibMCEnv::PDataTable pDataTable);

	void ReadLogRecordFile(LibMCEnv::PDataTable pDataTable);
};

typedef std::shared_ptr<CSMCJobInstance> PSMCJobInstance;

} // namespace Impl
} // namespace LibMCDriver_ScanLabSMC

#endif // __LIBMCDRIVER_SCANLABSMC_SMCJOBINSTANCE
