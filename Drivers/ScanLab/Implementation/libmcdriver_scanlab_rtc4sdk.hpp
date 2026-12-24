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

Abstract: This is the class declaration of CScanLabRTC4SDK, the wrapper of the RTC4 PCIe DLL (RTC4DLLx64.dll).

*/


#ifndef __LIBMCDRIVER_SCANLAB_RTC4SDK
#define __LIBMCDRIVER_SCANLAB_RTC4SDK

#include "libmcdriver_scanlab_types.hpp"
#include "libmcdriver_scanlab_sdkjournal.hpp"

#include <memory>
#include <string>

#ifdef _WIN32
#define SCANLAB_RTC4_CALLINGCONVENTION __stdcall
#else
#define SCANLAB_RTC4_CALLINGCONVENTION
#endif

namespace LibMCDriver_ScanLab {
	namespace Impl {

		// All board functions take the 1-based board number as first parameter.
		// select_rtc is deliberately not loaded, because it switches the board of the whole process.
		typedef unsigned short (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_rtc4_count_cards) ();
		typedef unsigned short (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_get_dll_version) ();
		typedef long (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_get_serial_number_32) (unsigned short n);
		typedef unsigned short (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_get_hex_version) (unsigned short n);
		typedef unsigned short (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_get_rtc_version) (unsigned short n);
		typedef short (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_load_program_file) (unsigned short n, const char* name);
		typedef short (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_load_correction_file) (unsigned short n, const char* filename, short cortable, double kx, double ky, double phi, double xoffset, double yoffset);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_select_cor_table) (unsigned short n, unsigned short heada, unsigned short headb);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_laser_mode) (unsigned short n, unsigned short mode);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_delay_mode) (unsigned short n, unsigned short varpoly, unsigned short directmove3d, unsigned short edgelevel, unsigned short minjumpdelay, unsigned short jumplengthlimit);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_firstpulse_killer) (unsigned short n, unsigned short fpk);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_standby) (unsigned short n, unsigned short half_period, unsigned short pulse);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_list_mode) (unsigned short n, unsigned short mode);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_enable_laser) (unsigned short n);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_disable_laser) (unsigned short n);

		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_jump_abs) (unsigned short n, short x, short y);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_mark_abs) (unsigned short n, short x, short y);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_jump_abs_3d) (unsigned short n, short x, short y, short z);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_mark_abs_3d) (unsigned short n, short x, short y, short z);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_jump_speed) (unsigned short n, double speed);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_mark_speed) (unsigned short n, double speed);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_laser_delays) (unsigned short n, short ondelay, unsigned short offdelay);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_scanner_delays) (unsigned short n, unsigned short jumpdelay, unsigned short markdelay, unsigned short polydelay);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_laser_timing) (unsigned short n, unsigned short halfperiod, unsigned short pulse1, unsigned short pulse2, unsigned short timebase);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_write_da_x_list) (unsigned short n, unsigned short value);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_write_port_list) (unsigned short n, unsigned short value);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_long_delay) (unsigned short n, unsigned short value);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_end_of_list) (unsigned short n);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_set_trigger) (unsigned short n, unsigned short sampleperiod, unsigned short signal1, unsigned short signal2);

		typedef unsigned short (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_get_list_space) (unsigned short n);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_get_status) (unsigned short n, unsigned short* busy, unsigned short* position);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_stop_execution) (unsigned short n);
		typedef unsigned short (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_get_startstop_info) (unsigned short n);
		typedef unsigned short (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_get_head_status) (unsigned short n, unsigned short head);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_get_xy_pos) (unsigned short n, short* x, short* y);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_goto_xy) (unsigned short n, short x, short y);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_write_da_x) (unsigned short n, unsigned short value);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_write_io_port) (unsigned short n, unsigned short value);
		typedef unsigned short (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_read_io_port) (unsigned short n);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_measurement_status) (unsigned short n, unsigned short* busy, unsigned short* position);
		typedef void (SCANLAB_RTC4_CALLINGCONVENTION* PScanLabRTC4Ptr_n_get_waveform) (unsigned short n, unsigned short channel, unsigned short istop, signed short* memptr);


		class CScanLabRTC4SDK {
		private:

			PScanLabSDKJournal m_pLogJournal;

			void* m_LibraryHandle;

			PScanLabRTC4Ptr_rtc4_count_cards ptr_rtc4_count_cards;
			PScanLabRTC4Ptr_get_dll_version ptr_get_dll_version;
			PScanLabRTC4Ptr_n_get_serial_number_32 ptr_n_get_serial_number_32;
			PScanLabRTC4Ptr_n_get_hex_version ptr_n_get_hex_version;
			PScanLabRTC4Ptr_n_get_rtc_version ptr_n_get_rtc_version;
			PScanLabRTC4Ptr_n_load_program_file ptr_n_load_program_file;
			PScanLabRTC4Ptr_n_load_correction_file ptr_n_load_correction_file;
			PScanLabRTC4Ptr_n_select_cor_table ptr_n_select_cor_table;
			PScanLabRTC4Ptr_n_set_laser_mode ptr_n_set_laser_mode;
			PScanLabRTC4Ptr_n_set_delay_mode ptr_n_set_delay_mode;
			PScanLabRTC4Ptr_n_set_firstpulse_killer ptr_n_set_firstpulse_killer;
			PScanLabRTC4Ptr_n_set_standby ptr_n_set_standby;
			PScanLabRTC4Ptr_n_set_list_mode ptr_n_set_list_mode;
			PScanLabRTC4Ptr_n_enable_laser ptr_n_enable_laser;
			PScanLabRTC4Ptr_n_disable_laser ptr_n_disable_laser;

			PScanLabRTC4Ptr_n_jump_abs ptr_n_jump_abs;
			PScanLabRTC4Ptr_n_mark_abs ptr_n_mark_abs;
			PScanLabRTC4Ptr_n_jump_abs_3d ptr_n_jump_abs_3d;
			PScanLabRTC4Ptr_n_mark_abs_3d ptr_n_mark_abs_3d;
			PScanLabRTC4Ptr_n_set_jump_speed ptr_n_set_jump_speed;
			PScanLabRTC4Ptr_n_set_mark_speed ptr_n_set_mark_speed;
			PScanLabRTC4Ptr_n_set_laser_delays ptr_n_set_laser_delays;
			PScanLabRTC4Ptr_n_set_scanner_delays ptr_n_set_scanner_delays;
			PScanLabRTC4Ptr_n_set_laser_timing ptr_n_set_laser_timing;
			PScanLabRTC4Ptr_n_write_da_x_list ptr_n_write_da_1_list;
			PScanLabRTC4Ptr_n_write_da_x_list ptr_n_write_da_2_list;
			PScanLabRTC4Ptr_n_write_port_list ptr_n_write_8bit_port_list;
			PScanLabRTC4Ptr_n_write_port_list ptr_n_write_io_port_list;
			PScanLabRTC4Ptr_n_long_delay ptr_n_long_delay;
			PScanLabRTC4Ptr_n_set_end_of_list ptr_n_set_end_of_list;
			PScanLabRTC4Ptr_n_set_trigger ptr_n_set_trigger;

			PScanLabRTC4Ptr_n_get_list_space ptr_n_get_list_space;
			PScanLabRTC4Ptr_n_get_status ptr_n_get_status;
			PScanLabRTC4Ptr_n_stop_execution ptr_n_stop_execution;
			PScanLabRTC4Ptr_n_get_startstop_info ptr_n_get_startstop_info;
			PScanLabRTC4Ptr_n_get_head_status ptr_n_get_head_status;
			PScanLabRTC4Ptr_n_get_xy_pos ptr_n_get_xy_pos;
			PScanLabRTC4Ptr_n_goto_xy ptr_n_goto_xy;
			PScanLabRTC4Ptr_n_write_da_x ptr_n_write_da_1;
			PScanLabRTC4Ptr_n_write_da_x ptr_n_write_da_2;
			PScanLabRTC4Ptr_n_write_io_port ptr_n_write_io_port;
			PScanLabRTC4Ptr_n_read_io_port ptr_n_read_io_port;
			PScanLabRTC4Ptr_n_measurement_status ptr_n_measurement_status;
			PScanLabRTC4Ptr_n_get_waveform ptr_n_get_waveform;

			void resetFunctionPtrs();

			void checkOptionalFunction(void* pFunctionPtr, const std::string& sFunctionName);

		public:

			CScanLabRTC4SDK(const std::string& sDLLNameUTF8);
			virtual ~CScanLabRTC4SDK();

			void setJournal(PScanLabSDKJournal pLogJournal);

			// Human readable meaning of the return values of n_load_program_file and n_load_correction_file.
			static std::string getProgramFileErrorDescription(int32_t nErrorCode);
			static std::string getCorrectionFileErrorDescription(int32_t nErrorCode);

			uint32_t rtc4_count_cards();
			uint32_t get_dll_version();
			uint32_t n_get_serial_number_32(uint32_t nBoardNo);
			uint32_t n_get_hex_version(uint32_t nBoardNo);
			uint32_t n_get_rtc_version(uint32_t nBoardNo);
			int32_t n_load_program_file(uint32_t nBoardNo, const std::string& sFileName);
			int32_t n_load_correction_file(uint32_t nBoardNo, const std::string& sFileName, uint32_t nTableNumber, double dKX, double dKY, double dPhi, double dXOffset, double dYOffset);
			void n_select_cor_table(uint32_t nBoardNo, uint32_t nHeadA, uint32_t nHeadB);
			void n_set_laser_mode(uint32_t nBoardNo, uint32_t nMode);
			void n_set_delay_mode(uint32_t nBoardNo, uint32_t nVarPoly, uint32_t nDirectMove3D, uint32_t nEdgeLevel, uint32_t nMinJumpDelay, uint32_t nJumpLengthLimit);
			void n_set_firstpulse_killer(uint32_t nBoardNo, uint32_t nLength);
			void n_set_standby(uint32_t nBoardNo, uint32_t nHalfPeriod, uint32_t nPulse);
			void n_set_list_mode(uint32_t nBoardNo, uint32_t nMode);
			void n_enable_laser(uint32_t nBoardNo);
			void n_disable_laser(uint32_t nBoardNo);

			void n_jump_abs(uint32_t nBoardNo, int32_t nX, int32_t nY);
			void n_mark_abs(uint32_t nBoardNo, int32_t nX, int32_t nY);
			void n_jump_abs_3d(uint32_t nBoardNo, int32_t nX, int32_t nY, int32_t nZ);
			void n_mark_abs_3d(uint32_t nBoardNo, int32_t nX, int32_t nY, int32_t nZ);
			void n_set_jump_speed(uint32_t nBoardNo, double dSpeed);
			void n_set_mark_speed(uint32_t nBoardNo, double dSpeed);
			void n_set_laser_delays(uint32_t nBoardNo, int32_t nOnDelay, uint32_t nOffDelay);
			void n_set_scanner_delays(uint32_t nBoardNo, uint32_t nJumpDelay, uint32_t nMarkDelay, uint32_t nPolygonDelay);
			void n_set_laser_timing(uint32_t nBoardNo, uint32_t nHalfPeriod, uint32_t nPulse1, uint32_t nPulse2, uint32_t nTimeBase);
			void n_write_da_1_list(uint32_t nBoardNo, uint32_t nValue);
			void n_write_da_2_list(uint32_t nBoardNo, uint32_t nValue);
			void n_write_8bit_port_list(uint32_t nBoardNo, uint32_t nValue);
			void n_write_io_port_list(uint32_t nBoardNo, uint32_t nValue);
			void n_long_delay(uint32_t nBoardNo, uint32_t nValue);
			void n_set_end_of_list(uint32_t nBoardNo);
			void n_set_trigger(uint32_t nBoardNo, uint32_t nSamplePeriod, uint32_t nSignal1, uint32_t nSignal2);

			uint32_t n_get_list_space(uint32_t nBoardNo);
			void n_get_status(uint32_t nBoardNo, uint32_t& nBusy, uint32_t& nPosition);
			void n_stop_execution(uint32_t nBoardNo);
			uint32_t n_get_startstop_info(uint32_t nBoardNo);
			uint32_t n_get_head_status(uint32_t nBoardNo, uint32_t nHead);
			void n_get_xy_pos(uint32_t nBoardNo, int32_t& nX, int32_t& nY);
			void n_goto_xy(uint32_t nBoardNo, int32_t nX, int32_t nY);
			void n_write_da_1(uint32_t nBoardNo, uint32_t nValue);
			void n_write_da_2(uint32_t nBoardNo, uint32_t nValue);
			void n_write_io_port(uint32_t nBoardNo, uint32_t nValue);
			uint32_t n_read_io_port(uint32_t nBoardNo);
			void n_measurement_status(uint32_t nBoardNo, uint32_t& nBusy, uint32_t& nPosition);
			void n_get_waveform(uint32_t nBoardNo, uint32_t nChannel, uint32_t nStop, int16_t* pBuffer);

		};


		typedef std::shared_ptr<CScanLabRTC4SDK> PScanLabRTC4SDK;

	} 
} 

#endif // __LIBMCDRIVER_SCANLAB_RTC4SDK
