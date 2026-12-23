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

#include "libmcdriver_scanlab_rtc4sdk.hpp"
#include "libmcdriver_scanlab_interfaceexception.hpp"

#ifdef _WIN32
#include <windows.h>
#endif // _WIN32

#include <vector>
#include <string>

using namespace LibMCDriver_ScanLab::Impl;

#define SCANLAB_RTC4_MAXDLLNAMELENGTH 1024 * 1024

#ifdef _WIN32
static void* _loadRTC4Address(HMODULE hLibrary, const char* pSymbolName, bool bMandatory = true)
{
	void* pFuncPtr = (void*)GetProcAddress(hLibrary, pSymbolName);
	if (bMandatory) {
		if (pFuncPtr == nullptr)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTFINDLIBRARYEXPORT, "could not find RTC4 library export: " + std::string(pSymbolName));
	}

	return pFuncPtr;
}
#endif // _WIN32


CScanLabRTC4SDK::CScanLabRTC4SDK(const std::string& sDLLNameUTF8)
	: m_LibraryHandle(nullptr)
{
	resetFunctionPtrs();

#ifdef _WIN32

	if (sDLLNameUTF8.length() > SCANLAB_RTC4_MAXDLLNAMELENGTH)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	// Convert filename to UTF16-string
	int nLength = (int)sDLLNameUTF8.length();
	int nBufferSize = nLength * 2 + 2;
	std::vector<wchar_t> wsLibraryFileName(nBufferSize);
	int nResult = MultiByteToWideChar(CP_UTF8, 0, sDLLNameUTF8.c_str(), nLength, &wsLibraryFileName[0], nBufferSize);
	if (nResult == 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTLOADLIBRARY);

	HMODULE hLibrary = LoadLibraryW(wsLibraryFileName.data());
	if (hLibrary == 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTLOADLIBRARY, "could not load RTC4 library: " + sDLLNameUTF8);

	try {
		this->ptr_rtc4_count_cards = (PScanLabRTC4Ptr_rtc4_count_cards)_loadRTC4Address(hLibrary, "rtc4_count_cards");
		this->ptr_get_dll_version = (PScanLabRTC4Ptr_get_dll_version)_loadRTC4Address(hLibrary, "get_dll_version");
		this->ptr_n_get_serial_number_32 = (PScanLabRTC4Ptr_n_get_serial_number_32)_loadRTC4Address(hLibrary, "n_get_serial_number_32");
		this->ptr_n_get_hex_version = (PScanLabRTC4Ptr_n_get_hex_version)_loadRTC4Address(hLibrary, "n_get_hex_version");
		this->ptr_n_get_rtc_version = (PScanLabRTC4Ptr_n_get_rtc_version)_loadRTC4Address(hLibrary, "n_get_rtc_version");
		this->ptr_n_load_program_file = (PScanLabRTC4Ptr_n_load_program_file)_loadRTC4Address(hLibrary, "n_load_program_file");
		this->ptr_n_load_correction_file = (PScanLabRTC4Ptr_n_load_correction_file)_loadRTC4Address(hLibrary, "n_load_correction_file");
		this->ptr_n_select_cor_table = (PScanLabRTC4Ptr_n_select_cor_table)_loadRTC4Address(hLibrary, "n_select_cor_table");
		this->ptr_n_set_laser_mode = (PScanLabRTC4Ptr_n_set_laser_mode)_loadRTC4Address(hLibrary, "n_set_laser_mode");
		this->ptr_n_set_delay_mode = (PScanLabRTC4Ptr_n_set_delay_mode)_loadRTC4Address(hLibrary, "n_set_delay_mode", false);
		this->ptr_n_set_firstpulse_killer = (PScanLabRTC4Ptr_n_set_firstpulse_killer)_loadRTC4Address(hLibrary, "n_set_firstpulse_killer", false);
		this->ptr_n_set_standby = (PScanLabRTC4Ptr_n_set_standby)_loadRTC4Address(hLibrary, "n_set_standby", false);
		this->ptr_n_set_list_mode = (PScanLabRTC4Ptr_n_set_list_mode)_loadRTC4Address(hLibrary, "n_set_list_mode");
		this->ptr_n_enable_laser = (PScanLabRTC4Ptr_n_enable_laser)_loadRTC4Address(hLibrary, "n_enable_laser");
		this->ptr_n_disable_laser = (PScanLabRTC4Ptr_n_disable_laser)_loadRTC4Address(hLibrary, "n_disable_laser");

		this->ptr_n_jump_abs = (PScanLabRTC4Ptr_n_jump_abs)_loadRTC4Address(hLibrary, "n_jump_abs");
		this->ptr_n_mark_abs = (PScanLabRTC4Ptr_n_mark_abs)_loadRTC4Address(hLibrary, "n_mark_abs");
		this->ptr_n_jump_abs_3d = (PScanLabRTC4Ptr_n_jump_abs_3d)_loadRTC4Address(hLibrary, "n_jump_abs_3d", false);
		this->ptr_n_mark_abs_3d = (PScanLabRTC4Ptr_n_mark_abs_3d)_loadRTC4Address(hLibrary, "n_mark_abs_3d", false);
		this->ptr_n_set_jump_speed = (PScanLabRTC4Ptr_n_set_jump_speed)_loadRTC4Address(hLibrary, "n_set_jump_speed");
		this->ptr_n_set_mark_speed = (PScanLabRTC4Ptr_n_set_mark_speed)_loadRTC4Address(hLibrary, "n_set_mark_speed");
		this->ptr_n_set_laser_delays = (PScanLabRTC4Ptr_n_set_laser_delays)_loadRTC4Address(hLibrary, "n_set_laser_delays");
		this->ptr_n_set_scanner_delays = (PScanLabRTC4Ptr_n_set_scanner_delays)_loadRTC4Address(hLibrary, "n_set_scanner_delays");
		this->ptr_n_set_laser_timing = (PScanLabRTC4Ptr_n_set_laser_timing)_loadRTC4Address(hLibrary, "n_set_laser_timing");
		this->ptr_n_write_da_1_list = (PScanLabRTC4Ptr_n_write_da_x_list)_loadRTC4Address(hLibrary, "n_write_da_1_list");
		this->ptr_n_write_da_2_list = (PScanLabRTC4Ptr_n_write_da_x_list)_loadRTC4Address(hLibrary, "n_write_da_2_list");
		this->ptr_n_write_8bit_port_list = (PScanLabRTC4Ptr_n_write_port_list)_loadRTC4Address(hLibrary, "n_write_8bit_port_list");
		this->ptr_n_write_io_port_list = (PScanLabRTC4Ptr_n_write_port_list)_loadRTC4Address(hLibrary, "n_write_io_port_list");
		this->ptr_n_long_delay = (PScanLabRTC4Ptr_n_long_delay)_loadRTC4Address(hLibrary, "n_long_delay");
		this->ptr_n_set_end_of_list = (PScanLabRTC4Ptr_n_set_end_of_list)_loadRTC4Address(hLibrary, "n_set_end_of_list");
		this->ptr_n_set_trigger = (PScanLabRTC4Ptr_n_set_trigger)_loadRTC4Address(hLibrary, "n_set_trigger", false);

		this->ptr_n_get_list_space = (PScanLabRTC4Ptr_n_get_list_space)_loadRTC4Address(hLibrary, "n_get_list_space");
		this->ptr_n_get_status = (PScanLabRTC4Ptr_n_get_status)_loadRTC4Address(hLibrary, "n_get_status");
		this->ptr_n_stop_execution = (PScanLabRTC4Ptr_n_stop_execution)_loadRTC4Address(hLibrary, "n_stop_execution");
		this->ptr_n_get_startstop_info = (PScanLabRTC4Ptr_n_get_startstop_info)_loadRTC4Address(hLibrary, "n_get_startstop_info", false);
		this->ptr_n_get_head_status = (PScanLabRTC4Ptr_n_get_head_status)_loadRTC4Address(hLibrary, "n_get_head_status", false);
		this->ptr_n_get_xy_pos = (PScanLabRTC4Ptr_n_get_xy_pos)_loadRTC4Address(hLibrary, "n_get_xy_pos", false);
		this->ptr_n_goto_xy = (PScanLabRTC4Ptr_n_goto_xy)_loadRTC4Address(hLibrary, "n_goto_xy", false);
		this->ptr_n_write_da_1 = (PScanLabRTC4Ptr_n_write_da_x)_loadRTC4Address(hLibrary, "n_write_da_1", false);
		this->ptr_n_write_da_2 = (PScanLabRTC4Ptr_n_write_da_x)_loadRTC4Address(hLibrary, "n_write_da_2", false);
		this->ptr_n_write_io_port = (PScanLabRTC4Ptr_n_write_io_port)_loadRTC4Address(hLibrary, "n_write_io_port", false);
		this->ptr_n_read_io_port = (PScanLabRTC4Ptr_n_read_io_port)_loadRTC4Address(hLibrary, "n_read_io_port", false);
		this->ptr_n_measurement_status = (PScanLabRTC4Ptr_n_measurement_status)_loadRTC4Address(hLibrary, "n_measurement_status", false);
		this->ptr_n_get_waveform = (PScanLabRTC4Ptr_n_get_waveform)_loadRTC4Address(hLibrary, "n_get_waveform", false);
	}
	catch (...) {
		FreeLibrary(hLibrary);
		resetFunctionPtrs();
		throw;
	}

	m_LibraryHandle = (void*)hLibrary;

#else // _WIN32
	throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_RTC4NOTSUPPORTEDONPLATFORM, "could not load RTC4 library " + sDLLNameUTF8 + ": the RTC4 SDK is only available on Windows");
#endif // _WIN32

}


CScanLabRTC4SDK::~CScanLabRTC4SDK()
{
	if (m_LibraryHandle != nullptr) {
#ifdef _WIN32
		HMODULE hModule = (HMODULE)m_LibraryHandle;
		FreeLibrary(hModule);
#endif // _WIN32

		m_LibraryHandle = nullptr;
		resetFunctionPtrs();
	}
}

void CScanLabRTC4SDK::setJournal(PScanLabSDKJournal pLogJournal)
{
	m_pLogJournal = pLogJournal;
}

void CScanLabRTC4SDK::resetFunctionPtrs()
{
	ptr_rtc4_count_cards = nullptr;
	ptr_get_dll_version = nullptr;
	ptr_n_get_serial_number_32 = nullptr;
	ptr_n_get_hex_version = nullptr;
	ptr_n_get_rtc_version = nullptr;
	ptr_n_load_program_file = nullptr;
	ptr_n_load_correction_file = nullptr;
	ptr_n_select_cor_table = nullptr;
	ptr_n_set_laser_mode = nullptr;
	ptr_n_set_delay_mode = nullptr;
	ptr_n_set_firstpulse_killer = nullptr;
	ptr_n_set_standby = nullptr;
	ptr_n_set_list_mode = nullptr;
	ptr_n_enable_laser = nullptr;
	ptr_n_disable_laser = nullptr;

	ptr_n_jump_abs = nullptr;
	ptr_n_mark_abs = nullptr;
	ptr_n_jump_abs_3d = nullptr;
	ptr_n_mark_abs_3d = nullptr;
	ptr_n_set_jump_speed = nullptr;
	ptr_n_set_mark_speed = nullptr;
	ptr_n_set_laser_delays = nullptr;
	ptr_n_set_scanner_delays = nullptr;
	ptr_n_set_laser_timing = nullptr;
	ptr_n_write_da_1_list = nullptr;
	ptr_n_write_da_2_list = nullptr;
	ptr_n_write_8bit_port_list = nullptr;
	ptr_n_write_io_port_list = nullptr;
	ptr_n_long_delay = nullptr;
	ptr_n_set_end_of_list = nullptr;
	ptr_n_set_trigger = nullptr;

	ptr_n_get_list_space = nullptr;
	ptr_n_get_status = nullptr;
	ptr_n_stop_execution = nullptr;
	ptr_n_get_startstop_info = nullptr;
	ptr_n_get_head_status = nullptr;
	ptr_n_get_xy_pos = nullptr;
	ptr_n_goto_xy = nullptr;
	ptr_n_write_da_1 = nullptr;
	ptr_n_write_da_2 = nullptr;
	ptr_n_write_io_port = nullptr;
	ptr_n_read_io_port = nullptr;
	ptr_n_measurement_status = nullptr;
	ptr_n_get_waveform = nullptr;
}

void CScanLabRTC4SDK::checkOptionalFunction(void* pFunctionPtr, const std::string& sFunctionName)
{
	if (pFunctionPtr == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTFINDLIBRARYEXPORT, "RTC4 library does not export " + sFunctionName);
}

std::string CScanLabRTC4SDK::getProgramFileErrorDescription(int32_t nErrorCode)
{
	switch (nErrorCode) {
	case 0: return "no error";
	case 3: return "program file not found or could not be opened";
	case 4: return "verification of the program file failed";
	case 6: return "program file has an odd byte count";
	case 7: return "checksum error in program file";
	case 8: return "RTC4 driver missing or board locked by another application";
	case 9: return "program file is incomplete";
	case 11: return "RTC4 board not found";
	case 14: return "ethernet communication error";
	case 15: return "board has not been acquired";
	default: return "unknown error";
	}
}

std::string CScanLabRTC4SDK::getCorrectionFileErrorDescription(int32_t nErrorCode)
{
	switch (nErrorCode) {
	case 0: return "no error";
	case 3: return "correction file not found or could not be opened";
	case 4: return "verification of the correction file failed";
	case 8: return "RTC4 driver missing or board locked by another application";
	case 10: return "invalid parameter";
	case 11: return "RTC4 board not found";
	case 12: return "3D correction file needs the 3D option";
	case 14: return "ethernet communication error";
	default: return "unknown error";
	}
}

uint32_t CScanLabRTC4SDK::rtc4_count_cards()
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("rtc4_count_cards", "");

	return ptr_rtc4_count_cards();
}

uint32_t CScanLabRTC4SDK::get_dll_version()
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("get_dll_version", "");

	return ptr_get_dll_version();
}

uint32_t CScanLabRTC4SDK::n_get_serial_number_32(uint32_t nBoardNo)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_get_serial_number_32", std::to_string(nBoardNo));

	return (uint32_t)ptr_n_get_serial_number_32((unsigned short)nBoardNo);
}

uint32_t CScanLabRTC4SDK::n_get_hex_version(uint32_t nBoardNo)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_get_hex_version", std::to_string(nBoardNo));

	return ptr_n_get_hex_version((unsigned short)nBoardNo);
}

uint32_t CScanLabRTC4SDK::n_get_rtc_version(uint32_t nBoardNo)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_get_rtc_version", std::to_string(nBoardNo));

	return ptr_n_get_rtc_version((unsigned short)nBoardNo);
}

int32_t CScanLabRTC4SDK::n_load_program_file(uint32_t nBoardNo, const std::string& sFileName)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_load_program_file", std::to_string(nBoardNo) + ", " + m_pLogJournal->escapeString(sFileName));

	return ptr_n_load_program_file((unsigned short)nBoardNo, sFileName.c_str());
}

int32_t CScanLabRTC4SDK::n_load_correction_file(uint32_t nBoardNo, const std::string& sFileName, uint32_t nTableNumber, double dKX, double dKY, double dPhi, double dXOffset, double dYOffset)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_load_correction_file", std::to_string(nBoardNo) + ", " + m_pLogJournal->escapeString(sFileName) + ", " + std::to_string(nTableNumber) + ", " + std::to_string(dKX) + ", " + std::to_string(dKY) + ", " + std::to_string(dPhi) + ", " + std::to_string(dXOffset) + ", " + std::to_string(dYOffset));

	return ptr_n_load_correction_file((unsigned short)nBoardNo, sFileName.c_str(), (short)nTableNumber, dKX, dKY, dPhi, dXOffset, dYOffset);
}

void CScanLabRTC4SDK::n_select_cor_table(uint32_t nBoardNo, uint32_t nHeadA, uint32_t nHeadB)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_select_cor_table", std::to_string(nBoardNo) + ", " + std::to_string(nHeadA) + ", " + std::to_string(nHeadB));

	ptr_n_select_cor_table((unsigned short)nBoardNo, (unsigned short)nHeadA, (unsigned short)nHeadB);
}

void CScanLabRTC4SDK::n_set_laser_mode(uint32_t nBoardNo, uint32_t nMode)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_laser_mode", std::to_string(nBoardNo) + ", " + std::to_string(nMode));

	ptr_n_set_laser_mode((unsigned short)nBoardNo, (unsigned short)nMode);
}

void CScanLabRTC4SDK::n_set_delay_mode(uint32_t nBoardNo, uint32_t nVarPoly, uint32_t nDirectMove3D, uint32_t nEdgeLevel, uint32_t nMinJumpDelay, uint32_t nJumpLengthLimit)
{
	checkOptionalFunction((void*)ptr_n_set_delay_mode, "n_set_delay_mode");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_delay_mode", std::to_string(nBoardNo) + ", " + std::to_string(nVarPoly) + ", " + std::to_string(nDirectMove3D) + ", " + std::to_string(nEdgeLevel) + ", " + std::to_string(nMinJumpDelay) + ", " + std::to_string(nJumpLengthLimit));

	ptr_n_set_delay_mode((unsigned short)nBoardNo, (unsigned short)nVarPoly, (unsigned short)nDirectMove3D, (unsigned short)nEdgeLevel, (unsigned short)nMinJumpDelay, (unsigned short)nJumpLengthLimit);
}

void CScanLabRTC4SDK::n_set_firstpulse_killer(uint32_t nBoardNo, uint32_t nLength)
{
	checkOptionalFunction((void*)ptr_n_set_firstpulse_killer, "n_set_firstpulse_killer");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_firstpulse_killer", std::to_string(nBoardNo) + ", " + std::to_string(nLength));

	ptr_n_set_firstpulse_killer((unsigned short)nBoardNo, (unsigned short)nLength);
}

void CScanLabRTC4SDK::n_set_standby(uint32_t nBoardNo, uint32_t nHalfPeriod, uint32_t nPulse)
{
	checkOptionalFunction((void*)ptr_n_set_standby, "n_set_standby");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_standby", std::to_string(nBoardNo) + ", " + std::to_string(nHalfPeriod) + ", " + std::to_string(nPulse));

	ptr_n_set_standby((unsigned short)nBoardNo, (unsigned short)nHalfPeriod, (unsigned short)nPulse);
}

void CScanLabRTC4SDK::n_set_list_mode(uint32_t nBoardNo, uint32_t nMode)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_list_mode", std::to_string(nBoardNo) + ", " + std::to_string(nMode));

	ptr_n_set_list_mode((unsigned short)nBoardNo, (unsigned short)nMode);
}

void CScanLabRTC4SDK::n_enable_laser(uint32_t nBoardNo)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_enable_laser", std::to_string(nBoardNo));

	ptr_n_enable_laser((unsigned short)nBoardNo);
}

void CScanLabRTC4SDK::n_disable_laser(uint32_t nBoardNo)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_disable_laser", std::to_string(nBoardNo));

	ptr_n_disable_laser((unsigned short)nBoardNo);
}

void CScanLabRTC4SDK::n_jump_abs(uint32_t nBoardNo, int32_t nX, int32_t nY)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_jump_abs", std::to_string(nBoardNo) + ", " + std::to_string(nX) + ", " + std::to_string(nY));

	ptr_n_jump_abs((unsigned short)nBoardNo, (short)nX, (short)nY);
}

void CScanLabRTC4SDK::n_mark_abs(uint32_t nBoardNo, int32_t nX, int32_t nY)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_mark_abs", std::to_string(nBoardNo) + ", " + std::to_string(nX) + ", " + std::to_string(nY));

	ptr_n_mark_abs((unsigned short)nBoardNo, (short)nX, (short)nY);
}

void CScanLabRTC4SDK::n_jump_abs_3d(uint32_t nBoardNo, int32_t nX, int32_t nY, int32_t nZ)
{
	checkOptionalFunction((void*)ptr_n_jump_abs_3d, "n_jump_abs_3d");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_jump_abs_3d", std::to_string(nBoardNo) + ", " + std::to_string(nX) + ", " + std::to_string(nY) + ", " + std::to_string(nZ));

	ptr_n_jump_abs_3d((unsigned short)nBoardNo, (short)nX, (short)nY, (short)nZ);
}

void CScanLabRTC4SDK::n_mark_abs_3d(uint32_t nBoardNo, int32_t nX, int32_t nY, int32_t nZ)
{
	checkOptionalFunction((void*)ptr_n_mark_abs_3d, "n_mark_abs_3d");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_mark_abs_3d", std::to_string(nBoardNo) + ", " + std::to_string(nX) + ", " + std::to_string(nY) + ", " + std::to_string(nZ));

	ptr_n_mark_abs_3d((unsigned short)nBoardNo, (short)nX, (short)nY, (short)nZ);
}

void CScanLabRTC4SDK::n_set_jump_speed(uint32_t nBoardNo, double dSpeed)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_jump_speed", std::to_string(nBoardNo) + ", " + std::to_string(dSpeed));

	ptr_n_set_jump_speed((unsigned short)nBoardNo, dSpeed);
}

void CScanLabRTC4SDK::n_set_mark_speed(uint32_t nBoardNo, double dSpeed)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_mark_speed", std::to_string(nBoardNo) + ", " + std::to_string(dSpeed));

	ptr_n_set_mark_speed((unsigned short)nBoardNo, dSpeed);
}

void CScanLabRTC4SDK::n_set_laser_delays(uint32_t nBoardNo, int32_t nOnDelay, uint32_t nOffDelay)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_laser_delays", std::to_string(nBoardNo) + ", " + std::to_string(nOnDelay) + ", " + std::to_string(nOffDelay));

	ptr_n_set_laser_delays((unsigned short)nBoardNo, (short)nOnDelay, (unsigned short)nOffDelay);
}

void CScanLabRTC4SDK::n_set_scanner_delays(uint32_t nBoardNo, uint32_t nJumpDelay, uint32_t nMarkDelay, uint32_t nPolygonDelay)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_scanner_delays", std::to_string(nBoardNo) + ", " + std::to_string(nJumpDelay) + ", " + std::to_string(nMarkDelay) + ", " + std::to_string(nPolygonDelay));

	ptr_n_set_scanner_delays((unsigned short)nBoardNo, (unsigned short)nJumpDelay, (unsigned short)nMarkDelay, (unsigned short)nPolygonDelay);
}

void CScanLabRTC4SDK::n_set_laser_timing(uint32_t nBoardNo, uint32_t nHalfPeriod, uint32_t nPulse1, uint32_t nPulse2, uint32_t nTimeBase)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_laser_timing", std::to_string(nBoardNo) + ", " + std::to_string(nHalfPeriod) + ", " + std::to_string(nPulse1) + ", " + std::to_string(nPulse2) + ", " + std::to_string(nTimeBase));

	ptr_n_set_laser_timing((unsigned short)nBoardNo, (unsigned short)nHalfPeriod, (unsigned short)nPulse1, (unsigned short)nPulse2, (unsigned short)nTimeBase);
}

void CScanLabRTC4SDK::n_write_da_1_list(uint32_t nBoardNo, uint32_t nValue)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_write_da_1_list", std::to_string(nBoardNo) + ", " + std::to_string(nValue));

	ptr_n_write_da_1_list((unsigned short)nBoardNo, (unsigned short)nValue);
}

void CScanLabRTC4SDK::n_write_da_2_list(uint32_t nBoardNo, uint32_t nValue)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_write_da_2_list", std::to_string(nBoardNo) + ", " + std::to_string(nValue));

	ptr_n_write_da_2_list((unsigned short)nBoardNo, (unsigned short)nValue);
}

void CScanLabRTC4SDK::n_write_8bit_port_list(uint32_t nBoardNo, uint32_t nValue)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_write_8bit_port_list", std::to_string(nBoardNo) + ", " + std::to_string(nValue));

	ptr_n_write_8bit_port_list((unsigned short)nBoardNo, (unsigned short)nValue);
}

void CScanLabRTC4SDK::n_write_io_port_list(uint32_t nBoardNo, uint32_t nValue)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_write_io_port_list", std::to_string(nBoardNo) + ", " + std::to_string(nValue));

	ptr_n_write_io_port_list((unsigned short)nBoardNo, (unsigned short)nValue);
}

void CScanLabRTC4SDK::n_long_delay(uint32_t nBoardNo, uint32_t nValue)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_long_delay", std::to_string(nBoardNo) + ", " + std::to_string(nValue));

	ptr_n_long_delay((unsigned short)nBoardNo, (unsigned short)nValue);
}

void CScanLabRTC4SDK::n_set_end_of_list(uint32_t nBoardNo)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_end_of_list", std::to_string(nBoardNo));

	ptr_n_set_end_of_list((unsigned short)nBoardNo);
}

void CScanLabRTC4SDK::n_set_trigger(uint32_t nBoardNo, uint32_t nSamplePeriod, uint32_t nSignal1, uint32_t nSignal2)
{
	checkOptionalFunction((void*)ptr_n_set_trigger, "n_set_trigger");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_set_trigger", std::to_string(nBoardNo) + ", " + std::to_string(nSamplePeriod) + ", " + std::to_string(nSignal1) + ", " + std::to_string(nSignal2));

	ptr_n_set_trigger((unsigned short)nBoardNo, (unsigned short)nSamplePeriod, (unsigned short)nSignal1, (unsigned short)nSignal2);
}

uint32_t CScanLabRTC4SDK::n_get_list_space(uint32_t nBoardNo)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_get_list_space", std::to_string(nBoardNo));

	return ptr_n_get_list_space((unsigned short)nBoardNo);
}

void CScanLabRTC4SDK::n_get_status(uint32_t nBoardNo, uint32_t& nBusy, uint32_t& nPosition)
{
	unsigned short nBusyValue = 0;
	unsigned short nPositionValue = 0;

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_get_status", std::to_string(nBoardNo) + ", &" + m_pLogJournal->defineUint32Variable("nBusy") + ", &" + m_pLogJournal->defineUint32Variable("nPosition"));

	ptr_n_get_status((unsigned short)nBoardNo, &nBusyValue, &nPositionValue);

	nBusy = nBusyValue;
	nPosition = nPositionValue;
}

void CScanLabRTC4SDK::n_stop_execution(uint32_t nBoardNo)
{
	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_stop_execution", std::to_string(nBoardNo));

	ptr_n_stop_execution((unsigned short)nBoardNo);
}

uint32_t CScanLabRTC4SDK::n_get_startstop_info(uint32_t nBoardNo)
{
	checkOptionalFunction((void*)ptr_n_get_startstop_info, "n_get_startstop_info");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_get_startstop_info", std::to_string(nBoardNo));

	return ptr_n_get_startstop_info((unsigned short)nBoardNo);
}

uint32_t CScanLabRTC4SDK::n_get_head_status(uint32_t nBoardNo, uint32_t nHead)
{
	checkOptionalFunction((void*)ptr_n_get_head_status, "n_get_head_status");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_get_head_status", std::to_string(nBoardNo) + ", " + std::to_string(nHead));

	return ptr_n_get_head_status((unsigned short)nBoardNo, (unsigned short)nHead);
}

void CScanLabRTC4SDK::n_get_xy_pos(uint32_t nBoardNo, int32_t& nX, int32_t& nY)
{
	checkOptionalFunction((void*)ptr_n_get_xy_pos, "n_get_xy_pos");

	short nXValue = 0;
	short nYValue = 0;

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_get_xy_pos", std::to_string(nBoardNo) + ", &" + m_pLogJournal->defineInt32Variable("nX") + ", &" + m_pLogJournal->defineInt32Variable("nY"));

	ptr_n_get_xy_pos((unsigned short)nBoardNo, &nXValue, &nYValue);

	nX = nXValue;
	nY = nYValue;
}

void CScanLabRTC4SDK::n_goto_xy(uint32_t nBoardNo, int32_t nX, int32_t nY)
{
	checkOptionalFunction((void*)ptr_n_goto_xy, "n_goto_xy");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_goto_xy", std::to_string(nBoardNo) + ", " + std::to_string(nX) + ", " + std::to_string(nY));

	ptr_n_goto_xy((unsigned short)nBoardNo, (short)nX, (short)nY);
}

void CScanLabRTC4SDK::n_write_da_1(uint32_t nBoardNo, uint32_t nValue)
{
	checkOptionalFunction((void*)ptr_n_write_da_1, "n_write_da_1");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_write_da_1", std::to_string(nBoardNo) + ", " + std::to_string(nValue));

	ptr_n_write_da_1((unsigned short)nBoardNo, (unsigned short)nValue);
}

void CScanLabRTC4SDK::n_write_da_2(uint32_t nBoardNo, uint32_t nValue)
{
	checkOptionalFunction((void*)ptr_n_write_da_2, "n_write_da_2");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_write_da_2", std::to_string(nBoardNo) + ", " + std::to_string(nValue));

	ptr_n_write_da_2((unsigned short)nBoardNo, (unsigned short)nValue);
}

void CScanLabRTC4SDK::n_write_io_port(uint32_t nBoardNo, uint32_t nValue)
{
	checkOptionalFunction((void*)ptr_n_write_io_port, "n_write_io_port");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_write_io_port", std::to_string(nBoardNo) + ", " + std::to_string(nValue));

	ptr_n_write_io_port((unsigned short)nBoardNo, (unsigned short)nValue);
}

uint32_t CScanLabRTC4SDK::n_read_io_port(uint32_t nBoardNo)
{
	checkOptionalFunction((void*)ptr_n_read_io_port, "n_read_io_port");

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_read_io_port", std::to_string(nBoardNo));

	return ptr_n_read_io_port((unsigned short)nBoardNo);
}

void CScanLabRTC4SDK::n_measurement_status(uint32_t nBoardNo, uint32_t& nBusy, uint32_t& nPosition)
{
	checkOptionalFunction((void*)ptr_n_measurement_status, "n_measurement_status");

	unsigned short nBusyValue = 0;
	unsigned short nPositionValue = 0;

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_measurement_status", std::to_string(nBoardNo) + ", &" + m_pLogJournal->defineUint32Variable("nBusy") + ", &" + m_pLogJournal->defineUint32Variable("nPosition"));

	ptr_n_measurement_status((unsigned short)nBoardNo, &nBusyValue, &nPositionValue);

	nBusy = nBusyValue;
	nPosition = nPositionValue;
}

void CScanLabRTC4SDK::n_get_waveform(uint32_t nBoardNo, uint32_t nChannel, uint32_t nStop, int16_t* pBuffer)
{
	checkOptionalFunction((void*)ptr_n_get_waveform, "n_get_waveform");

	if (pBuffer == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	if (m_pLogJournal.get() != nullptr)
		m_pLogJournal->logCall("n_get_waveform", std::to_string(nBoardNo) + ", " + std::to_string(nChannel) + ", " + std::to_string(nStop) + ", pBuffer");

	ptr_n_get_waveform((unsigned short)nBoardNo, (unsigned short)nChannel, (unsigned short)nStop, (signed short*)pBuffer);
}
