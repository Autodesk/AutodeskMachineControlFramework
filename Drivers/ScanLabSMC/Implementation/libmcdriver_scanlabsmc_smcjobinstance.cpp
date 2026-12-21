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


Abstract: This is a stub class definition of CSMCJob

*/

#include "libmcdriver_scanlabsmc_smcjob.hpp"
#include "libmcdriver_scanlabsmc_interfaceexception.hpp"
#include "libmcdriver_scanlabsmc_sdk.hpp"
#include "libmcdriver_scanlabsmc_smcsimulationparser.hpp"
#include "libmcdriver_scanlabsmc_smccsvparser.hpp"

// Include custom headers here.
#define SCANLABSMC_MICROSTEPSPERSECOND 100000
#define SCANLABSMC_MIN_MAXPOWERINWATTS 1.0
#define SCANLABSMC_MAX_MAXPOWERINWATTS 1000000.0
#define SCANLABSMC_LASERPOWERPOLICY_TOLERANCE 1.0E-6

// A hatch whose start lies within this distance of the end of the previous hatch mark (in mm,
// per axis) continues that mark without a jump. Toolpath coordinates are integer multiples of
// the toolpath unit (typically 1 um), so a real gap is far larger than this.
#define SCANLABSMC_HATCHCHAIN_TOLERANCE_MM 1.0E-6

#include <array>
#include <thread>
#include <cmath>
#include <cstring>
#include <chrono>
#include <filesystem>
#include <system_error>

using namespace LibMCDriver_ScanLabSMC::Impl;

/*************************************************************************************************************************
 Class definition of CSMCJob
**************************************************************************************************************************/

CSMCJobInstance::CSMCJobInstance(PSMCContextHandle pContextHandle, LibMCEnv::PDriverEnvironment pDriverEnvironment, double dStartPositionX, double dStartPositionY, LibMCEnv::PWorkingDirectory pWorkingDirectory, std::string sSimulationSubDirectory, bool bSendToHardware, bool bSimulationFileOutputEnabled, double dMaxPowerInWatts, LibMCDriver_ScanLabSMC::eLaserPowerPolicy laserPowerPolicy)
    : m_pContextHandle(pContextHandle), 
    m_pDriverEnvironment(pDriverEnvironment),
    m_pWorkingDirectory (pWorkingDirectory),
    m_sSimulationSubDirectory (sSimulationSubDirectory),
    m_JobID(0),
    m_bIsFinalized(false),
    m_bHasJobDuration (false),
    m_dJobDuration (0.0),
    m_bSendToHardware (bSendToHardware),
    m_bSimulationFileOutputEnabled (bSimulationFileOutputEnabled),
    m_dMaxPowerInWatts (dMaxPowerInWatts),
    m_LaserPowerPolicy (laserPowerPolicy),
    m_bHasHatchMarkEnd (false),
    m_dHatchMarkEndX (0.0),
    m_dHatchMarkEndY (0.0)
{
    if (m_pWorkingDirectory.get() == nullptr)
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);
    if (m_pContextHandle.get() == nullptr)
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);
    if (m_pDriverEnvironment.get() == nullptr)
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);

    m_pSDK = m_pContextHandle->getSDK();

    // Same layout as SimOutputFileDirectory in CSMCConfiguration::buildConfigurationXML.
    m_sSimulationOutputDirectory = m_pWorkingDirectory->GetAbsoluteFilePath();
    if (!m_sSimulationSubDirectory.empty())
        m_sSimulationOutputDirectory += "/" + m_sSimulationSubDirectory;

    auto contextHandle = m_pContextHandle->getHandle();

    if (m_bSendToHardware) {

        // Initialize digital output to 0
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_ctrl_write_digital_x(contextHandle, slsc_DigitalOutput::slsc_DigitalOutput_1, 0));

        // Begin job
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_begin(contextHandle, &m_JobID));

        // Set digital output to 1
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_write_digital_x(contextHandle, slsc_DigitalOutput::slsc_DigitalOutput_1, 1, 0));

        slsc_RecordSet eRecordSetA = slsc_RecordSet::slsc_RecordSet_SetPositions;
        slsc_RecordSet eRecordSetB = slsc_RecordSet::slsc_RecordSet_LaserSwitches;

        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_start_record(contextHandle, eRecordSetA, eRecordSetB));
    }
    else
    {
        // To start Module recording at start position (0,0).
        size_t JobID = 0;
        double StartPosition[2] = { 0.0, 0.0 };
            
        m_tmpSimulationFile = m_pWorkingDirectory->AddManagedTempFile("slm");

		auto sSimulationFileName = m_tmpSimulationFile->GetAbsoluteFileName();

        m_pDriverEnvironment->LogMessage("Starting layer planning; simulation module file: " + sSimulationFileName);
        m_pSDK->slsc_job_begin_module(contextHandle, &JobID, StartPosition, sSimulationFileName.c_str());
    }


    if (dMaxPowerInWatts < SCANLABSMC_MIN_MAXPOWERINWATTS || dMaxPowerInWatts > SCANLABSMC_MAX_MAXPOWERINWATTS)
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDMAXPOWERVALUE);
}

CSMCJobInstance::~CSMCJobInstance()
{
    // Safety net for jobs whose data was never read (exception in the plugin, context re-creation
    // after an error, simulation output enabled but LoadSimulationData not called). The helpers
    // report failures as warnings instead of throwing; only the logging itself can still throw.
    try {
        deleteWorkingFileQuietly(m_tmpSimulationFile, "simulation module file");
        resolveSimulationOutputFilePrefix();
        deleteSimulationOutputFilesQuietly();
    }
    catch (const std::exception& E) {
        m_pDriverEnvironment->LogWarning(std::string("could not clean up temporary files of SMC job: ") + E.what());
    }
}

void CSMCJobInstance::deleteWorkingFileQuietly(LibMCEnv::PWorkingFile& pFile, const std::string& sPurpose)
{
    if (pFile.get() == nullptr)
        return;

    std::string sFileName = pFile->GetAbsoluteFileName();

    if (pFile->FileExists()) {
        // DeleteFromDisk reports a failure (e.g. SMC still holding the handle) as false and does not throw.
        // The file stays managed, so the working directory cleanup removes it at the latest.
        if (pFile->DeleteFromDisk()) {
            m_pDriverEnvironment->LogMessage("Deleted " + sPurpose + ": " + sFileName);
        }
        else {
            m_pDriverEnvironment->LogWarning("Could not delete " + sPurpose + ", it will be removed with the working directory: " + sFileName);
        }
    }

    pFile = nullptr;
}

void CSMCJobInstance::resolveSimulationOutputFilePrefix()
{
    if (!m_sSimulationOutputFilePrefix.empty())
        return;
    if (m_bSendToHardware || !m_bSimulationFileOutputEnabled)
        return;

    auto contextHandle = m_pContextHandle->getHandle();

    std::vector<char> buffer;
    buffer.resize(16384);
    uint32_t nErrorCode = m_pSDK->slsc_ctrl_get_simulation_filename(contextHandle, m_JobID, buffer.data(), buffer.size());
    if (nErrorCode != 0) {
        m_pDriverEnvironment->LogWarning("SMC did not report a simulation output file name for job " + std::to_string(m_JobID) + " (error " + std::to_string(nErrorCode) + "), its simulation output files will stay in the working directory.");
        return;
    }
    buffer.at(buffer.size() - 1) = 0;

    std::string sSimulationFileName(buffer.data());
    if (sSimulationFileName.empty())
        return;

    // SMC rotates the output into <base>.csv, <base>.1.csv, ... and writes <base>.xml, so only the
    // base name without extension is kept.
    size_t nDotPosition = sSimulationFileName.rfind('.');
    if ((nDotPosition != std::string::npos) && (nDotPosition > 0))
        m_sSimulationOutputFilePrefix = sSimulationFileName.substr(0, nDotPosition);
    else
        m_sSimulationOutputFilePrefix = sSimulationFileName;
}

std::string CSMCJobInstance::getSimulationOutputFileName()
{
    auto contextHandle = m_pContextHandle->getHandle();

    std::vector<char> buffer;
    buffer.resize(16384);
    m_pSDK->checkError(contextHandle, m_pSDK->slsc_ctrl_get_simulation_filename(contextHandle, m_JobID, buffer.data(), buffer.size()));
    buffer.at(buffer.size() - 1) = 0;

    std::string sSimulationFileName(buffer.data());

    return m_sSimulationOutputDirectory + "/" + sSimulationFileName;
}

void CSMCJobInstance::deleteSimulationOutputFilesQuietly()
{
    if (m_sSimulationOutputFilePrefix.empty())
        return;

    namespace fs = std::filesystem;
    std::error_code ec;

    fs::path simulationDirectory = fs::u8path(m_sSimulationOutputDirectory);
    if (!fs::is_directory(simulationDirectory, ec)) {
        m_sSimulationOutputFilePrefix.clear();
        return;
    }

    // The prefix contains job ID and timestamp; the dot keeps Simulation_ID_1_TS_x. apart from Simulation_ID_10_TS_y.
    const std::string sMatch = m_sSimulationOutputFilePrefix + ".";
    uint32_t nDeletedCount = 0;

    for (const auto& entry : fs::directory_iterator(simulationDirectory, ec)) {
        if (!entry.is_regular_file(ec))
            continue;

        std::string sFileName = entry.path().filename().u8string();
        if (sFileName.compare(0, sMatch.size(), sMatch) != 0)
            continue;

        std::error_code removeError;
        if (fs::remove(entry.path(), removeError) && !removeError) {
            nDeletedCount++;
        }
        else {
            m_pDriverEnvironment->LogWarning("Could not delete SMC simulation output file " + sFileName + ": " + removeError.message());
        }
    }

    if (ec)
        m_pDriverEnvironment->LogWarning("Could not enumerate SMC simulation output directory " + m_sSimulationOutputDirectory + ": " + ec.message());

    m_pDriverEnvironment->LogMessage("Deleted " + std::to_string(nDeletedCount) + " SMC simulation output file(s) for " + m_sSimulationOutputFilePrefix);

    m_sSimulationOutputFilePrefix.clear();
}

LibMCDriver_ScanLabSMC_uint64 CSMCJobInstance::GetJobID()
{
    return m_JobID;
}

void CSMCJobInstance::Finalize()
{
    if (m_bIsFinalized)
        throw std::runtime_error("Job is already finalized!");
    
    auto contextHandle = m_pContextHandle->getHandle();

    // Set digital output to 0
    m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_write_digital_x(contextHandle, slsc_DigitalOutput::slsc_DigitalOutput_1, 0, 0));

	// Stop recording
    m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_stop_record(contextHandle));

    m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_end(contextHandle));
    m_bIsFinalized = true;
    clearHatchMarkEnd();
}

void CSMCJobInstance::jumpToHatchStart(slscHandle contextHandle, double dStartX, double dStartY)
{
    if (m_bHasHatchMarkEnd
        && (std::abs(dStartX - m_dHatchMarkEndX) <= SCANLABSMC_HATCHCHAIN_TOLERANCE_MM)
        && (std::abs(dStartY - m_dHatchMarkEndY) <= SCANLABSMC_HATCHCHAIN_TOLERANCE_MM))
        return;

    std::array<double, 3> startPosition;
    startPosition[0] = dStartX;
    startPosition[1] = dStartY;
    startPosition[2] = 0.0;
    m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_jump(contextHandle, startPosition.data()));
}

void CSMCJobInstance::setHatchMarkEnd(double dEndX, double dEndY)
{
    m_bHasHatchMarkEnd = true;
    m_dHatchMarkEndX = dEndX;
    m_dHatchMarkEndY = dEndY;
}

void CSMCJobInstance::clearHatchMarkEnd()
{
    m_bHasHatchMarkEnd = false;
    m_dHatchMarkEndX = 0.0;
    m_dHatchMarkEndY = 0.0;
}

bool CSMCJobInstance::IsFinalized()
{
    return m_bIsFinalized;
}

double CSMCJobInstance::convertPowerToFactor(double dPowerInWatts)
{
    double dPowerFactor = dPowerInWatts / m_dMaxPowerInWatts;
    if (!std::isfinite(dPowerFactor))
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_LASERPOWEROUTOFRANGE, "invalid laser power: " + std::to_string(dPowerInWatts) + " W");

    if ((m_LaserPowerPolicy == eLaserPowerPolicy::Strict) && ((dPowerFactor < -SCANLABSMC_LASERPOWERPOLICY_TOLERANCE) || (dPowerFactor > 1.0 + SCANLABSMC_LASERPOWERPOLICY_TOLERANCE)))
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_LASERPOWEROUTOFRANGE, "laser power of " + std::to_string(dPowerInWatts) + " W is outside of the range 0 W - " + std::to_string(m_dMaxPowerInWatts) + " W");

    if (dPowerFactor < 0.0)
        return 0.0;
    if (dPowerFactor > 1.0)
        return 1.0;
    return dPowerFactor;
}

void CSMCJobInstance::drawPolylineEx(slscHandle contextHandle, const uint64_t nPointsBufferSize, const LibMCDriver_ScanLabSMC::sPoint2D* pPointsBuffer, bool bIsClosed, double dPowerInWatts)
{

    if (nPointsBufferSize < 2)
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);
    if (pPointsBuffer == nullptr)
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);

    // A polyline always starts with a jump, and a hatch after it as well.
    clearHatchMarkEnd();

    // The laser power of a polyline is given in the same way as for hatches (drawHatchesEx): as
    // the ramp parameter of the active channel of the automatic laser control. SCANmotionControl
    // stores that parameter with every sampled position of the planned trajectory, and this is
    // where the consumers of the trajectory read the power from. slsc_job_write_analog_x, which
    // was used here before, only adds an output trigger for ANALOGOUT1 and leaves the ramp
    // parameter at the value of the preceding hatch, so contours were exposed with the hatch power.
    std::array<double, 1> paraPower;
    paraPower[0] = convertPowerToFactor(dPowerInWatts);

    auto& startPoint = pPointsBuffer[0];
    std::array<double, 3> startPosition;
    startPosition[0] = startPoint.m_X;
    startPosition[1] = startPoint.m_Y;
    startPosition[2] = 0.0;
    m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_jump(contextHandle, startPosition.data()));
    m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_para_enable(contextHandle, paraPower.data()));

    slsc_PolylineOptions polyLineOptions;
    if (bIsClosed) {
        polyLineOptions.Geometry = slsc_PolylineGeometry::slsc_Polyline_Closed;
    }
    else {
        polyLineOptions.Geometry = slsc_PolylineGeometry::slsc_Polyline_Open;
    }
    polyLineOptions.ProfileType = slsc_PolylineProfile::slsc_Maximize_Velocity;
    m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_begin_polyline(contextHandle, polyLineOptions));

    for (size_t nPointIndex = 1; nPointIndex < nPointsBufferSize; nPointIndex++) {
        auto& nextPoint = pPointsBuffer[nPointIndex];
        std::array<double, 3> nextPosition;
        nextPosition[0] = nextPoint.m_X;
        nextPosition[1] = nextPoint.m_Y;
		nextPosition[2] = 0.0;
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_para_line(contextHandle, nextPosition.data(), paraPower.data()));
    }

    m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_end_polyline(contextHandle));
}


void CSMCJobInstance::DrawPolyline(const LibMCDriver_ScanLabSMC_uint64 nPointsBufferSize, const LibMCDriver_ScanLabSMC::sPoint2D* pPointsBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dMinimalMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dCornerTolerance, const LibMCDriver_ScanLabSMC_double dZValue)
{
    if (m_bIsFinalized)
        throw std::runtime_error("Job is already finalized!");

    if (nPointsBufferSize >= 2) {

        auto contextHandle = m_pContextHandle->getHandle();

        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_jump_speed(contextHandle, dJumpSpeed));
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_mark_speed(contextHandle, dMarkSpeed));
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_min_mark_speed(contextHandle, dMinimalMarkSpeed));

        drawPolylineEx(contextHandle, nPointsBufferSize, pPointsBuffer, false, dPowerInWatts);


    }

}

void CSMCJobInstance::DrawLoop(const LibMCDriver_ScanLabSMC_uint64 nPointsBufferSize, const LibMCDriver_ScanLabSMC::sPoint2D* pPointsBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dMinimalMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dCornerTolerance, const LibMCDriver_ScanLabSMC_double dZValue)
{
    if (m_bIsFinalized)
        throw std::runtime_error("Job is already finalized!");

    if (nPointsBufferSize >= 2) {

        auto contextHandle = m_pContextHandle->getHandle();

        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_jump_speed(contextHandle, dJumpSpeed));
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_mark_speed(contextHandle, dMarkSpeed));
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_min_mark_speed(contextHandle, dMinimalMarkSpeed));
        
        drawPolylineEx(contextHandle, nPointsBufferSize, pPointsBuffer, true, dPowerInWatts);


    }

}


void CSMCJobInstance::DrawHatches(const LibMCDriver_ScanLabSMC_uint64 nHatchesBufferSize, const LibMCDriver_ScanLabSMC::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dZValue)
{    
    drawHatchesEx(nHatchesBufferSize, pHatchesBuffer, dMarkSpeed, dJumpSpeed, dPowerInWatts, dZValue);
}

void CSMCJobInstance::drawHatchesEx(const LibMCDriver_ScanLabSMC_uint64 nHatchesBufferSize, const LibMCDriver_ScanLabSMC::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dZValue)
{
    if (m_bIsFinalized)
        throw std::runtime_error("Job is already finalized!");

    //std::array<double, 1> paraPower;
    double dPowerFactor = convertPowerToFactor(dPowerInWatts);

    if (nHatchesBufferSize > 0) {
        if (pHatchesBuffer == nullptr)
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);

        auto contextHandle = m_pContextHandle->getHandle();

        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_jump_speed(contextHandle, dJumpSpeed));
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_mark_speed(contextHandle, dMarkSpeed));

        for (uint64_t nHatchIndex = 0; nHatchIndex < nHatchesBufferSize; nHatchIndex++) {
            auto& hatch = pHatchesBuffer[nHatchIndex];
            std::array<double, 3> point1;
            point1[0] = hatch.m_X1;
            point1[1] = hatch.m_Y1;
            point1[2] = 0.0;

            std::array<double, 3> point2;
            point2[0] = hatch.m_X2;
            point2[1] = hatch.m_Y2;
            point2[2] = 0.0;
                        
            std::array<double, 1> paraPower;
            paraPower[0] = dPowerFactor;

            jumpToHatchStart(contextHandle, point1[0], point1[1]);
            m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_para_enable(contextHandle, paraPower.data()));
            m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_para_line(contextHandle, point2.data(), paraPower.data()));
            setHatchMarkEnd(point2[0], point2[1]);
        }
    }

}

void CSMCJobInstance::drawHatchesExLinearPower(const LibMCDriver_ScanLabSMC_uint64 nHatchesBufferSize, const LibMCDriver_ScanLabSMC::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dZValue, std::vector<double>& PowerValuesInWatts1, std::vector<double>& PowerValuesInWatts2)
{
    if (m_bIsFinalized)
        throw std::runtime_error("Job is already finalized!");

    if (nHatchesBufferSize > 0) {
        if (pHatchesBuffer == nullptr)
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);

        if (PowerValuesInWatts1.size () != nHatchesBufferSize)
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_LINEARPOWERVALUESAREINCOMPLETE);
        if (PowerValuesInWatts2.size() != nHatchesBufferSize)
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_LINEARPOWERVALUESAREINCOMPLETE);

        auto contextHandle = m_pContextHandle->getHandle();

        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_jump_speed(contextHandle, dJumpSpeed));
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_mark_speed(contextHandle, dMarkSpeed));

        for (uint64_t nHatchIndex = 0; nHatchIndex < nHatchesBufferSize; nHatchIndex++) {
            auto& hatch = pHatchesBuffer[nHatchIndex];
            std::array<double, 3> point1;
            point1[0] = hatch.m_X1;
            point1[1] = hatch.m_Y1;
            point1[2] = 0.0;

            std::array<double, 3> point2;
            point2[0] = hatch.m_X2;
            point2[1] = hatch.m_Y2;
            point2[2] = 0.0;

            std::array<double, 1> paraPower1;
            paraPower1[0] = convertPowerToFactor(PowerValuesInWatts1.at (nHatchIndex));

            std::array<double, 1> paraPower2;
            paraPower2[0] = convertPowerToFactor(PowerValuesInWatts2.at(nHatchIndex));


            jumpToHatchStart(contextHandle, point1[0], point1[1]);
            m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_para_enable(contextHandle, paraPower1.data()));
            m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_para_line(contextHandle, point2.data(), paraPower2.data()));
            setHatchMarkEnd(point2[0], point2[1]);

        }
    }

}

void CSMCJobInstance::drawHatchesExNonLinearPower(const LibMCDriver_ScanLabSMC_uint64 nHatchesBufferSize, const LibMCDriver_ScanLabSMC::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLabSMC_double dMarkSpeed, const LibMCDriver_ScanLabSMC_double dJumpSpeed, const LibMCDriver_ScanLabSMC_double dPowerInWatts, const LibMCDriver_ScanLabSMC_double dZValue, std::vector<double>& PowerValues1, std::vector<double>& PowerValues2, std::vector<uint32_t> SubInterpolationCounts, std::vector<LibMCEnv::sHatch2DSubInterpolationData> SubInterpolationData)
{
    if (m_bIsFinalized)
        throw std::runtime_error("Job is already finalized!");

    if (nHatchesBufferSize > 0) {
        if (pHatchesBuffer == nullptr)
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);

        if (PowerValues1.size() != nHatchesBufferSize)
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_LINEARPOWERVALUESAREINCOMPLETE);
        if (PowerValues2.size() != nHatchesBufferSize)
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_LINEARPOWERVALUESAREINCOMPLETE);
        if (SubInterpolationCounts.size() != nHatchesBufferSize)
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_NONLINEARPOWERVALUESAREINCOMPLETE);

        auto contextHandle = m_pContextHandle->getHandle();

        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_jump_speed(contextHandle, dJumpSpeed));
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_set_mark_speed(contextHandle, dMarkSpeed));

        uint32_t nTotalInterpolationIndex = 0;

        for (uint64_t nHatchIndex = 0; nHatchIndex < nHatchesBufferSize; nHatchIndex++) {
            auto& hatch = pHatchesBuffer[nHatchIndex];
            std::array<double, 3> point1;
            point1[0] = hatch.m_X1;
            point1[1] = hatch.m_Y1;
            point1[2] = 0.0;

            std::array<double, 3> point2;
            point2[0] = hatch.m_X2;
            point2[1] = hatch.m_Y2;
            point2[2] = 0.0;

            double dX = point2[0] - point1[0];
            double dY = point2[1] - point1[1];
            double dLen = sqrt(dX * dX + dY * dY);

            double dLastSection = 0.0;

            std::array<double, 1> paraPower1;
            paraPower1[0] = convertPowerToFactor(PowerValues1.at(nHatchIndex));

            uint32_t nSubinterpolationCount = SubInterpolationCounts.at(nHatchIndex);

            std::vector<slsc_ParaSection> paraSections (nSubinterpolationCount + 1);
            for (uint32_t nSubinterpolationIndex = 0; nSubinterpolationIndex < nSubinterpolationCount; nSubinterpolationIndex++) {

                auto & interpolationData = SubInterpolationData.at (nTotalInterpolationIndex);

                double dCurrentSection = interpolationData.m_Parameter * dLen;
                double dSectionDelta = dCurrentSection - dLastSection;

                if (dSectionDelta < 0.0)
                    throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INTERPOLATIONDATAISNOTINCREASING, "interpolation data is not increasing: " + std::to_string (dLastSection) + " MUST be smaller than " + std::to_string (dCurrentSection));

                auto& section = paraSections.at(nSubinterpolationIndex);
                section.m_dS = dSectionDelta;
                section.m_dParaTargetFactor = convertPowerToFactor(interpolationData.m_Value);

                dLastSection = dCurrentSection;
                nTotalInterpolationIndex++;
            }

            double dSectionDelta = dLen - dLastSection;
            auto& section = paraSections.at(nSubinterpolationCount);
            section.m_dS = dSectionDelta;
            section.m_dParaTargetFactor = convertPowerToFactor(PowerValues2.at(nHatchIndex));

            //paraSections.push_back({  });

            slsc_MultiParaTarget multiTarget;
            multiTarget.m_nNumTargets = nSubinterpolationCount + 1;
            multiTarget.m_pTargets = paraSections.data();


            jumpToHatchStart(contextHandle, point1[0], point1[1]);
            m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_para_enable(contextHandle, paraPower1.data()));
            m_pSDK->checkError(contextHandle, m_pSDK->slsc_job_multi_para_line(contextHandle, point2.data(), &multiTarget));
            setHatchMarkEnd(point2[0], point2[1]);

        }
    }

}


bool CSMCJobInstance::IsReady()
{
    return true;
}

void CSMCJobInstance::Execute(const bool bBlocking)
{
    auto contextHandle = m_pContextHandle->getHandle();

    m_pDriverEnvironment->LogMessage("Waiting for execution readiness");

    slsc_ExecState execState1 = slsc_ExecState::slsc_ExecState_NotInitOrError;
    while (execState1 != slsc_ExecState::slsc_ExecState_ReadyForExecution) {
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_ctrl_get_exec_state(contextHandle, &execState1));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } 

    m_pDriverEnvironment->LogMessage("Starting execution");

    m_pSDK->checkError(contextHandle, m_pSDK->slsc_ctrl_start_execution(contextHandle));

    m_pDriverEnvironment->LogMessage("Waiting for execution to finish");

    slsc_ExecState execState2 = slsc_ExecState::slsc_ExecState_Executing;
    while (execState2 == slsc_ExecState::slsc_ExecState_Executing) {
        m_pSDK->checkError(contextHandle, m_pSDK->slsc_ctrl_get_exec_state(contextHandle, &execState2));
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    } 

    m_pDriverEnvironment->LogMessage("Execution finished");

    // SMC has closed its simulation output files now; remember their name so that the destructor
    // can delete them even if nobody calls LoadSimulationData.
    resolveSimulationOutputFilePrefix();
}

bool CSMCJobInstance::IsExecuting()
{	
	return false;
}

void CSMCJobInstance::WaitForExecution(const LibMCDriver_ScanLabSMC_uint32 nTimeOutInMilliseconds)
{    

}

void CSMCJobInstance::StopExecution()
{
    m_pSDK->checkError(m_pSDK->slsc_ctrl_stop(m_pContextHandle->getHandle()), LIBMCDRIVER_SCANLABSMC_ERROR_COULDNOTSTOPJOBEXECUTION);
}


double CSMCJobInstance::GetJobCharacteristic(const LibMCDriver_ScanLabSMC::eJobCharacteristic eValueType)
{
    double dResult = 0.0;

    slsc_JobCharacteristic eKey;

    switch (eValueType) {
        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_ScanAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_ScanAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_ScanAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_ScanAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_ScanAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_ScanAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XVel_ScanAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XVel_ScanAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YVel_ScanAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YVel_ScanAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZVel_ScanAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZVel_ScanAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XVel_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XVel_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YVel_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YVel_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZVel_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZVel_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XAcc_ScanAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XAcc_ScanAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YAcc_ScanAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YAcc_ScanAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZAcc_ScanAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZAcc_ScanAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XAcc_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XAcc_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YAcc_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YAcc_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZAcc_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZAcc_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XJerk_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XJerk_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YJerk_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YJerk_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZJerk_StageAxis:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZJerk_StageAxis;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_ScanAxis_LaserOn:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_ScanAxis_LaserOn;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_ScanAxis_LaserOn:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_ScanAxis_LaserOn;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_ScanAxis_LaserOn:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_ScanAxis_LaserOn;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_StageAxis_LaserOn:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_StageAxis_LaserOn;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_StageAxis_LaserOn:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_StageAxis_LaserOn;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_StageAxis_LaserOn:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_StageAxis_LaserOn;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_ScanAxis_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_ScanAxis_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_ScanAxis_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_ScanAxis_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_ScanAxis_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_ScanAxis_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_ScanAxis_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_ScanAxis_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_ScanAxis_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_ScanAxis_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_ScanAxis_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_ScanAxis_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_ScanAxis_LaserOn_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_ScanAxis_LaserOn_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_ScanAxis_LaserOn_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_ScanAxis_LaserOn_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_ScanAxis_LaserOn_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_ScanAxis_LaserOn_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_ScanAxis_LaserOn_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_ScanAxis_LaserOn_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_ScanAxis_LaserOn_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_ScanAxis_LaserOn_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_ScanAxis_LaserOn_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_ScanAxis_LaserOn_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_StageAxis_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_StageAxis_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_StageAxis_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_StageAxis_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_StageAxis_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_StageAxis_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_StageAxis_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_StageAxis_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_StageAxis_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_StageAxis_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_StageAxis_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_StageAxis_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_StageAxis_LaserOn_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_StageAxis_LaserOn_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_StageAxis_LaserOn_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_StageAxis_LaserOn_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_StageAxis_LaserOn_Max:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_StageAxis_LaserOn_Max;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_XPos_StageAxis_LaserOn_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_XPos_StageAxis_LaserOn_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_YPos_StageAxis_LaserOn_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_YPos_StageAxis_LaserOn_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::Cart_ZPos_StageAxis_LaserOn_Min:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_Cart_ZPos_StageAxis_LaserOn_Min;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::InsertedSkywritings:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_InsertedSkywritings;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::MotionMicroSteps:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_MotionMicroSteps;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::MinimalMarkSpeed:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_MinimalMarkSpeed;
            break;

        case LibMCDriver_ScanLabSMC::eJobCharacteristic::MaximalMarkSpeed:
            eKey = slsc_JobCharacteristic::slsc_JobCharacteristic_MaximalMarkSpeed;
            break;

        default: 
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDJOBCHARACTERISTIC, "Invalid job characteristic: " + std::to_string ((int64_t)eValueType));

    }
    
    m_pSDK->slsc_ctrl_get_job_characteristic (m_pContextHandle->getHandle (), m_JobID, eKey, &dResult);

    return dResult;
}

double CSMCJobInstance::GetJobDuration()
{
    if (!m_bHasJobDuration)
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_JOBDURATIONHASNOTBEENPARSED);

    return m_dJobDuration;

}

void CSMCJobInstance::ExecuteLaserInitSequence()
{
    auto contextHandle = m_pContextHandle->getHandle();

    m_pSDK->checkError(contextHandle, m_pSDK->slsc_ctrl_exec_init_laser_sequence(contextHandle));
}

void CSMCJobInstance::ExecuteLaserShutdownSequence()
{
    auto contextHandle = m_pContextHandle->getHandle();

    m_pSDK->checkError(contextHandle, m_pSDK->slsc_ctrl_exec_shutdown_laser_sequence(contextHandle));
}

void CSMCJobInstance::ReadSimulationFile(LibMCEnv::PDataTable pDataTable)
{
    // In simulation mode the data comes from the SMC simulation output files, which the
    // configuration may have switched off. The hardware log record does not depend on them.
    if (!m_bSendToHardware && !m_bSimulationFileOutputEnabled)
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_SIMULATIONFILEOUTPUTDISABLED);

    slsc_VersionInfo version = m_pSDK->slsc_cfg_get_scanmotioncontrol_version();

    if (version.m_nMajor == 0) {
        if (version.m_nMinor == 8 || version.m_nMinor == 9) {
            ReadSimulationFile_SMC_v0_8(pDataTable);
        }
        else {
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_SIMULATIONDATALOADINGISNOTSUPPORTED);
        }
    }
    else if (version.m_nMajor == 1) {
        if (version.m_nMinor == 0 || version.m_nMinor == 1)
        {
            if (m_bSendToHardware)
                ReadLogRecordFile(pDataTable);
            else
                ReadSimulationFile_SMC_v1_0(pDataTable);
        }
        else {
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_SIMULATIONDATALOADINGISNOTSUPPORTED);
        }
    }
}

void CSMCJobInstance::ReadSimulationFile_SMC_v0_8(LibMCEnv::PDataTable pDataTable)
{
    if (pDataTable.get() == nullptr)
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);

    resolveSimulationOutputFilePrefix();
    std::string sSimulationFileName = getSimulationOutputFileName();

    pDataTable->AddColumn("timestamp", "Timestamp", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("x", "X", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("y", "Y", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("laseron", "LaserOn", LibMCEnv::eDataTableColumnType::Int32Column);
    pDataTable->AddColumn("active1", "Active Channel 1", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("active2", "Active Channel 2", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("cmdindex", "Command Index", LibMCEnv::eDataTableColumnType::Int32Column);

    {
        // Scoped so that the parser has released the file before it is deleted below.
        CSMCSimulationParser parser(sSimulationFileName);

        std::vector<double> timestampValues;
        parser.readTimestampValues(timestampValues);
        pDataTable->SetDoubleColumnValues("timestamp", timestampValues);
        timestampValues.resize(0);

        std::vector<double> xValues;
        parser.readXValues(xValues);
        pDataTable->SetDoubleColumnValues("x", xValues);
        xValues.resize(0);

        std::vector<double> yValues;
        parser.readYValues(yValues);
        pDataTable->SetDoubleColumnValues("y", yValues);
        yValues.resize(0);

        m_dJobDuration = (double)parser.getCount() / (double)SCANLABSMC_MICROSTEPSPERSECOND;
        m_bHasJobDuration = true;
    }

    // The table holds everything; the simulation output is not needed any more.
    deleteSimulationOutputFilesQuietly();
}

void CSMCJobInstance::ReadSimulationFile_SMC_v1_0(LibMCEnv::PDataTable pDataTable)
{
    if (pDataTable.get() == nullptr)
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);

    resolveSimulationOutputFilePrefix();
    std::string sSimulationFileName = getSimulationOutputFileName();

    std::vector<double>     scanheadX;            // DisplacedX_Galvo_1
    std::vector<double>     scanheadY;            // DisplacedY_Galvo_1
    std::vector<uint32_t>   laserSignal;        // LaserSignal
    std::vector<uint32_t>   laserToggle;        // LaserToggle
    std::vector<double>     activeChannel0;     // ActiveChannel0
    std::vector<double>     activeChannel1;     // ActiveChannel1
    std::vector<int>        cmdCount;           // CommandCount
    std::vector<int>        triggerSignal;      // TriggerSignal
    std::vector<int>        dummy;               //
    std::vector<double>     timestampValues;    //

    std::vector<CSMCCSVParser::FieldBinding> bindings = {
        {{CSMCCSVParser::FieldParserType::Double, CSMCCSVParser::FieldProcessingStep::Extend | CSMCCSVParser::FieldProcessingStep::Interpolate }, &scanheadX},
        {{CSMCCSVParser::FieldParserType::Double, CSMCCSVParser::FieldProcessingStep::Extend | CSMCCSVParser::FieldProcessingStep::Interpolate }, &scanheadY},
        {{CSMCCSVParser::FieldParserType::LaserSignal,CSMCCSVParser::FieldProcessingStep::Nop}, &laserSignal},
        {{CSMCCSVParser::FieldParserType::UInt32,CSMCCSVParser::FieldProcessingStep::Nop}, &laserToggle},
        //{{CSMCCSVParser::FieldParserType::None,CSMCCSVParser::FieldProcessingStep::Nop}, nullptr},
        //{{CSMCCSVParser::FieldParserType::None,CSMCCSVParser::FieldProcessingStep::Nop}, nullptr},
        {{CSMCCSVParser::FieldParserType::Double,CSMCCSVParser::FieldProcessingStep::Nop}, &activeChannel0},
        {{CSMCCSVParser::FieldParserType::Double,CSMCCSVParser::FieldProcessingStep::Nop}, &activeChannel1},
        {{CSMCCSVParser::FieldParserType::Int,CSMCCSVParser::FieldProcessingStep::Nop}, &cmdCount},
        {{CSMCCSVParser::FieldParserType::None,CSMCCSVParser::FieldProcessingStep::Nop}, nullptr},
        {{CSMCCSVParser::FieldParserType::None,CSMCCSVParser::FieldProcessingStep::Nop}, nullptr},
        {{CSMCCSVParser::FieldParserType::Timestamp,CSMCCSVParser::FieldProcessingStep::Nop}, &timestampValues}
    };

    {
        // Scoped so that the parser has released the file before it is deleted at the end.
        CSMCCSVParser parser(sSimulationFileName, ';');
        parser.Parse(bindings);
    }

    pDataTable->AddColumn("timestamp", "Timestamp", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("x", "X", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("y", "Y", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("laseron", "LaserOn", LibMCEnv::eDataTableColumnType::Uint32Column);
    pDataTable->AddColumn("power", "Laser Power", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("active1", "Active Channel 1", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("cmdindex", "Command Index", LibMCEnv::eDataTableColumnType::Int32Column);

    m_dJobDuration = (double)timestampValues.size() / (double)SCANLABSMC_MICROSTEPSPERSECOND;
    m_bHasJobDuration = true;

    pDataTable->SetDoubleColumnValues("timestamp", timestampValues);
    timestampValues.resize(0);

    pDataTable->SetDoubleColumnValues("x", scanheadX);
    scanheadX.resize(0);

    pDataTable->SetDoubleColumnValues("y", scanheadY);
    scanheadY.resize(0);

    pDataTable->SetUint32ColumnValues("laseron", laserSignal);
    laserSignal.resize(0);

    pDataTable->SetDoubleColumnValues("power", activeChannel0);
    activeChannel0.resize(0);

    pDataTable->SetDoubleColumnValues("active1", activeChannel1);
    activeChannel1.resize(0);

    // The table holds everything; the simulation output is not needed any more.
    deleteSimulationOutputFilesQuietly();
}

void CSMCJobInstance::ReadLogRecordFile(LibMCEnv::PDataTable pDataTable)
{
    if (pDataTable.get() == nullptr)
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);

    auto contextHandle = m_pContextHandle->getHandle();

    auto pLogRecordFile = m_pWorkingDirectory->AddManagedTempFile("csv");

    // The log record is only an intermediate: once parsed into the table it is deleted, on the
    // normal path as well as when the parser or the table throws.
    struct CLogRecordFileGuard {
        CSMCJobInstance* m_pJob;
        LibMCEnv::PWorkingFile& m_pFile;
        ~CLogRecordFileGuard()
        {
            m_pJob->deleteWorkingFileQuietly(m_pFile, "RTC log record file");
        }
    } logRecordFileGuard{ this, pLogRecordFile };

    auto sLogRecordAbsoluteFileName = pLogRecordFile->GetAbsoluteFileName();

    //auto eTransformationStep = slsc_TransformationStep::slsc_TransformationStep_Rtc; // needs scaling and rotation
    auto eTransformationStep = slsc_TransformationStep::slsc_TransformationStep_Corrected;

    m_pSDK->slsc_ctrl_log_record(m_pContextHandle->getHandle(), sLogRecordAbsoluteFileName.c_str(), eTransformationStep);

    //-----------------------------------

    std::vector<double> timestampValues;
    std::vector<double> scanheadX;
    std::vector<double> scanheadY;
    std::vector<uint32_t> laserSignal;

    std::vector<CSMCCSVParser::FieldBinding> bindings = {
        {{CSMCCSVParser::FieldParserType::Double, CSMCCSVParser::FieldProcessingStep::Extend | CSMCCSVParser::FieldProcessingStep::Interpolate }, &scanheadX},
        {{CSMCCSVParser::FieldParserType::Double, CSMCCSVParser::FieldProcessingStep::Extend | CSMCCSVParser::FieldProcessingStep::Interpolate }, &scanheadY},
        {{CSMCCSVParser::FieldParserType::LaserSignal,CSMCCSVParser::FieldProcessingStep::Nop}, &laserSignal},
        {{CSMCCSVParser::FieldParserType::Timestamp,CSMCCSVParser::FieldProcessingStep::Nop}, &timestampValues}
    };

    {
        // Scoped so that the parser has released the file before the guard deletes it.
        CSMCCSVParser parser(sLogRecordAbsoluteFileName, ';');
        parser.Parse(bindings);
    }

    pDataTable->AddColumn("timestamp", "Timestamp", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("x", "X", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("y", "Y", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("laseron", "LaserOn", LibMCEnv::eDataTableColumnType::Uint32Column);
    pDataTable->AddColumn("active1", "Active Channel 1", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("active2", "Active Channel 2", LibMCEnv::eDataTableColumnType::DoubleColumn);
    pDataTable->AddColumn("cmdindex", "Command Index", LibMCEnv::eDataTableColumnType::Int32Column);

    m_dJobDuration = (double)timestampValues.size() / (double)SCANLABSMC_MICROSTEPSPERSECOND;
    m_bHasJobDuration = true;

    pDataTable->SetDoubleColumnValues("timestamp", timestampValues);
    timestampValues.resize(0);

    pDataTable->SetDoubleColumnValues("x", scanheadX);
    scanheadX.resize(0);

    pDataTable->SetDoubleColumnValues("y", scanheadY);
    scanheadY.resize(0);

    pDataTable->SetUint32ColumnValues("laseron", laserSignal);
    laserSignal.resize(0);
}

void CSMCJobInstance::AddLayerToList(LibMCEnv::PToolpathLayer pLayer)
{
    if (pLayer.get() == nullptr)
        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);

    double dUnits = pLayer->GetUnits();
    double dZValue = 0.0;

    uint32_t nSegmentCount = pLayer->GetSegmentCount();
    for (uint32_t nSegmentIndex = 0; nSegmentIndex < nSegmentCount; nSegmentIndex++) {

        LibMCEnv::eToolpathSegmentType eSegmentType;
        uint32_t nPointCount;
        pLayer->GetSegmentInfo(nSegmentIndex, eSegmentType, nPointCount);

        bool bDrawSegment = true;
        if (bDrawSegment && (nPointCount >= 2)) {

            double dJumpSpeedInMMPerSecond = pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::JumpSpeed);
            double dMarkSpeedInMMPerSecond = pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::Speed);
            double dPowerInWatts = pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower);
            //int64_t nLaserIndexToDraw = pLayer->GetSegmentProfileIntegerValueDef(nSegmentIndex, "", "laserindex", 0);

            double dMinimalMarkSpeed = pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "http://schemas.scanlab.com/smc/2024/10", "minimummarkspeed", dMarkSpeedInMMPerSecond);
            double dCornerTolerance = pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "http://schemas.scanlab.com/smc/2024/10", "cornertolerance", 0.0);


            switch (eSegmentType) {
                case LibMCEnv::eToolpathSegmentType::Polyline:
                {

                    std::vector<LibMCEnv::sPosition2D> PointData;
                    pLayer->GetSegmentPolylineData(nSegmentIndex, PointData);

                    std::vector<LibMCDriver_ScanLabSMC::sPoint2D> ContourPoints;
                    ContourPoints.resize(nPointCount);

                    for (uint32_t nPointIndex = 0; nPointIndex < nPointCount; nPointIndex++) {
                        auto pContourPoint = &ContourPoints.at(nPointIndex);
                        pContourPoint->m_X = (float)(((double)PointData.at(nPointIndex).m_Coordinates[0]) * dUnits);
                        pContourPoint->m_Y = (float)(((double)PointData.at(nPointIndex).m_Coordinates[1]) * dUnits);
                    } 

                    if (ContourPoints.size() > 0) {
                        this->DrawPolyline(ContourPoints.size(), ContourPoints.data(), dMarkSpeedInMMPerSecond, dMinimalMarkSpeed, dJumpSpeedInMMPerSecond, dPowerInWatts, dCornerTolerance, dZValue);
                    }

                    break;
                }

                case LibMCEnv::eToolpathSegmentType::Hatch:
                {
                    if (nPointCount % 2 == 1)
                        throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPOINTCOUNT);

                    std::vector<LibMCEnv::sHatch2D> HatchData;
                    pLayer->GetSegmentHatchData(nSegmentIndex, HatchData);

                    size_t nHatchCount = HatchData.size();

                    std::vector<LibMCDriver_ScanLabSMC::sHatch2D> SMCHatches;
                    SMCHatches.resize(nHatchCount);

                    for (uint64_t nHatchIndex = 0; nHatchIndex < nHatchCount; nHatchIndex++) {
                        auto& srcHatch = HatchData.at(nHatchIndex);
                        auto& targetHatch = SMCHatches.at(nHatchIndex);
                        targetHatch.m_X1 = (float)((double)srcHatch.m_X1 * dUnits);
                        targetHatch.m_Y1 = (float)((double)srcHatch.m_Y1 * dUnits);
                        targetHatch.m_X2 = (float)((double)srcHatch.m_X2 * dUnits);
                        targetHatch.m_Y2 = (float)((double)srcHatch.m_Y2 * dUnits);
                    }

                    std::vector<double> DataBuffer1;
                    std::vector<double> DataBuffer2;

                    std::vector<uint32_t> SubinterpolationCounts;
                    std::vector<LibMCEnv::sHatch2DSubInterpolationData> SubinterpolationData;
                    LibMCEnv::eToolpathProfileModificationType modificationType = pLayer->GetSegmentProfileTypedModificationType(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower);

                    if ((modificationType == LibMCEnv::eToolpathProfileModificationType::LinearModification) 
                        || (modificationType == LibMCEnv::eToolpathProfileModificationType::LinearModification)
                        || (modificationType == LibMCEnv::eToolpathProfileModificationType::NonlinearModification)) {

                        pLayer->EvaluateTypedHatchProfileModifier(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower, DataBuffer1, DataBuffer2);

                    }

                    if (modificationType == LibMCEnv::eToolpathProfileModificationType::NonlinearModification) {
                        pLayer->EvaluateTypedHatchProfileInterpolation(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower, SubinterpolationCounts, SubinterpolationData);
                    }


                    if (SMCHatches.size() > 0) {

                        switch (modificationType) {
                            case LibMCEnv::eToolpathProfileModificationType::NoModification:
                            case LibMCEnv::eToolpathProfileModificationType::ConstantModification:
                                this->drawHatchesEx(SMCHatches.size(), SMCHatches.data(), dMarkSpeedInMMPerSecond, dJumpSpeedInMMPerSecond, dPowerInWatts, dZValue);
                                break;
                            case LibMCEnv::eToolpathProfileModificationType::LinearModification:
                                this->drawHatchesExLinearPower(SMCHatches.size(), SMCHatches.data(), dMarkSpeedInMMPerSecond, dJumpSpeedInMMPerSecond, dPowerInWatts, dZValue, DataBuffer1, DataBuffer2);
                                break;
                            case LibMCEnv::eToolpathProfileModificationType::NonlinearModification:
                                this->drawHatchesExNonLinearPower(SMCHatches.size(), SMCHatches.data(), dMarkSpeedInMMPerSecond, dJumpSpeedInMMPerSecond, dPowerInWatts, dZValue, DataBuffer1, DataBuffer2, SubinterpolationCounts, SubinterpolationData);
                                break;
                        }
                        
                    }

                    break;
                }

                
            }

        }

    }

}

void CSMCJobInstance::LoadRawSimulationData(LibMCDriver_ScanLabSMC_uint64 nDataBufferSize, LibMCDriver_ScanLabSMC_uint64* pDataNeededCount, LibMCDriver_ScanLabSMC_uint8* pDataBuffer)
{   
    if(pDataNeededCount == nullptr)
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_INVALIDPARAM);

    if (m_tmpSimulationFile.get() == nullptr)
		throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_SIMULATIONWORKINGFILEISNOTINITIALIZED);

    size_t nDataSize = m_tmpSimulationFile->GetSize();
    *pDataNeededCount = nDataSize;

    if (pDataBuffer)
    {
        if (nDataBufferSize < nDataSize)
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_BUFFERTOOSMALL);

        std::vector<LibMCEnv_uint8> tmpFileContentBuffer;
        m_tmpSimulationFile->ReadContent(tmpFileContentBuffer);

        if (nDataSize != tmpFileContentBuffer.size ())
            throw ELibMCDriver_ScanLabSMCInterfaceException(LIBMCDRIVER_SCANLABSMC_ERROR_SIMULATIONWORKINGFILESIZEMISMATCH);

        if (tmpFileContentBuffer.size () > 0)
            memcpy(pDataBuffer, tmpFileContentBuffer.data(), tmpFileContentBuffer.size());

        // The caller owns the content now. The module file can be several GB per layer, so it is
        // deleted right here instead of with the working directory. A second read is not possible.
        deleteWorkingFileQuietly(m_tmpSimulationFile, "simulation module file");
    }
}