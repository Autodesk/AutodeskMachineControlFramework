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

#define NOMINMAX

#include "libmcdriver_scanlab_rtccontext.hpp"
#include "libmcdriver_scanlab_interfaceexception.hpp"
#include "libmcdriver_scanlab_uartconnection.hpp"
#include "libmcdriver_scanlab_rtcrecording.hpp"
#include "libmcdriver_scanlab_gpiosequence.hpp"
#include "libmcdriver_scanlab_gpiosequenceinstance.hpp"
#include "libmcdriver_scanlab_oiemeasurementtagmap.hpp"

// Include custom headers here.
#include <math.h>
#include <thread>
#include <fstream>
#include <algorithm>

#include <chrono>
#include <ctime>
#include <sstream>
#include <iomanip>
#include <string>
#include <array>
#include <limits>

using namespace LibMCDriver_ScanLab::Impl;

#define RTCCONTEXT_LASERPOWERCALIBRATIONUNITS 0.005

#define RTCCONTEXT_MIN_LINESUBDIVISIONTHRESHOLD 0.001
#define RTCCONTEXT_LASERPOWERPOLICY_TOLERANCEINWATTS 0.001
#define RTCCONTEXT_MAX_LINESUBDIVISIONTHRESHOLD 1000000.0

#define RTCCONTEXT_MAXSEGMENTDELAY_ONEHOURIN100KHZ 3600UL * 100000UL

// Sentinel for m_nMicrovectorPowerCacheDACValue meaning "nothing cached, always re-issue".
#define RTCCONTEXT_INVALIDMICROVECTORPOWERCACHE -1

// Spare list positions kept free when checking whether a microvector block fits into the open list.
#define RTCCONTEXT_LISTCAPACITY_SAFETYMARGIN 64

// List positions a single microvector can occupy in the worst case:
// one set_laser_power (short list command) plus one micro_vector_abs (normal list command).
#define RTCCONTEXT_LISTPOSITIONS_PER_MICROVECTOR 2

// --- Streamed microvector download (see doc/scanner_phase3_optionA.md) ---------------------------
// The RTC6 executes one microvector per 10 us list cycle, while the measured download rate over
// Ethernet is ~12.4 us per list position: the board consumes the list FASTER than it is loaded.
// Streaming therefore preloads a buffer of B vectors, starts execution with execute_list_pos while
// the list is still being written (explicitly allowed, RTC6 manual p. 447), and appends the rest
// during marking. If the output pointer ever catches up with the input pointer the board silently
// executes stale memory (no back-pressure, manual p. 113-114), so the margin between the two
// pointers is checked periodically and a shortfall is a hard error.

// Default fraction of the layer to preload before starting execution; the effective value is
// m_dMicrovectorStreamPrebufferFraction, settable per machine via SetMicrovectorStreamingEnabled
// (cardconfig/microvectorstreamingprebufferfraction, 0 = this default). Must stay >=
// (1 - T_mark/T_load), = 0.192 at the originally measured 12.38 us/vector. 0.30 aborted a real
// run on 2026-08-31: network jitter degraded the download to ~12.6 us/vector over a job and the
// final margin on a 640k layer dipped 253 positions below MINMARGIN. 0.40 keeps the margin
// comfortable up to a sustained ~14.5 us/vector; the cost is linear (~1 s per layer), an abort
// scraps the layer.
#define RTCCONTEXT_MICROVECTORSTREAM_PREBUFFERFRACTION 0.40

// Below this prebuffer fraction the streaming is expected to abort on real-world download rates.
// Configured values under it are accepted (they are the documented way to test the overrun
// detector without a rebuild) but logged as a warning.
#define RTCCONTEXT_MICROVECTORSTREAM_MINSAFEPREBUFFERFRACTION 0.25

// Lower bound of the prebuffer in vectors, for short layers. The margin is smallest at download
// end: margin_end = B - 0.238 * (N - B) at the measured rates. 150000 keeps margin_end above
// ~66000 positions for every layer >= MINLAYERSIZE (100000 would fall below MINMARGIN for
// layers of 300k..375k vectors and fail the last margin check spuriously).
#define RTCCONTEXT_MICROVECTORSTREAM_MINPREBUFFER 150000

// Default streaming threshold: below this layer size the sequential path is used, because the
// streaming overhead is not worth it and the prebuffer would cover most of the layer anyway.
// The effective threshold is m_nMicrovectorStreamMinLayerSize, settable per machine via
// SetMicrovectorStreamingEnabled (cardconfig/microvectorstreamingminlayersize, 0 = this default).
#define RTCCONTEXT_MICROVECTORSTREAM_MINLAYERSIZE 300000

// How many vectors to append between two margin checks. Each check issues two control commands,
// and on Ethernet every control command makes the DLL wait for all buffered list telegrams
// (manual ch. 16.9), i.e. it drains the High Performance Mode pipeline. 20000 vectors means
// ~100 checks on a 2M layer - do not lower this by an order of magnitude.
#define RTCCONTEXT_MICROVECTORSTREAM_CHECKINTERVAL 20000

// Time budget the blocking AddMicrovectorMovement() passes to ContinueMicrovectorStreaming(): it
// only returns to wait for a list or when the layer is complete.
#define RTCCONTEXT_MICROVECTORSTREAM_BLOCKINGBUDGETMS 0xffffffffUL

// Minimum allowed distance between input and output pointer in list positions (= 0.5 s of
// marking). Less than this aborts the download before the board can reach stale memory.
#define RTCCONTEXT_MICROVECTORSTREAM_MINMARGIN 50000

// --- Alternating List1/List2 execution for layers that do not fit into one list ----------------
// A layer that does not fit into the open list is written as segments: every full list is closed
// with set_end_of_list, a one-time auto_change_pos(0) continues execution in the other list
// "without delay" (RTC6 manual p. 383), and the other list is reused once load_list(3, 0)
// reports it as processed (p. 599). The laser signals stay as they are across an armed list
// change (p. 758). Measured on 2026-10-07: High Performance Mode download 1.08 us/vector against
// 10 us/vector execution, so the PC fills the next list about nine times faster than the card
// empties the current one.

// Positions kept free at the end of every segment for its set_end_of_list and, in the last
// segment, for the layer epilogue the plugin writes after AddMicrovectorMovement returns.
#define RTCCONTEXT_LISTSWITCH_TAILRESERVE 4096

// List positions the first segment of a list-switched layer keeps free besides the prebuffer:
// two check blocks in the worst case and the tail reserve. Otherwise the segment would close
// before execution has started.
static uint64_t listSwitchFirstSegmentReserve(uint64_t nTailReserve)
{
	return nTailReserve + 2ULL * (uint64_t)RTCCONTEXT_MICROVECTORSTREAM_CHECKINTERVAL * (uint64_t)RTCCONTEXT_LISTPOSITIONS_PER_MICROVECTOR;
}

// Smallest list capacity a segment may be limited to (test aid): the reserve of the first
// segment plus the minimum prebuffer in the worst case, 384096 positions with the default tail
// reserve (the layer prologue written after SetStartList takes a few of them). With less room
// the prebuffer would be empty or too short for the first margin check.
static uint64_t listSwitchMinCapacityLimit(uint64_t nTailReserve)
{
	return listSwitchFirstSegmentReserve(nTailReserve)
		+ (uint64_t)RTCCONTEXT_MICROVECTORSTREAM_MINPREBUFFER * (uint64_t)RTCCONTEXT_LISTPOSITIONS_PER_MICROVECTOR;
}

// Polling interval while waiting for the card to finish the previous list. Nothing is being
// downloaded meanwhile, so the control commands do not cost pipeline throughput.
#define RTCCONTEXT_LISTSWITCH_WAITPOLLINTERVALMS 20

// Added to twice the execution time of the largest segment to form the wait timeout.
#define RTCCONTEXT_LISTSWITCH_WAITTIMEOUTEXTRAMS 5000

// get_status bit 0: BUSY list execution status (manual p. 503).
#define RTCCONTEXT_GETSTATUS_BUSYBIT (1UL << 0)



CRTCPowerMapping::CRTCPowerMapping ()
 : m_d100PercentLaserPowerInWatts(100.0), m_d0PercentLaserPowerInWatts(0.0), m_dEpsilon(1.0e-6)
{

}

CRTCPowerMapping::~CRTCPowerMapping()
{

}

void CRTCPowerMapping::setMaxLaserPowerNoPowerCorrection(double d100PercentLaserPowerInWatts)
{
	setMaxLaserPowerLinearPowerCorrection(0.0, d100PercentLaserPowerInWatts);
}

void CRTCPowerMapping::setMaxLaserPowerLinearPowerCorrection(double d0PercentLaserPowerInWatts, double d100PercentLaserPowerInWatts)
{
	std::map<double, double> emptyLaserPowerMapping;
	setMaxLaserPowerNonlinearPowerCorrection(d0PercentLaserPowerInWatts, d100PercentLaserPowerInWatts, emptyLaserPowerMapping);
}

void CRTCPowerMapping::setMaxLaserPowerNonlinearPowerCorrection(double d0PercentLaserPowerInWatts, double d100PercentLaserPowerInWatts, std::map<double, double> laserPowerMapping)
{
	if ((d0PercentLaserPowerInWatts < 0.0) || (d0PercentLaserPowerInWatts > RTC6_MAX_MAXLASERPOWER))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDMAXLASERPOWER, "invalid 0 percent laser power: " + std::to_string(d0PercentLaserPowerInWatts));
	if ((d100PercentLaserPowerInWatts < RTC6_MIN_MAXLASERPOWER) || (d100PercentLaserPowerInWatts > RTC6_MAX_MAXLASERPOWER))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDMAXLASERPOWER, "invalid 100 percent laser power: " + std::to_string(d100PercentLaserPowerInWatts));

	if (d100PercentLaserPowerInWatts - d0PercentLaserPowerInWatts < RTC6_MIN_DELTALASERPOWER)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDMAXLASERPOWER, "invalid laser power span: " + std::to_string(d0PercentLaserPowerInWatts) + " - " + std::to_string(d100PercentLaserPowerInWatts));

	m_d0PercentLaserPowerInWatts = d0PercentLaserPowerInWatts;
	m_d100PercentLaserPowerInWatts = d100PercentLaserPowerInWatts;

	buildAndValidateMappings(laserPowerMapping);
}

double CRTCPowerMapping::get0PercentLaserPowerInWatts()
{
	return m_d0PercentLaserPowerInWatts;
}

double CRTCPowerMapping::get100PercentLaserPowerInWatts()
{
	return m_d100PercentLaserPowerInWatts;
}

bool CRTCPowerMapping::getLaserPowerCalibrationIsLinear()
{
	return m_percentToWatts.size() > 2;
}


bool CRTCPowerMapping::mapLaserPowerFromWattsToPercent(double dLaserPowerInWatts, double& dPercent)
{

	if (m_wattsToPercent.size() <= 2) {


		// No mapping available, just return linear mapping
		if (dLaserPowerInWatts < m_d0PercentLaserPowerInWatts) {
			dPercent = 0.0;
			return false;
		}

		if (dLaserPowerInWatts > m_d100PercentLaserPowerInWatts) {
			dPercent = 100.0;
			return false;
		}

		dPercent = (dLaserPowerInWatts - m_d0PercentLaserPowerInWatts) / (m_d100PercentLaserPowerInWatts - m_d0PercentLaserPowerInWatts) * 100.0;
		return true;

	}

	return interpolate(m_wattsToPercent, dLaserPowerInWatts, dPercent);
}

std::vector<CRTCPowerMapping::sPowerMappingKnot>& CRTCPowerMapping::getPercentToWattTable()
{
	return m_percentToWatts;
}


bool CRTCPowerMapping::mapLaserPowerFromPercentToWatts(double dLaserPowerInPercent, double& dWatts)
{
	if (m_percentToWatts.size() <= 2) {
		// No mapping available, just return linear mapping
		if (dLaserPowerInPercent < 0.0) {
			dWatts = m_d0PercentLaserPowerInWatts;
			return false;
		}
		if (dLaserPowerInPercent > 100.0) {
			dWatts = m_d100PercentLaserPowerInWatts;
			return false;
		}

		dWatts = m_d0PercentLaserPowerInWatts + (dLaserPowerInPercent / 100.0) * (m_d100PercentLaserPowerInWatts - m_d0PercentLaserPowerInWatts);
		return true;
	}

	return interpolate(m_percentToWatts, dLaserPowerInPercent, dWatts);
}


bool CRTCPowerMapping::interpolate(const std::vector<sPowerMappingKnot>& pts, double x, double& y)
{
	if (pts.size() < 2) {
		y = 0.0;
		return false;
	}

	// Below domain -> clamp
	if (x < pts.front().x) {
		y = pts.front().y;
		return false;
	}
	// Above domain -> clamp
	if (x > pts.back().x) {
		y = pts.back().y;
		return false;
	}

	// Find first knot with x_k >= x.
	auto it = std::lower_bound(pts.begin(), pts.end(), x,
		[](const sPowerMappingKnot& k, double xv) { return k.x < xv; });

	// Exact hit?
	if (nearlyEqual(it->x, x, m_dEpsilon)) {
		y = it->y;
		return true;
	}

	const sPowerMappingKnot& hi = *it;
	const sPowerMappingKnot& lo = *(it - 1);

	const double dx = hi.x - lo.x;
	if (dx <= 0.0) { // Should never happen due to validation
		y = lo.y;
		return true;
	}

	const double t = (x - lo.x) / dx;
	y = lo.y + t * (hi.y - lo.y);
	return true;
}

bool CRTCPowerMapping::nearlyEqual(double a, double b, double eps) {
	return std::abs(a - b) <= eps * std::max({ 1.0, std::abs(a), std::abs(b) });
}

void CRTCPowerMapping::buildAndValidateMappings(const std::map<double, double>& userMap)
{
	const double w0 = m_d0PercentLaserPowerInWatts;
	const double w1 = m_d100PercentLaserPowerInWatts;

	// 1) Build Watts->Percent knots, always including endpoints.
	std::vector<sPowerMappingKnot> w2p;
	w2p.reserve(userMap.size() + 2);
	w2p.push_back({ w0, 0.0 });
	for (const auto& kv : userMap) {
		const double p = kv.first;
		const double w = kv.second;

		if (w < w0 - m_dEpsilon || w > w1 + m_dEpsilon)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERPOWERMAPPING,
				"mapping watt value out of bounds: " + std::to_string(w));

		if (p < -m_dEpsilon || p > 100.0 + m_dEpsilon)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERPOWERMAPPING,
				"mapping percent value out of range: " + std::to_string(p));

		// Snap tiny out-of-range due to rounding.
		double pClamped = std::min(100.0, std::max(0.0, p));
		double wClamped = std::min(w1, std::max(w0, w));
		w2p.push_back({ wClamped, pClamped });
	}
	w2p.push_back({ w1, 100.0 });

	// 2) Sort by watts and remove (near) duplicates in x.
	std::sort(w2p.begin(), w2p.end(), [](const sPowerMappingKnot& a, const sPowerMappingKnot& b) { return a.x < b.x; });
	w2p.erase(std::unique(w2p.begin(), w2p.end(),
		[&](const sPowerMappingKnot& a, const sPowerMappingKnot& b) { return nearlyEqual(a.x, b.x, m_dEpsilon) && nearlyEqual(a.y, b.y, m_dEpsilon); }),
		w2p.end());

	// 3) Validate strict monotonicity of percent with watts.
	for (size_t i = 1; i < w2p.size(); ++i) {
		if (!(w2p[i - 1].x < w2p[i].x - m_dEpsilon)) {
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERPOWERMAPPING,
				"duplicate or non-increasing watt knot at " + std::to_string(w2p[i].x));
		}
		// "steadily increasing" -> require strictly increasing percent (better inverse).
		if (!(w2p[i - 1].y < w2p[i].y - m_dEpsilon)) {
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERPOWERMAPPING,
				"percent must be strictly increasing with watts near W=" + std::to_string(w2p[i].x));
		}
	}

	// 4) Ensure endpoints are exactly (w0,0) and (w1,100) (snap if within epsilon).
	if (!nearlyEqual(w2p.front().x, w0, m_dEpsilon) || !nearlyEqual(w2p.front().y, 0.0, m_dEpsilon)) {
		w2p.front().x = w0;  w2p.front().y = 0.0;
	}
	if (!nearlyEqual(w2p.back().x, w1, m_dEpsilon) || !nearlyEqual(w2p.back().y, 100.0, m_dEpsilon)) {
		w2p.back().x = w1;  w2p.back().y = 100.0;
	}

	// Store the forward table.
	m_wattsToPercent = std::move(w2p);

	// 5) Build the inverse table (Percent -> Watts). Because y is strictly increasing, order is preserved.
	m_percentToWatts.clear();
	m_percentToWatts.reserve(m_wattsToPercent.size());
	for (const auto& k : m_wattsToPercent)
		m_percentToWatts.push_back({ k.y, k.x });

	// Sort by percent for safety (should already be sorted).
	std::sort(m_percentToWatts.begin(), m_percentToWatts.end(),
		[](const sPowerMappingKnot& a, const sPowerMappingKnot& b) { return a.x < b.x; });

	// (Optional) sanity: check inverse domain exactly [0,100].
	if (!nearlyEqual(m_percentToWatts.front().x, 0.0, m_dEpsilon) ||
		!nearlyEqual(m_percentToWatts.back().x, 100.0, m_dEpsilon))
	{
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERPOWERMAPPING,
			"inverse mapping percent domain inconsistent");
	}
}

/*************************************************************************************************************************
 Class definition of CRTCDefocusCorrectionByPower
**************************************************************************************************************************/

CRTCDefocusCorrectionByPower::CRTCDefocusCorrectionByPower()
	: m_dEpsilon(1.0e-6)
{
}

CRTCDefocusCorrectionByPower::~CRTCDefocusCorrectionByPower()
{
}

void CRTCDefocusCorrectionByPower::setDefocusCorrectionTable(const std::map<double, double>& defocusByPowerMap)
{
	if (defocusByPowerMap.empty())
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDDEFOCUSCORRECTIONTABLE,
			"defocus correction table must not be empty");

	// Build knot table sorted by power (std::map is already sorted by key)
	std::vector<sDefocusKnot> table;
	table.reserve(defocusByPowerMap.size());

	for (const auto& kv : defocusByPowerMap) {
		double dPowerInWatts = kv.first;
		double dDefocusInMM = kv.second;

		if (dPowerInWatts < 0.0)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDDEFOCUSCORRECTIONTABLE,
				"defocus correction power value must be non-negative: " + std::to_string(dPowerInWatts));

		table.push_back({ dPowerInWatts, dDefocusInMM });
	}

	// Validate strict monotonicity of power values (x)
	for (size_t i = 1; i < table.size(); ++i) {
		if (!(table[i - 1].x < table[i].x - m_dEpsilon)) {
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDDEFOCUSCORRECTIONTABLE,
				"duplicate or non-increasing power value in defocus correction table at " + std::to_string(table[i].x) + " W");
		}
	}

	m_DefocusTable = std::move(table);
}

bool CRTCDefocusCorrectionByPower::mapPowerToDefocusOffset(double dLaserPowerInWatts, double& dDefocusOffsetInMM)
{
	if (m_DefocusTable.empty()) {
		dDefocusOffsetInMM = 0.0;
		return false;
	}

	if (m_DefocusTable.size() == 1) {
		dDefocusOffsetInMM = m_DefocusTable.front().y;
		return true;
	}

	return interpolate(m_DefocusTable, dLaserPowerInWatts, dDefocusOffsetInMM);
}

size_t CRTCDefocusCorrectionByPower::getTableSize()
{
	return m_DefocusTable.size();
}

const std::vector<CRTCDefocusCorrectionByPower::sDefocusKnot>& CRTCDefocusCorrectionByPower::getTable()
{
	return m_DefocusTable;
}

bool CRTCDefocusCorrectionByPower::interpolate(const std::vector<sDefocusKnot>& pts, double x, double& y)
{
	if (pts.size() < 2) {
		y = 0.0;
		return false;
	}

	// Below domain -> clamp to first value
	if (x < pts.front().x) {
		y = pts.front().y;
		return false;
	}
	// Above domain -> clamp to last value
	if (x > pts.back().x) {
		y = pts.back().y;
		return false;
	}

	// Find first knot with x_k >= x
	auto it = std::lower_bound(pts.begin(), pts.end(), x,
		[](const sDefocusKnot& k, double xv) { return k.x < xv; });

	// Exact hit?
	if (nearlyEqual(it->x, x, m_dEpsilon)) {
		y = it->y;
		return true;
	}

	const sDefocusKnot& hi = *it;
	const sDefocusKnot& lo = *(it - 1);

	const double dx = hi.x - lo.x;
	if (dx <= 0.0) {
		y = lo.y;
		return true;
	}

	const double t = (x - lo.x) / dx;
	y = lo.y + t * (hi.y - lo.y);
	return true;
}

bool CRTCDefocusCorrectionByPower::nearlyEqual(double a, double b, double eps)
{
	return std::abs(a - b) <= eps * std::max({ 1.0, std::abs(a), std::abs(b) });
}


CRTCContextOwnerData::CRTCContextOwnerData()
	: m_nAttributeFilterValue (0), m_OIERecordingMode (LibMCDriver_ScanLab::eOIERecordingMode::OIERecordingDisabled)
{

}

CRTCContextOwnerData::~CRTCContextOwnerData()
{

}

void CRTCContextOwnerData::getAttributeFilters(std::string& sAttributeFilterNameSpace, std::string& sAttributeFilterName, int64_t& nAttributeFilterValue)
{
	sAttributeFilterNameSpace = m_sAttributeFilterNameSpace;
	sAttributeFilterName = m_sAttributeFilterName;
	nAttributeFilterValue = m_nAttributeFilterValue;
}

void CRTCContextOwnerData::setAttributeFilters(const std::string& sAttributeFilterNameSpace, const std::string& sAttributeFilterName, const int64_t nAttributeFilterValue)
{
	m_sAttributeFilterNameSpace = sAttributeFilterNameSpace;
	m_sAttributeFilterName = sAttributeFilterName;
	m_nAttributeFilterValue = nAttributeFilterValue;
}



void CRTCContextOwnerData::setOIERecordingMode(LibMCDriver_ScanLab::eOIERecordingMode oieRecordingMode)
{
	m_OIERecordingMode = oieRecordingMode;
}

LibMCDriver_ScanLab::eOIERecordingMode CRTCContextOwnerData::getOIERecordingMode()
{
	return m_OIERecordingMode;
}

PScanLabSDK CRTCContextOwnerData::getScanLabSDK()
{
	if (m_pScanlabSDK.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANLABSDKNOTLOADED);

	return m_pScanlabSDK;
}

void CRTCContextOwnerData::setScanLabSDK(PScanLabSDK pScanLabSDK)
{
	m_pScanlabSDK = pScanLabSDK;
}


/*************************************************************************************************************************
 Class definition of CRTCContext 
**************************************************************************************************************************/

CRTCContext::CRTCContext(PRTCContextOwnerData pOwnerData, uint32_t nCardNo, bool bIsNetwork, LibMCEnv::PDriverEnvironment pDriverEnvironment)
	: m_pOwnerData(pOwnerData),
	m_CardNo (nCardNo), 
	m_dCorrectionFactor(10000.0), 
	m_dZCorrectionFactor(10000.0),
	m_dDefocusFactor (1.0),
	m_nLaserIndex (0),
	m_LaserPort(eLaserPort::Port12BitAnalog1), 
	m_pDriverEnvironment (pDriverEnvironment),
	m_OIEOperationMode (LibMCDriver_ScanLab::eOIEOperationMode::OIENotInitialized),
	m_bIsNetwork (bIsNetwork),
	m_nCurrentFreeVariable0 (0),
	m_dLaserOriginX (0.0),
	m_dLaserOriginY (0.0),
	m_dLaserFieldMinX (0.0),
	m_dLaserFieldMinY (0.0),
	m_dLaserFieldMaxX (0.0),
	m_dLaserFieldMaxY (0.0),
	m_nCurrentScanPositionX (0),
	m_nCurrentScanPositionY (0),
	m_bHasLaserField (false),
	m_b2DMarkOnTheFlyEnabled (false),
	m_dScaleXInBitsPerEncoderStep (1.0),
	m_dScaleYInBitsPerEncoderStep (1.0),
	m_bEnableOIEPIDControl (false),
	m_pModulationCallback (nullptr),
	m_pModulationCallbackUserData (nullptr),
	m_bEnableLineSubdivision (false),
	m_bMeasurementTagging (false),
	m_dLineSubdivisionThreshold (RTCCONTEXT_MAX_LINESUBDIVISIONTHRESHOLD),
	m_dLaserPulseHalfPeriodInMS(RTC_TIMINGDEFAULT_LASERPULSEHALFPERIOD),
    m_dLaserPulseLengthInMS(RTC_TIMINGDEFAULT_LASERPULSELENGTH),
    m_dStandbyPulseHalfPeriodInMS(RTC_TIMINGDEFAULT_STANDBYPULSEHALFPERIOD),
    m_dStandbyPulseLengthInMS(RTC_TIMINGDEFAULT_STANDBYPULSELENGTH),
	m_nMicrovectorPowerCacheDACValue (RTCCONTEXT_INVALIDMICROVECTORPOWERCACHE),
	m_nMicrovectorPowerCachePulseHalfPeriodInBits (0xffffffffUL),
	m_nMicrovectorPowerCachePulseLengthInBits (0xffffffffUL),
	m_nMicrovectorPowerCommandsWritten (0),
	m_nConfiguredListSizeA (0),
	m_nConfiguredListSizeB (0),
	m_nCurrentStartListIndex (1),
	m_nCurrentStartListPosition (0),
	m_bMicrovectorStreamingEnabled (false),
	m_nMicrovectorStreamMinLayerSize (RTCCONTEXT_MICROVECTORSTREAM_MINLAYERSIZE),
	m_dMicrovectorStreamPrebufferFraction (RTCCONTEXT_MICROVECTORSTREAM_PREBUFFERFRACTION),
	m_bMicrovectorListSwitchingEnabled (false),
	m_nMicrovectorListCapacityLimit (0),
	m_nMicrovectorSegmentTailReserve (RTCCONTEXT_LISTSWITCH_TAILRESERVE),
	m_nCurrentOpenListIndex (1),
	m_nSegmentsClosed (0),
	m_bListChangeArmed (false),
	m_bPendingExplicitStart (false),
	m_nMaxSegmentVectors (0),
	m_nListSwitchFallbackCount (0),
	m_nLastLayerSegmentCount (0),
	m_nLastLayerFallbackCount (0),
	m_nLastLayerMinMargin (0),
	m_nLastLayerMaxWaitInMS (0)


{
	if (pOwnerData.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	m_pMicrovectorStreamExecutionStarted = std::make_shared<std::atomic<bool>> (false);
	m_pMicrovectorStreamDownloadActive = std::make_shared<std::atomic<bool>> (false);

	m_pScanLabSDK = pOwnerData->getScanLabSDK();
	if (m_pScanLabSDK.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	m_pPowerMapping = std::make_shared<CRTCPowerMapping>();
	m_LaserPowerPolicy = eLaserPowerPolicy::Clamp;
	m_pJumpFilter = std::make_shared<CRTCJumpFilter>();
	m_dPowerRampStepLengthInMM = RTCPOWERRAMP_DEFAULT_STEPLENGTH;
	m_PowerRampSubdivision = ePowerRampSubdivision::OnPowerChange;
	m_dPowerRampToleranceInWatts = RTCPOWERRAMP_DEFAULT_TOLERANCEINWATTS;

	if (pDriverEnvironment.get () == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
	if (nCardNo == 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	m_pScanLabSDK->n_reset_error(m_CardNo, 0xffffffff);

	m_pMeasurementTagMap = std::make_shared<CRTCMeasurementTagMapInstance>();
	m_CurrentMeasurementTagInfo.m_PartID = 0;
	m_CurrentMeasurementTagInfo.m_ProfileID = 0;
	m_CurrentMeasurementTagInfo.m_SegmentID = 0;
	m_CurrentMeasurementTagInfo.m_VectorID = 0;

}

CRTCContext::~CRTCContext()
{
	if (m_pScanLabSDK.get() != nullptr) {
		m_pScanLabSDK->release_rtc(m_CardNo);
		m_CardNo = 0;
	}
}

void CRTCContext::loadFirmwareEx(PScanLabSDK pSDK, uint32_t nCardNo, const LibMCDriver_ScanLab_uint64 nFirmwareDataBufferSize, const LibMCDriver_ScanLab_uint8* pFirmwareDataBuffer, const LibMCDriver_ScanLab_uint64 nFPGADataBufferSize, const LibMCDriver_ScanLab_uint8* pFPGADataBuffer, const LibMCDriver_ScanLab_uint64 nAuxiliaryDataBufferSize, const LibMCDriver_ScanLab_uint8* pAuxiliaryDataBuffer, bool bIsNetwork, LibMCEnv::PDriverEnvironment pDriverEnvironment)
{
	if (pSDK.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
	if (pDriverEnvironment.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	// RTC6 Software Package >= 1.23.0 (DLL 653) replaces RTC6RBF.rbf by RTC6RBF_CEBA[2|4].rbf and
	// supports path "::", which extracts version-matched program files directly from the RTC6 DLL.
	if (pSDK->get_dll_version() >= 653) {
		uint32_t nErrorCode = pSDK->n_load_program_file(nCardNo, "::");
		if (nErrorCode != 0)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTLOADPROGRAMFILE, "could not load program file: #" + std::to_string(nErrorCode));

		return;
	}

	auto pWorkingDirectory = pDriverEnvironment->CreateWorkingDirectory();

	std::string sFirmwareName;
	if (bIsNetwork) {
		sFirmwareName = "RTC6ETH.out";
	}
	else {
		sFirmwareName = "RTC6OUT.out";
	}

	auto pFirmwareFile = pWorkingDirectory->StoreCustomData(sFirmwareName, LibMCEnv::CInputVector<uint8_t>(pFirmwareDataBuffer, nFirmwareDataBufferSize));
	auto pFPGAFile = pWorkingDirectory->StoreCustomData("RTC6RBF.rbf", LibMCEnv::CInputVector<uint8_t>(pFPGADataBuffer, nFPGADataBufferSize));
	auto pAuxiliaryFile = pWorkingDirectory->StoreCustomData("RTC6DAT.dat", LibMCEnv::CInputVector<uint8_t>(pAuxiliaryDataBuffer, nAuxiliaryDataBufferSize));

	// TODO: Convert to ANSI
	uint32_t nErrorCode = pSDK->n_load_program_file(nCardNo, pWorkingDirectory->GetAbsoluteFilePath().c_str());

	pFirmwareFile = nullptr;
	pFPGAFile = nullptr;
	pAuxiliaryFile = nullptr;

	pWorkingDirectory->CleanUp();

	if (nErrorCode != 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTLOADPROGRAMFILE, "could not load program file: #" + std::to_string(nErrorCode));


}

void CRTCContext::setCommunicationTimeoutsEx(PScanLabSDK pSDK, uint32_t nCardNo, const LibMCDriver_ScanLab_double dInitialTimeout, const LibMCDriver_ScanLab_double dMaxTimeout, const LibMCDriver_ScanLab_double dMultiplier)
{
	if (pSDK.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	double dOldInitialTimeout = 0.0;
	double dOldMaxTimeout = 0.0;
	double dOldMultiplier = 0.0;
	uint32_t nOldMode = 0;

	// Turn on high performance mode...
	pSDK->n_eth_set_high_performance_mode(nCardNo, 1);

	// Set Timeouts, but keep old mode
	pSDK->n_eth_get_com_timeouts_auto(nCardNo, &dOldInitialTimeout, &dOldMaxTimeout, &dOldMultiplier, &nOldMode);
	pSDK->n_eth_set_com_timeouts_auto(nCardNo, dInitialTimeout, dMaxTimeout, dMultiplier, nOldMode);
}


std::string CRTCContext::GetIPAddress()
{
	return m_sIPAddress;
}

std::string CRTCContext::GetNetmask()
{
	return m_sNetmask;
}

void CRTCContext::setIPAddress(const std::string& sIPAddress, const std::string& sNetmask)
{
	m_sIPAddress = sIPAddress;
	m_sNetmask = sNetmask;
}

// setLaserIndex should not be exposed via API
void CRTCContext::setLaserIndex(const uint32_t nLaserIndex)
{
	m_nLaserIndex = nLaserIndex;
}


void CRTCContext::LoadFirmware(const LibMCDriver_ScanLab_uint64 nFirmwareDataBufferSize, const LibMCDriver_ScanLab_uint8* pFirmwareDataBuffer, const LibMCDriver_ScanLab_uint64 nFPGADataBufferSize, const LibMCDriver_ScanLab_uint8* pFPGADataBuffer, const LibMCDriver_ScanLab_uint64 nAuxiliaryDataBufferSize, const LibMCDriver_ScanLab_uint8* pAuxiliaryDataBuffer)
{
	loadFirmwareEx(m_pScanLabSDK, m_CardNo, nFirmwareDataBufferSize, pFirmwareDataBuffer, nFPGADataBufferSize, pFPGADataBuffer, nAuxiliaryDataBufferSize, pAuxiliaryDataBuffer, m_bIsNetwork, m_pDriverEnvironment);
}

void CRTCContext::LoadCorrectionFile(const LibMCDriver_ScanLab_uint64 nCorrectionFileBufferSize, const LibMCDriver_ScanLab_uint8* pCorrectionFileBuffer, const LibMCDriver_ScanLab_uint32 nTableNumber, const LibMCDriver_ScanLab_uint32 nDimension)
{

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	auto pWorkingDirectory = m_pDriverEnvironment->CreateWorkingDirectory();

	auto pCorrectionFile = pWorkingDirectory->StoreCustomData("cor.ct5", LibMCEnv::CInputVector<uint8_t>(pCorrectionFileBuffer, nCorrectionFileBufferSize));

	// TODO: Convert to ANSI
	uint32_t nErrorCode = m_pScanLabSDK->n_load_correction_file(m_CardNo, pCorrectionFile->GetAbsoluteFileName ().c_str(), nTableNumber, nDimension);

	pCorrectionFile = nullptr;
	pWorkingDirectory->CleanUp();

	if (nErrorCode != 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTLOADCORRECTIONFILE, "Could not load correction file #" + std::to_string (nErrorCode));

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

}


void CRTCContext::SelectCorrectionTable(const LibMCDriver_ScanLab_uint32 nTableNumberHeadA, const LibMCDriver_ScanLab_uint32 nTableNumberHeadB)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_select_cor_table(m_CardNo, nTableNumberHeadA, nTableNumberHeadB);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	double dCorrectionFactor = m_pScanLabSDK->n_get_table_para(m_CardNo, nTableNumberHeadA, 1);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
	if (dCorrectionFactor > 0.0) {
		// For RTC6 both correction factors are equal, for RTC 5, there is a factor of 16
		m_dCorrectionFactor = dCorrectionFactor;
		m_dZCorrectionFactor = dCorrectionFactor;
	}

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

}

void CRTCContext::SetCorrectionFactors(const LibMCDriver_ScanLab_double dCorrectionFactorXY, const LibMCDriver_ScanLab_double dCorrectionFactorZ)
{
	if (dCorrectionFactorXY > 0.0)
		m_dCorrectionFactor = dCorrectionFactorXY;
	else
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDCORRECTIONFACTOR);

	if (dCorrectionFactorZ > 0.0)
		m_dZCorrectionFactor = dCorrectionFactorZ;
	else
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDCORRECTIONFACTOR);
}

void CRTCContext::ConfigureLists(const LibMCDriver_ScanLab_uint32 nSizeListA, const LibMCDriver_ScanLab_uint32 nSizeListB)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_config_list(m_CardNo, nSizeListA, nSizeListB);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	m_nConfiguredListSizeA = nSizeListA;
	m_nConfiguredListSizeB = nSizeListB;
}

void CRTCContext::SetLaserMode(const LibMCDriver_ScanLab::eLaserMode eLaserMode, const LibMCDriver_ScanLab::eLaserPort eLaserPort)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_set_laser_mode(m_CardNo, (uint32_t)eLaserMode);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	m_LaserPort = eLaserPort;
}

void CRTCContext::DisableAutoLaserControl()
{
	m_pScanLabSDK->n_set_auto_laser_control(m_CardNo, 0, 0, 0, 0, 0);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
}

void CRTCContext::SetLaserControlParameters(const bool DisableLaser, const bool bFinishLaserPulseAfterOn, const bool bPhaseShiftOfLaserSignal, const bool bLaserOnSignalLowActive, const bool bLaserHalfSignalsLowActive, const bool bSetDigitalInOneHighActive, const bool bOutputSynchronizationActive)
{
	uint32_t bitmode = 0;
	if (bFinishLaserPulseAfterOn)
		bitmode |= (1UL << 0);
	if (bPhaseShiftOfLaserSignal)
		bitmode |= (1UL << 1);
	if (DisableLaser)
		bitmode |= (1UL << 2);
	if (bLaserOnSignalLowActive)
		bitmode |= (1UL << 3);
	if (bLaserHalfSignalsLowActive)
		bitmode |= (1UL << 4);
	if (bSetDigitalInOneHighActive)
		bitmode |= (1UL << 5);
	if (bOutputSynchronizationActive)
		bitmode |= (1UL << 6);

	m_pScanLabSDK->n_set_laser_control(m_CardNo, bitmode);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
}

void CRTCContext::SetLaserPulsesInBits(const LibMCDriver_ScanLab_uint32 nHalfPeriod, const LibMCDriver_ScanLab_uint32 nPulseLength)
{
	m_pScanLabSDK->n_set_laser_pulses_ctrl(m_CardNo, nHalfPeriod, nPulseLength);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	m_dLaserPulseHalfPeriodInMS = nHalfPeriod / 64.0;
	m_dLaserPulseLengthInMS = nPulseLength / 64.0;
}

void CRTCContext::SetLaserPulsesInMicroSeconds(const LibMCDriver_ScanLab_double dHalfPeriod, const LibMCDriver_ScanLab_double dPulseLength)
{
	double HalfPeriodBits = round(dHalfPeriod * 64.0);
	double PulseLengthBits = round(dPulseLength * 64.0);

	if ((HalfPeriodBits < 1) || (HalfPeriodBits >= (double)(1UL << 31)))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
	if ((PulseLengthBits < 1) || (PulseLengthBits >= (double)(1UL << 31)))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
	if (PulseLengthBits > 2 * HalfPeriodBits)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	SetLaserPulsesInBits((uint32_t)HalfPeriodBits, (uint32_t)PulseLengthBits);
}

void CRTCContext::SetStandbyInBits(const LibMCDriver_ScanLab_uint32 nHalfPeriod, const LibMCDriver_ScanLab_uint32 nPulseLength)
{
	if (nPulseLength > 2 * nHalfPeriod)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_PULSELENGTHEXCEEDSCONTROLPERIOD);

	m_pScanLabSDK->n_set_standby(m_CardNo, nHalfPeriod, nPulseLength);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	m_dStandbyPulseHalfPeriodInMS = nHalfPeriod / 64.0;
	m_dStandbyPulseLengthInMS = nPulseLength / 64.0;
}

void CRTCContext::SetStandbyInMicroSeconds(const LibMCDriver_ScanLab_double dHalfPeriod, const LibMCDriver_ScanLab_double dPulseLength)
{
	double HalfPeriodBits = round(dHalfPeriod * 64.0);
	double PulseLengthBits = round(dPulseLength * 64.0);

	if ((HalfPeriodBits < 0) || (HalfPeriodBits >= (double)(1UL << 31)))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
	if ((PulseLengthBits < 0) || (PulseLengthBits >= (double)(1UL << 31)))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);
	if (PulseLengthBits > 2 * HalfPeriodBits)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_PULSELENGTHEXCEEDSCONTROLPERIOD);

	SetStandbyInBits((uint32_t)HalfPeriodBits, (uint32_t)PulseLengthBits);
}

void CRTCContext::GetLaserPulsesInBits(LibMCDriver_ScanLab_uint32& nHalfPeriod, LibMCDriver_ScanLab_uint32& nPulseLength)
{
	nHalfPeriod = (uint32_t)round(m_dLaserPulseHalfPeriodInMS * 64.0);
	nPulseLength = (uint32_t)round(m_dLaserPulseLengthInMS * 64.0);
}

void CRTCContext::GetLaserPulsesInMicroSeconds(LibMCDriver_ScanLab_double& dHalfPeriod, LibMCDriver_ScanLab_double& dPulseLength)
{
	dHalfPeriod = m_dLaserPulseHalfPeriodInMS;
	dPulseLength = m_dLaserPulseLengthInMS;
}

void CRTCContext::GetStandbyInBits(LibMCDriver_ScanLab_uint32& nHalfPeriod, LibMCDriver_ScanLab_uint32& nPulseLength)
{
	nHalfPeriod = (uint32_t)round(m_dStandbyPulseHalfPeriodInMS * 64.0);
	nPulseLength = (uint32_t)round(m_dStandbyPulseLengthInMS * 64.0);

}

void CRTCContext::GetStandbyInMicroSeconds(LibMCDriver_ScanLab_double& dHalfPeriod, LibMCDriver_ScanLab_double& dPulseLength)
{
	dHalfPeriod = m_dStandbyPulseHalfPeriodInMS;
	dPulseLength = m_dStandbyPulseLengthInMS;
}

void CRTCContext::writeLaserTimingsToCard()
{
	SetLaserPulsesInMicroSeconds(m_dLaserPulseHalfPeriodInMS, m_dLaserPulseLengthInMS);
	SetStandbyInMicroSeconds(m_dStandbyPulseHalfPeriodInMS, m_dStandbyPulseLengthInMS);
}



LibMCDriver_ScanLab_uint32 CRTCContext::GetSerialNumber()
{
	uint32_t serialNo = m_pScanLabSDK->n_get_serial_number(m_CardNo);
	return serialNo;
}

LibMCDriver_ScanLab_uint32 CRTCContext::GetLaserIndex()
{
	return m_nLaserIndex;
}

void CRTCContext::SetStartList(const LibMCDriver_ScanLab_uint32 nListIndex, const LibMCDriver_ScanLab_uint32 nPosition)
{
	// The list change armed for the last segment of a list-switched layer is still flagged here.
	// It has fired if that layer ran to its end, but not if the card was stopped in the segment
	// before the last one, and stop_execution is not documented to cancel it (manual p. 383).
	// Consume it before the new list is loaded, otherwise it could fire at this layer's first
	// set_end_of_list and jump into stale list memory. After a layer that ran to its end this only
	// executes an empty list.
	if (m_bListChangeArmed) {
		m_pDriverEnvironment->LogMessage("List switching: consuming the list change armed for the last segment of the previous layer before the new list is loaded.");
		drainPendingListChange();
	}

	m_pScanLabSDK->n_set_start_list_pos(m_CardNo, nListIndex, nPosition);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	// A new list build begins: any pending "execution already started by streaming" state
	// belongs to the previous layer. Also remember where this list starts, because the
	// streaming path has to start execution from here (prologue included).
	m_pMicrovectorStreamExecutionStarted->store(false);
	m_nCurrentStartListIndex = nListIndex;
	m_nCurrentStartListPosition = nPosition;

	// A stepwise download that was never completed or aborted belongs to a layer that was
	// interrupted outside the driver's own paths. Its list is not running anymore (a new list is
	// being built), so only the bookkeeping is dropped.
	if ((m_StreamSession.eState == eMicrovectorStreamState::Writing) || (m_StreamSession.eState == eMicrovectorStreamState::WaitingForList))
		m_pDriverEnvironment->LogWarning("Microvector streaming: the previous layer's download session was still open, dropping it.");
	m_pMicrovectorStreamDownloadActive->store(false);
	resetMicrovectorStreamSession();

	resetListSwitchingLayerState();

	m_CurrentMeasurementTagInfo.m_PartID = 0;
	m_CurrentMeasurementTagInfo.m_ProfileID = 0;
	m_CurrentMeasurementTagInfo.m_SegmentID = 0;
	m_CurrentMeasurementTagInfo.m_VectorID = 0;
}

void CRTCContext::SetEndOfList()
{
	m_pScanLabSDK->n_set_end_of_list(m_CardNo);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
}

void CRTCContext::ExecuteList(const LibMCDriver_ScanLab_uint32 nListIndex, const LibMCDriver_ScanLab_uint32 nPosition)
{
	// If AddMicrovectorMovement already started this list in streaming mode, the list is
	// running right now - a second n_execute_list_pos would fail with RTC6_BUSY (manual
	// p. 447). Consume the flag and skip the duplicate execution request.
	if (m_pMicrovectorStreamExecutionStarted->exchange(false)) {
		m_pDriverEnvironment->LogMessage("ExecuteList skipped: list execution was already started by the streamed microvector download.");
		return;
	}

	m_pScanLabSDK->n_execute_list_pos(m_CardNo, nListIndex, nPosition);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
}

void CRTCContext::SetAutoChangePos(const LibMCDriver_ScanLab_uint32 nPosition)
{
	m_pScanLabSDK->n_auto_change_pos(m_CardNo, nPosition);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
}

void CRTCContext::SetDefocusFactor(const LibMCDriver_ScanLab_double dValue)
{
	m_dDefocusFactor = dValue;
}

LibMCDriver_ScanLab_double CRTCContext::GetDefocusFactor()
{
	return m_dDefocusFactor;
}


void CRTCContext::SetDelays(const LibMCDriver_ScanLab_uint32 nMarkDelay, const LibMCDriver_ScanLab_uint32 nJumpDelay, const LibMCDriver_ScanLab_uint32 nPolygonDelay)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	if ((nMarkDelay % 10) != 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DELAYSMUSTBEMULTIPLEOF10);
	if ((nJumpDelay % 10) != 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DELAYSMUSTBEMULTIPLEOF10);
	if ((nPolygonDelay % 10) != 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DELAYSMUSTBEMULTIPLEOF10);

	uint32_t MarkInBits = nMarkDelay / 10;
	uint32_t JumpInBits = nJumpDelay / 10;
	uint32_t PolygonInBits = nPolygonDelay / 10;

	m_pScanLabSDK->n_set_scanner_delays(m_CardNo, JumpInBits, MarkInBits, PolygonInBits);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

}

void CRTCContext::SetLaserDelaysInMicroseconds(const LibMCDriver_ScanLab_double dLaserOnDelay, const LibMCDriver_ScanLab_double dLaserOffDelay)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	double LaserOnDelayBits = round(dLaserOnDelay * 64.0);
	double LaserOffDelayBits = round(dLaserOffDelay * 64.0);

	if ((LaserOnDelayBits <= - (double)(1LL << 31)) || (LaserOnDelayBits >= (double)(1LL << 31)))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERDELAY);
	if ((LaserOffDelayBits <= - (double)(1LL << 31)) || (LaserOffDelayBits >= (double)(1LL << 31)))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERDELAY);

	SetLaserDelaysInBits((int32_t)LaserOnDelayBits, (int32_t)LaserOffDelayBits);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

}

void CRTCContext::SetLaserDelaysInBits(const LibMCDriver_ScanLab_int32 nLaserOnDelay, const LibMCDriver_ScanLab_int32 nLaserOffDelay)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_set_laser_delays(m_CardNo, nLaserOnDelay, nLaserOffDelay);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

}


void CRTCContext::writeJumpSpeed(float jumpSpeedinMMPerSecond)
{
	double dBitsPerMM = m_dCorrectionFactor;

	double dJumpSpeedInMMPerMilliSecond = (double)jumpSpeedinMMPerSecond / 1000.0;
	double dJumpSpeedInBits = dJumpSpeedInMMPerMilliSecond * dBitsPerMM;
	m_pScanLabSDK->n_set_jump_speed(m_CardNo, dJumpSpeedInBits);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
}

void CRTCContext::writeMarkSpeed(float markSpeedinMMPerSecond)
{
	double dBitsPerMM = m_dCorrectionFactor;

	double dMarkSpeedInMMPerMilliSecond = (double)markSpeedinMMPerSecond / 1000.0;
	double dMarkSpeedInBits = dMarkSpeedInMMPerMilliSecond * dBitsPerMM;
	m_pScanLabSDK->n_set_mark_speed(m_CardNo, dMarkSpeedInBits);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
}

void CRTCContext::invalidateMicrovectorPowerCache()
{
	m_nMicrovectorPowerCacheDACValue = RTCCONTEXT_INVALIDMICROVECTORPOWERCACHE;
	m_nMicrovectorPowerCachePulseHalfPeriodInBits = 0xffffffffUL;
	m_nMicrovectorPowerCachePulseLengthInBits = 0xffffffffUL;
}

void CRTCContext::writePower(double dPowerInPercent, bool bOIEPIDControlFlag, bool bUseMicrovectorPowerCache, bool bCheckError)
{

	double dClippedPowerFactor = dPowerInPercent / 100.0f;
	if (dClippedPowerFactor > 1.0f)
		dClippedPowerFactor = 1.0f;
	if (dClippedPowerFactor < 0.0f)
		dClippedPowerFactor = 0.0f;

	int32_t digitalPowerValue = 0;


	if (bOIEPIDControlFlag) {

		switch (m_LaserPort) {
		case eLaserPort::Port16bitDigital:
			digitalPowerValue = (int32_t)round(dClippedPowerFactor * 65535.0);
			//nPortIndex = 6;  See set_auto_laser_control in SDK documentation
			m_pScanLabSDK->n_set_multi_mcbsp_in_list(m_CardNo, 6, digitalPowerValue, 1);
			break;
		case eLaserPort::Port8bitDigital:
			digitalPowerValue = (int32_t)round(dClippedPowerFactor * 255.0);
			//nPortIndex = 3;  See set_auto_laser_control in SDK documentation
			m_pScanLabSDK->n_set_multi_mcbsp_in_list(m_CardNo, 3, digitalPowerValue, 1);
			break;
		case eLaserPort::Port12BitAnalog1:
			digitalPowerValue = (int32_t)round(dClippedPowerFactor * 4095.0);
			//nPortIndex = 1; // See set_auto_laser_control in SDK documentation
			m_pScanLabSDK->n_set_multi_mcbsp_in_list(m_CardNo, 1, digitalPowerValue, 1);
			break;
		case eLaserPort::Port12BitAnalog2:
			digitalPowerValue = (int32_t)round(dClippedPowerFactor * 4095.0);
			//nPortIndex = 2; // See set_auto_laser_control in SDK documentation
			m_pScanLabSDK->n_set_multi_mcbsp_in_list(m_CardNo, 2, digitalPowerValue, 1);
			break;
		case eLaserPort::Port12BitAnalog1andAnalog2:
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_MULTIPLELASERPORTSNOTCOMPATIBLEWITHPID);
		case eLaserPort::LaserPulseModulation:
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_PULSELENGTHCONTROLNOTSUPPORTEDBYOIE);
		}

		// Deliberately NOT deduplicated: n_set_multi_mcbsp_in_list is not an output latch but a
		// telegram queued into the sample stream towards the OIE. The OIE PID loop consumes these
		// as a stream, so suppressing "unchanged" samples would change both the count and the
		// cadence of what it receives and desynchronise the controller and the recording alignment.

		if (bCheckError)
			m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);


	}
	else {

		if (m_LaserPort == eLaserPort::LaserPulseModulation) {

			uint32_t nHalfPeriodInBits = 0;
			uint32_t nPulseLength = 0;
			quantizePulseModulationPower(dClippedPowerFactor, nHalfPeriodInBits, nPulseLength);

			if (bUseMicrovectorPowerCache
				&& (nHalfPeriodInBits == m_nMicrovectorPowerCachePulseHalfPeriodInBits)
				&& (nPulseLength == m_nMicrovectorPowerCachePulseLengthInBits))
				return;

			m_pScanLabSDK->n_set_laser_pulses(m_CardNo, nHalfPeriodInBits, nPulseLength);

			if (bUseMicrovectorPowerCache) {
				m_nMicrovectorPowerCachePulseHalfPeriodInBits = nHalfPeriodInBits;
				m_nMicrovectorPowerCachePulseLengthInBits = nPulseLength;
				m_nMicrovectorPowerCommandsWritten++;
			}

		}
		else {

			digitalPowerValue = quantizeDigitalPowerValue(dClippedPowerFactor);

			if (bUseMicrovectorPowerCache && (digitalPowerValue == m_nMicrovectorPowerCacheDACValue))
				return;

			uint32_t nPowerCommandsWritten = 0;
			switch (m_LaserPort) {
			case eLaserPort::Port16bitDigital:
				//nPortIndex = 3;  See set_laser_power in SDK documentation
				m_pScanLabSDK->n_set_laser_power(m_CardNo, 3, digitalPowerValue);
				nPowerCommandsWritten = 1;
				break;
			case eLaserPort::Port8bitDigital:
				//nPortIndex = 2; See set_laser_power in SDK documentation
				m_pScanLabSDK->n_set_laser_power(m_CardNo, 2, digitalPowerValue);
				nPowerCommandsWritten = 1;
				break;
			case eLaserPort::Port12BitAnalog1:
				//nPortIndex = 0;  See set_laser_power in SDK documentation
				m_pScanLabSDK->n_set_laser_power(m_CardNo, 0, digitalPowerValue);
				nPowerCommandsWritten = 1;
				break;
			case eLaserPort::Port12BitAnalog2:
				//nPortIndex = 1; // See set_laser_power in SDK documentation
				m_pScanLabSDK->n_set_laser_power(m_CardNo, 1, digitalPowerValue);
				nPowerCommandsWritten = 1;
				break;
			case eLaserPort::Port12BitAnalog1andAnalog2:
				m_pScanLabSDK->n_set_laser_power(m_CardNo, 0, digitalPowerValue);
				m_pScanLabSDK->n_set_laser_power(m_CardNo, 1, digitalPowerValue);
				nPowerCommandsWritten = 2;
				break;
			default:
				break;
			}

			if (bUseMicrovectorPowerCache) {
				m_nMicrovectorPowerCacheDACValue = digitalPowerValue;
				m_nMicrovectorPowerCommandsWritten += nPowerCommandsWritten;
			}

		}

		if (bCheckError)
			m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

		/*

RTC5 Compatibility mode:

switch (m_LaserPort) {
case eLaserPort::Port16bitDigital:
	digitalPowerValue = (int)round(fClippedPowerFactor * 65535.0);
	// m_pScanLabSDK->n_write_io_port_list(m_CardNo, digitalPowerValue);
	break;
case eLaserPort::Port8bitDigital:
	digitalPowerValue = (int)round(fClippedPowerFactor * 255.0);
	m_pScanLabSDK->n_write_8bit_port_list(m_CardNo, digitalPowerValue);
	break;
case eLaserPort::Port12BitAnalog1:
	digitalPowerValue = (int)round(fClippedPowerFactor * 4095.0);
	m_pScanLabSDK->n_write_da_1_list(m_CardNo, digitalPowerValue);
	break;
case eLaserPort::Port12BitAnalog2:
	digitalPowerValue = (int)round(fClippedPowerFactor * 4095.0);
	m_pScanLabSDK->n_write_da_2_list(m_CardNo, digitalPowerValue);
	break;

} */

	}
}


void CRTCContext::writeSpeeds(const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, bool bOIEPIDControlFlag)
{

	writeMarkSpeed(fMarkSpeed);
	writeJumpSpeed(fJumpSpeed);
	writePower(fPower, bOIEPIDControlFlag, false);



}

void CRTCContext::jumpAbsoluteEx(double dTargetXInMM, double dTargetYInMM)
{
	double dTargetXInUnits = round((dTargetXInMM - m_dLaserOriginX) * m_dCorrectionFactor);
	double dTargetYInUnits = round((dTargetYInMM - m_dLaserOriginY) * m_dCorrectionFactor);

	int32_t nTargetX = (int32_t)dTargetXInUnits;
	int32_t nTargetY = (int32_t)dTargetYInUnits;

	if (m_pJumpFilter->jumpIsNeeded(m_nCurrentScanPositionX, m_nCurrentScanPositionY, nTargetX, nTargetY, m_dCorrectionFactor)) {
		m_pScanLabSDK->n_jump_abs(m_CardNo, nTargetX, nTargetY);
		m_nCurrentScanPositionX = nTargetX;
		m_nCurrentScanPositionY = nTargetY;
	}

	// Do not check error because that creates timing issues..
	// m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

}

void CRTCContext::markAbsoluteEx(double dStartXInMM, double dStartYInMM, double dTargetXInMM, double dTargetYInMM, double dLaserPowerInPercent, bool bOIEControlFlag)
{
	int32_t nSubdivisionCount = 1;
	double dDeltaX = dTargetXInMM - dStartXInMM;
	double dDeltaY = dTargetYInMM - dStartYInMM;

	int32_t nModulationType = 0; // TODO

	if (m_bEnableLineSubdivision) {
		double dLen = sqrt(dDeltaX * dDeltaX + dDeltaY * dDeltaY);
		if (dLen > RTCCONTEXT_MIN_LINESUBDIVISIONTHRESHOLD) {
			nSubdivisionCount = (int32_t) ceil(dLen / m_dLineSubdivisionThreshold);
			dDeltaX /= nSubdivisionCount;
			dDeltaY /= nSubdivisionCount;
		}
	}

	double dOldX = dStartXInMM;
	double dOldY = dStartYInMM;

	for (int32_t nSubdivisionIndex = 1; nSubdivisionIndex <= nSubdivisionCount; nSubdivisionIndex++) {

		double dMarkToX = dStartXInMM + nSubdivisionIndex * dDeltaX;
		double dMarkToY = dStartYInMM + nSubdivisionIndex * dDeltaY;

		double dTargetXInUnits = round((dMarkToX - m_dLaserOriginX) * m_dCorrectionFactor);
		double dTargetYInUnits = round((dMarkToY - m_dLaserOriginY) * m_dCorrectionFactor);

		if (m_pModulationCallback != nullptr) {
			double dNewPowerInPercent = dLaserPowerInPercent;
			m_pModulationCallback(dOldX, dOldY, dMarkToX, dMarkToY, dLaserPowerInPercent, nModulationType, m_pModulationCallbackUserData, &dNewPowerInPercent);
			writePower(dNewPowerInPercent, bOIEControlFlag, false);
		}

		int32_t nTargetX = (int32_t)dTargetXInUnits;
		int32_t nTargetY = (int32_t)dTargetYInUnits;
		m_pScanLabSDK->n_mark_abs(m_CardNo, nTargetX, nTargetY);
		m_nCurrentScanPositionX = nTargetX;
		m_nCurrentScanPositionY = nTargetY;

		//m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
		
		dOldX = dMarkToX;
		dOldY = dMarkToY;
	}


}

void CRTCContext::DrawPolyline(const LibMCDriver_ScanLab_uint64 nPointsBufferSize, const LibMCDriver_ScanLab::sPoint2D* pPointsBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue)
{
	DrawPolylineOIE(nPointsBufferSize, pPointsBuffer, fMarkSpeed, fJumpSpeed, fPower, fZValue, 0);
}

void CRTCContext::DrawPolylineOIE(const LibMCDriver_ScanLab_uint64 nPointsBufferSize, const LibMCDriver_ScanLab::sPoint2D* pPointsBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue, const uint32_t nOIEPIDControlIndex)
{
	drawPolylineEx(nPointsBufferSize, pPointsBuffer, fMarkSpeed, fJumpSpeed, fPower, fZValue, nOIEPIDControlIndex, nullptr);
}

void CRTCContext::DrawHatchesOIE(const LibMCDriver_ScanLab_uint64 nHatchesBufferSize, const LibMCDriver_ScanLab::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue, const uint32_t nOIEPIDControlIndex)
{
	drawHatchesEx(nHatchesBufferSize, pHatchesBuffer, fMarkSpeed, fJumpSpeed, fPower, fZValue, nOIEPIDControlIndex, nullptr);
}

void CRTCContext::writeDefocusForPower(const LibMCDriver_ScanLab_single fZValue, const LibMCDriver_ScanLab_single fPowerInPercent)
{
	// Z Plane - apply optional defocus correction based on laser power
	double dEffectiveZValue = (double)fZValue;
	if (m_pDefocusCorrectionByPower != nullptr) {
		double dPowerInWatts = 0.0;
		m_pPowerMapping->mapLaserPowerFromPercentToWatts((double)fPowerInPercent, dPowerInWatts);
		double dDefocusOffset = 0.0;
		m_pDefocusCorrectionByPower->mapPowerToDefocusOffset(dPowerInWatts, dDefocusOffset);
		dEffectiveZValue += dDefocusOffset;
	}
	double defocusZ = round(dEffectiveZValue * m_dZCorrectionFactor * m_dDefocusFactor);
	int intDefocusZ = (int)defocusZ;
	m_pScanLabSDK->n_set_defocus_list(m_CardNo, intDefocusZ);
}

void CRTCContext::drawPolylineEx(const LibMCDriver_ScanLab_uint64 nPointsBufferSize, const LibMCDriver_ScanLab::sPoint2D* pPointsBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue, const uint32_t nOIEPIDControlIndex, const double* pLinePowersInPercent)
{

	if (!pPointsBuffer)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	if (nPointsBufferSize == 0)
		return;

	bool bOIEControlFlag = (nOIEPIDControlIndex != 0);
	writeSpeeds(fMarkSpeed, fJumpSpeed, fPower, bOIEControlFlag);

	// The defocus correction stays at the nominal power of the segment.
	writeDefocusForPower(fZValue, fPower);

	const sPoint2D* pPoint = pPointsBuffer;
	jumpAbsoluteEx(pPoint->m_X, pPoint->m_Y);
	auto pPrevPoint = pPoint;

	if (bOIEControlFlag)
		SetOIEPIDMode(nOIEPIDControlIndex);

	double dCurrentPowerInPercent = (double)fPower;

	for (uint64_t index = 1; index < nPointsBufferSize; index++) {
		pPoint++;

		sendOIEMeasurementTag((uint32_t)index);

		if (pLinePowersInPercent != nullptr) {
			double dLinePowerInPercent = pLinePowersInPercent[index - 1];
			if (dLinePowerInPercent != dCurrentPowerInPercent) {
				writePower(dLinePowerInPercent, bOIEControlFlag, false, false);
				dCurrentPowerInPercent = dLinePowerInPercent;
			}
		}

		markAbsoluteEx(pPrevPoint->m_X, pPrevPoint->m_Y, pPoint->m_X, pPoint->m_Y, dCurrentPowerInPercent, bOIEControlFlag);
		pPrevPoint = pPoint;

	}

	// Power writes inside the segment skip the error query, see writePower.
	if (pLinePowersInPercent != nullptr)
		m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::drawHatchesEx(const LibMCDriver_ScanLab_uint64 nHatchesBufferSize, const LibMCDriver_ScanLab::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue, const uint32_t nOIEPIDControlIndex, const CRTCPowerRampList* pPowerRamps)
{
	if (!pHatchesBuffer)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	if (nHatchesBufferSize == 0)
		return;

	if ((pPowerRamps != nullptr) && (pPowerRamps->getElementCount() != nHatchesBufferSize))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM, "power ramp count does not match hatch count");

	bool bOIEControlFlag = (nOIEPIDControlIndex != 0);
	writeSpeeds(fMarkSpeed, fJumpSpeed, fPower, bOIEControlFlag);

	// The defocus correction stays at the nominal power of the segment.
	writeDefocusForPower(fZValue, fPower);

	if (bOIEControlFlag)
		SetOIEPIDMode(nOIEPIDControlIndex);

	const sHatch2D* pHatch = pHatchesBuffer;
	double dCurrentPowerInPercent = (double)fPower;

	for (uint64_t index = 0; index < nHatchesBufferSize; index++) {
		jumpAbsoluteEx(pHatch->m_X1, pHatch->m_Y1);

		sendOIEMeasurementTag((uint32_t)index);

		size_t nStepCount = 0;
		const sRTCPowerRampStep* pSteps = nullptr;
		if (pPowerRamps != nullptr)
			pSteps = pPowerRamps->getElementSteps((size_t)index, nStepCount);

		if (pSteps == nullptr) {
			if (dCurrentPowerInPercent != (double)fPower) {
				writePower((double)fPower, bOIEControlFlag, false, false);
				dCurrentPowerInPercent = (double)fPower;
			}
			markAbsoluteEx(pHatch->m_X1, pHatch->m_Y1, pHatch->m_X2, pHatch->m_Y2, dCurrentPowerInPercent, bOIEControlFlag);
		}
		else {
			double dDeltaX = (double)pHatch->m_X2 - (double)pHatch->m_X1;
			double dDeltaY = (double)pHatch->m_Y2 - (double)pHatch->m_Y1;

			for (size_t nStepIndex = 0; nStepIndex < nStepCount; nStepIndex++) {
				auto& step = pSteps[nStepIndex];
				if (step.m_dValue != dCurrentPowerInPercent) {
					writePower(step.m_dValue, bOIEControlFlag, false, false);
					dCurrentPowerInPercent = step.m_dValue;
				}

				double dStartX = (double)pHatch->m_X1 + step.m_dStartParameter * dDeltaX;
				double dStartY = (double)pHatch->m_Y1 + step.m_dStartParameter * dDeltaY;
				double dEndX = (double)pHatch->m_X1 + step.m_dEndParameter * dDeltaX;
				double dEndY = (double)pHatch->m_Y1 + step.m_dEndParameter * dDeltaY;
				markAbsoluteEx(dStartX, dStartY, dEndX, dEndY, dCurrentPowerInPercent, bOIEControlFlag);
			}
		}

		pHatch++;
	}

	// Power writes inside the segment skip the error query, see writePower.
	if (pPowerRamps != nullptr)
		m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::DrawHatches(const LibMCDriver_ScanLab_uint64 nHatchesBufferSize, const LibMCDriver_ScanLab::sHatch2D* pHatchesBuffer, const LibMCDriver_ScanLab_single fMarkSpeed, const LibMCDriver_ScanLab_single fJumpSpeed, const LibMCDriver_ScanLab_single fPower, const LibMCDriver_ScanLab_single fZValue)
{
	DrawHatchesOIE(nHatchesBufferSize, pHatchesBuffer, fMarkSpeed, fJumpSpeed, fPower, fZValue, 0);
}

void CRTCContext::AddJumpMovement(const LibMCDriver_ScanLab_double dTargetX, const LibMCDriver_ScanLab_double dTargetY)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	jumpAbsoluteEx(dTargetX, dTargetY);
}

void CRTCContext::AddMarkMovement(const LibMCDriver_ScanLab_double dTargetX, const LibMCDriver_ScanLab_double dTargetY)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	double dX = round((dTargetX - m_dLaserOriginX) * m_dCorrectionFactor);
	double dY = round((dTargetY - m_dLaserOriginY) * m_dCorrectionFactor);

	int32_t intX = (int32_t)dX;
	int32_t intY = (int32_t)dY;

	m_pScanLabSDK->n_mark_abs(m_CardNo, intX, intY);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	m_nCurrentScanPositionX = intX;
	m_nCurrentScanPositionY = intY;
}

int32_t CRTCContext::ConvertDelaySecondsToTicks(double delay)
{
	// The argument is in SECONDS, not microseconds - sMicroVector carries sub-clock-cycle offsets
	// produced by the path planner (one 10 us step == 1e-5), unlike SetLaserDelaysInMicroseconds.
	// 1 tick = 1/64 us = 1e-6 / 64 s
	// ticks = delay / (1e-6/64) = delay * 64e6
	const int64_t ticks = static_cast<int64_t>(std::llround(delay * 64.0e6));

	// Clamp to [0 .. 32767]
	return static_cast<int32_t>( (ticks < 0) ? 0 :	(ticks > 32767) ? 32767 : ticks );
}

void CRTCContext::emitMicroVectorsToOpenList(const LibMCDriver_ScanLab::sMicroVector* pBegin, uint64_t nCount)
{
	auto pMicroVector = pBegin;

	for (uint64_t nIndex = 0; nIndex < nCount; nIndex++) {

		double dX = round((pMicroVector->m_X - m_dLaserOriginX) * m_dCorrectionFactor);
		double dY = round((pMicroVector->m_Y - m_dLaserOriginY) * m_dCorrectionFactor);

		int32_t intX = (int32_t)dX;
		int32_t intY = (int32_t)dY;
		int32_t intDelayLaserOn = (pMicroVector->m_LaserOnDelay < 0.0) ? -1 : ConvertDelaySecondsToTicks(pMicroVector->m_LaserOnDelay);
		int32_t intDelayLaserOff = (pMicroVector->m_LaserOffDelay < 0.0) ? -1 : ConvertDelaySecondsToTicks(pMicroVector->m_LaserOffDelay);

		// bCheckError = false: n_get_last_error is a control command, and on RTC6 Ethernet
		// boards every control command makes the DLL wait until the board has acknowledged all
		// buffered list commands (RTC6 manual, ch. 16.9), i.e. one network round trip per
		// microvector. The accumulated error is checked once after the loop instead.
		writePower(pMicroVector->m_LaserPowerInPercent, false, true, false);

		m_pScanLabSDK->n_micro_vector_abs(m_CardNo, intX, intY, intDelayLaserOn, intDelayLaserOff);

		m_nCurrentScanPositionX = intX;
		m_nCurrentScanPositionY = intY;

		pMicroVector++;

	}
}

CRTCContext::sListLocation CRTCContext::resolveListLocation(uint64_t nAbsolutePointer) const
{
	// n_get_input_pointer and n_get_status return ABSOLUTE list memory addresses, i.e. offsets
	// relative to the start of "List1" (manual p. 479, 504). Map them onto the configured lists;
	// a pointer beyond both lists lies in the protected "List3" area.
	sListLocation location;
	location.nListIndex = 0;
	location.nOffset = nAbsolutePointer;
	location.nListSize = 0;

	if (m_nConfiguredListSizeA == 0)
		return location;

	if (nAbsolutePointer < (uint64_t)m_nConfiguredListSizeA) {
		location.nListIndex = 1;
		location.nListSize = m_nConfiguredListSizeA;
		return location;
	}

	uint64_t nListEnd = (uint64_t)m_nConfiguredListSizeA + (uint64_t)m_nConfiguredListSizeB;
	if (nAbsolutePointer < nListEnd) {
		location.nListIndex = 2;
		location.nOffset = nAbsolutePointer - (uint64_t)m_nConfiguredListSizeA;
		location.nListSize = m_nConfiguredListSizeB;
	}

	return location;
}

uint64_t CRTCContext::effectiveListCapacity(const sListLocation& location) const
{
	uint64_t nCapacity = location.nListSize;
	if ((m_nMicrovectorListCapacityLimit > 0) && ((uint64_t)m_nMicrovectorListCapacityLimit < nCapacity))
		nCapacity = m_nMicrovectorListCapacityLimit;
	return nCapacity;
}

int32_t CRTCContext::quantizeDigitalPowerValue(double dClippedPowerFactor) const
{
	switch (m_LaserPort) {
	case eLaserPort::Port16bitDigital:
		return (int32_t)round(dClippedPowerFactor * 65535.0);
	case eLaserPort::Port8bitDigital:
		return (int32_t)round(dClippedPowerFactor * 255.0);
	case eLaserPort::Port12BitAnalog1:
	case eLaserPort::Port12BitAnalog2:
	case eLaserPort::Port12BitAnalog1andAnalog2:
		return (int32_t)round(dClippedPowerFactor * 4095.0);
	default:
		return 0;
	}
}

void CRTCContext::quantizePulseModulationPower(double dClippedPowerFactor, uint32_t& nHalfPeriodInBits, uint32_t& nPulseLength) const
{
	nHalfPeriodInBits = (uint32_t)round(m_dLaserPulseHalfPeriodInMS * 64.0);
	uint32_t nFullPeriodInBits = nHalfPeriodInBits * 2;
	nPulseLength = (uint32_t)round((double)nFullPeriodInBits * dClippedPowerFactor);
}

uint64_t CRTCContext::countMicrovectorPowerPositions(const LibMCDriver_ScanLab::sMicroVector* pBegin, uint64_t nCount) const
{
	// Mirrors the deduplication of writePower(..., bUseMicrovectorPowerCache = true) starting
	// from an invalid cache, so the first vector always counts. One list position per power
	// command; Port12BitAnalog1andAnalog2 issues two commands per change.
	uint64_t nCommandsPerChange = 0;
	switch (m_LaserPort) {
	case eLaserPort::Port16bitDigital:
	case eLaserPort::Port8bitDigital:
	case eLaserPort::Port12BitAnalog1:
	case eLaserPort::Port12BitAnalog2:
	case eLaserPort::LaserPulseModulation:
		nCommandsPerChange = 1;
		break;
	case eLaserPort::Port12BitAnalog1andAnalog2:
		nCommandsPerChange = 2;
		break;
	default:
		return 0;
	}

	bool bPulseModulation = (m_LaserPort == eLaserPort::LaserPulseModulation);
	int32_t nLastDACValue = RTCCONTEXT_INVALIDMICROVECTORPOWERCACHE;
	uint32_t nLastHalfPeriodInBits = 0xffffffffUL;
	uint32_t nLastPulseLength = 0xffffffffUL;
	uint64_t nChanges = 0;

	for (uint64_t nIndex = 0; nIndex < nCount; nIndex++) {
		double dClippedPowerFactor = pBegin[nIndex].m_LaserPowerInPercent / 100.0;
		if (dClippedPowerFactor > 1.0)
			dClippedPowerFactor = 1.0;
		if (dClippedPowerFactor < 0.0)
			dClippedPowerFactor = 0.0;

		if (bPulseModulation) {
			uint32_t nHalfPeriodInBits = 0;
			uint32_t nPulseLength = 0;
			quantizePulseModulationPower(dClippedPowerFactor, nHalfPeriodInBits, nPulseLength);
			if ((nHalfPeriodInBits != nLastHalfPeriodInBits) || (nPulseLength != nLastPulseLength)) {
				nChanges++;
				nLastHalfPeriodInBits = nHalfPeriodInBits;
				nLastPulseLength = nPulseLength;
			}
		}
		else {
			int32_t nDACValue = quantizeDigitalPowerValue(dClippedPowerFactor);
			if (nDACValue != nLastDACValue) {
				nChanges++;
				nLastDACValue = nDACValue;
			}
		}
	}

	return nChanges * nCommandsPerChange;
}

uint64_t CRTCContext::checkStreamMargin(uint64_t nMinObservedMargin, sListLocation& inputLocation)
{
	// Both pointers are ABSOLUTE list memory addresses (offsets from the start of "List1"):
	// the output pointer via n_get_status (manual p. 503-504), the input pointer via
	// n_get_input_pointer (p. 479 - not to be confused with the relative get_list_pointer).
	// The manual explicitly endorses this pair for making sure unprocessed commands are not
	// overwritten during simultaneous loading and execution (p. 504).
	uint32_t nStatus = 0;
	uint32_t nOutputPointer = 0;
	m_pScanLabSDK->n_get_status(m_CardNo, &nStatus, &nOutputPointer);
	uint64_t nInputPointer = m_pScanLabSDK->n_get_input_pointer(m_CardNo);

	inputLocation = resolveListLocation(nInputPointer);
	sListLocation outputLocation = resolveListLocation((uint64_t)nOutputPointer);

	// Pointers in different lists: the PC writes a list the card is not executing. The card can
	// only enter that list through an armed list change at the end of its current segment, and
	// the written list was opened only after it had been processed (load_list) or before it was
	// ever started. No overrun is possible; the margin is the rest of the executing list plus
	// what is already written, for diagnostics only.
	if ((inputLocation.nListIndex != 0) && (outputLocation.nListIndex != 0)
		&& (inputLocation.nListIndex != outputLocation.nListIndex)) {
		uint64_t nRestOfExecutingList = (outputLocation.nOffset < outputLocation.nListSize)
			? (outputLocation.nListSize - outputLocation.nOffset) : 0;
		uint64_t nMargin = nRestOfExecutingList + inputLocation.nOffset;
		return (nMargin < nMinObservedMargin) ? nMargin : nMinObservedMargin;
	}

	bool bOvertaken = ((uint64_t)nOutputPointer > nInputPointer);
	uint64_t nMargin = bOvertaken ? 0 : (nInputPointer - (uint64_t)nOutputPointer);

	if (bOvertaken)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DRIVERERROR,
			"Microvector streaming: output pointer overtook the download (output pointer at "
			+ std::to_string(nOutputPointer) + ", input pointer at " + std::to_string(nInputPointer)
			+ ") - the board has executed stale list memory, the layer is corrupted. Execution was stopped.");

	if (nMargin < (uint64_t)RTCCONTEXT_MICROVECTORSTREAM_MINMARGIN)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DRIVERERROR,
			"Microvector streaming: download margin exhausted (input pointer at " + std::to_string(nInputPointer)
			+ ", output pointer at " + std::to_string(nOutputPointer) + ", margin " + std::to_string(nMargin)
			+ " < " + std::to_string((uint64_t)RTCCONTEXT_MICROVECTORSTREAM_MINMARGIN)
			+ " list positions). Execution was stopped before reaching stale list memory."
			+ " Increase cardconfig/microvectorstreamingprebufferfraction or disable streaming via"
			+ " cardconfig/enablemicrovectorstreaming.");

	return (nMargin < nMinObservedMargin) ? nMargin : nMinObservedMargin;
}

void CRTCContext::resetListSwitchingLayerState()
{
	m_nCurrentOpenListIndex = m_nCurrentStartListIndex;
	m_nSegmentsClosed = 0;
	m_bListChangeArmed = false;
	m_bPendingExplicitStart = false;
	m_nMaxSegmentVectors = 0;
	m_nListSwitchFallbackCount = 0;
}

void CRTCContext::drainPendingListChange()
{
	// An armed one-time list change that has not been consumed is not documented to be cleared
	// by stop_execution (manual p. 383, 393, 962). Left alone it would fire at the next
	// set_end_of_list the card executes and continue in stale list memory. Consume it with two
	// empty lists: List1 ends at once, the pending change continues in List2, which ends too. If
	// the change has already fired, only List1 runs. Neither list holds a laser command; after
	// stop_execution the laser signals are off and stay off (p. 758).
	m_pScanLabSDK->n_set_start_list_pos(m_CardNo, 2, 0);
	m_pScanLabSDK->n_set_end_of_list(m_CardNo);
	m_pScanLabSDK->n_set_start_list_pos(m_CardNo, 1, 0);
	m_pScanLabSDK->n_set_end_of_list(m_CardNo);
	m_pScanLabSDK->n_execute_list_pos(m_CardNo, 1, 0);

	auto tStart = std::chrono::steady_clock::now();
	for (;;) {
		uint32_t nStatus = 0;
		uint32_t nPosition = 0;
		m_pScanLabSDK->n_get_status(m_CardNo, &nStatus, &nPosition);
		if ((nStatus & RTCCONTEXT_GETSTATUS_BUSYBIT) == 0)
			break;

		double dElapsedInMS = std::chrono::duration_cast<std::chrono::duration<double, std::milli>>
			(std::chrono::steady_clock::now() - tStart).count();
		if (dElapsedInMS > 1000.0) {
			m_pDriverEnvironment->LogWarning("List switching: draining the pending list change did not finish within 1 s (get_status 0x"
				+ std::to_string(nStatus) + ", read_status " + std::to_string(m_pScanLabSDK->n_read_status(m_CardNo)) + ").");
			break;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(RTCCONTEXT_LISTSWITCH_WAITPOLLINTERVALMS));
	}

	uint32_t nLastError = m_pScanLabSDK->n_get_last_error(m_CardNo);
	if (nLastError != 0)
		m_pDriverEnvironment->LogWarning("List switching: draining the pending list change reported RTC error " + std::to_string(nLastError) + ".");
	m_pScanLabSDK->n_reset_error(m_CardNo, 0xffffffff);

	m_bListChangeArmed = false;
}

void CRTCContext::closeSegment(uint64_t nSegmentVectors)
{
	// set_end_of_list is a normal list command and flushes the buffered list input (manual
	// p. 758). Any accumulated error of the segment is checked by the caller right after.
	m_pScanLabSDK->n_set_end_of_list(m_CardNo);

	m_nSegmentsClosed++;
	if (nSegmentVectors > m_nMaxSegmentVectors)
		m_nMaxSegmentVectors = nSegmentVectors;

	m_pDriverEnvironment->LogMessage("List switching: segment " + std::to_string(m_nSegmentsClosed - 1)
		+ " closed in list " + std::to_string(m_nCurrentOpenListIndex) + " after "
		+ std::to_string(nSegmentVectors) + " microvectors.");
}

bool CRTCContext::armListChangeIfBusy()
{
	// auto_change_pos while no list is being processed starts the other list immediately
	// (manual p. 383), so the BUSY list execution status is checked first. The card entered the
	// current segment just now (load_list reported the previous list as processed) and a segment
	// is never shorter than two check blocks, so the window between the two calls is safe.
	uint32_t nStatus = 0;
	uint32_t nPosition = 0;
	m_pScanLabSDK->n_get_status(m_CardNo, &nStatus, &nPosition);
	if ((nStatus & RTCCONTEXT_GETSTATUS_BUSYBIT) == 0)
		return false;

	m_pScanLabSDK->n_auto_change_pos(m_CardNo, 0);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
	m_bListChangeArmed = true;
	return true;
}

void CRTCContext::beginOpenNextSegmentList()
{
	uint32_t nTargetList = (m_nCurrentOpenListIndex == 1) ? 2 : 1;
	bool bFirstSwitch = (m_nSegmentsClosed == 1);

	if (bFirstSwitch) {
		// The other list has not been started this layer, open it unconditionally (manual
		// p. 904). The change into it (boundary 0) was armed right after execute_list_pos.
		m_pScanLabSDK->n_set_start_list_pos(m_CardNo, nTargetList, 0);
		m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
		completeSegmentListOpen(nTargetList, 0, m_bListChangeArmed);
		refreshRoomAfterSegmentOpen();
		return;
	}

	// The target list holds the segment before the one the card executes now. It can only be
	// reused once the card has left it (which also confirms the previous list change has fired).
	// The wait is not done here: ContinueMicrovectorStreaming() polls it with pollListConsumed()
	// and the caller is free meanwhile. The timeout covers twice the execution time of the
	// largest segment so far.
	m_StreamSession.nWaitTargetList = nTargetList;
	m_StreamSession.tWaitStart = std::chrono::steady_clock::now();
	m_StreamSession.nWaitTimeoutInMS = (m_nMaxSegmentVectors / 100) * 2 + (uint64_t)RTCCONTEXT_LISTSWITCH_WAITTIMEOUTEXTRAMS;
	m_StreamSession.eState = eMicrovectorStreamState::WaitingForList;
}

bool CRTCContext::pollListConsumed()
{
	// load_list(3, 0) opens the list that is not BUSY but USED, i.e. whose set_end_of_list has
	// been executed, and returns 0 while there is none (manual p. 599-600).
	uint32_t nExpectedListIndex = m_StreamSession.nWaitTargetList;
	uint32_t nOpenedList = m_pScanLabSDK->n_load_list(m_CardNo, 3, 0);
	double dElapsedInMS = std::chrono::duration_cast<std::chrono::duration<double, std::milli>>
		(std::chrono::steady_clock::now() - m_StreamSession.tWaitStart).count();

	if (nOpenedList == nExpectedListIndex)
		return true;

	if (nOpenedList != 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DRIVERERROR,
			"List switching: load_list opened list " + std::to_string(nOpenedList) + " but list "
			+ std::to_string(nExpectedListIndex) + " was expected to be the processed one (read_status "
			+ std::to_string(m_pScanLabSDK->n_read_status(m_CardNo)) + "). Execution was stopped.");

	if (dElapsedInMS > (double)m_StreamSession.nWaitTimeoutInMS)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DRIVERERROR,
			"List switching: list " + std::to_string(nExpectedListIndex) + " was not processed within "
			+ std::to_string(m_StreamSession.nWaitTimeoutInMS) + " ms (read_status " + std::to_string(m_pScanLabSDK->n_read_status(m_CardNo))
			+ "). Execution was stopped.");

	return false;
}

void CRTCContext::finishOpenNextSegmentList()
{
	uint64_t nWaitInMS = (uint64_t)std::chrono::duration_cast<std::chrono::duration<double, std::milli>>
		(std::chrono::steady_clock::now() - m_StreamSession.tWaitStart).count();
	if (nWaitInMS > m_StreamSession.nMaxWaitInMS)
		m_StreamSession.nMaxWaitInMS = nWaitInMS;
	m_bListChangeArmed = false;

	// Arm the change from the executing segment into the one written next.
	bool bArmed = armListChangeIfBusy();
	if (!bArmed) {
		// The card has already finished the executing segment (laser off at its
		// set_end_of_list, manual p. 758). The new segment is started explicitly once enough
		// of it is written; the layer continues with a gap in the marking.
		m_nListSwitchFallbackCount++;
		m_bPendingExplicitStart = true;
		m_pDriverEnvironment->LogWarning("List switching: the card finished segment " + std::to_string(m_nSegmentsClosed)
			+ " before the next list change could be armed - segment " + std::to_string(m_nSegmentsClosed + 1)
			+ " will be started explicitly (fallback " + std::to_string(m_nListSwitchFallbackCount) + ").");
	}

	completeSegmentListOpen(m_StreamSession.nWaitTargetList, nWaitInMS, bArmed);
	refreshRoomAfterSegmentOpen();
	m_StreamSession.eState = eMicrovectorStreamState::Writing;
}

void CRTCContext::completeSegmentListOpen(uint32_t nTargetList, uint64_t nWaitInMS, bool bArmed)
{
	m_nCurrentOpenListIndex = nTargetList;

	// The card keeps the last power across the list change, but the first vector of a segment
	// re-issues it: one list position, and the segment never ends with a power command (p. 355).
	invalidateMicrovectorPowerCache();

	m_pDriverEnvironment->LogMessage("List switching: list " + std::to_string(nTargetList) + " opened for segment "
		+ std::to_string(m_nSegmentsClosed) + " (waited " + std::to_string(nWaitInMS) + " ms, list change armed: "
		+ (bArmed ? "yes" : "no") + ").");
}

void CRTCContext::refreshRoomAfterSegmentOpen()
{
	auto& session = m_StreamSession;
	session.inputLocation = resolveListLocation(m_pScanLabSDK->n_get_input_pointer(m_CardNo));
	session.nRoomLeft = (session.inputLocation.nListIndex != 0)
		? (effectiveListCapacity(session.inputLocation) - session.inputLocation.nOffset)
		: std::numeric_limits<uint64_t>::max();

	// The append loop runs without per-command checks; start the new segment with a clean slate.
	m_pScanLabSDK->n_reset_error(m_CardNo, 0xffffffff);
}

void CRTCContext::AddMicrovectorMovement(const LibMCDriver_ScanLab_uint64 nMicrovectorArrayBufferSize, const LibMCDriver_ScanLab::sMicroVector* pMicrovectorArrayBuffer)
{
	// Blocking wrapper around the stepwise download, with the behavior this call always had. The
	// caller's buffer is valid for the whole call, so the lifetime contract of
	// BeginMicrovectorStreaming holds trivially.
	BeginMicrovectorStreaming(nMicrovectorArrayBufferSize, pMicrovectorArrayBuffer);

	while (!ContinueMicrovectorStreaming(RTCCONTEXT_MICROVECTORSTREAM_BLOCKINGBUDGETMS)) {
		// Only reached while the card still executes the list the next segment goes into.
		if (m_StreamSession.eState == eMicrovectorStreamState::WaitingForList)
			std::this_thread::sleep_for(std::chrono::milliseconds(RTCCONTEXT_LISTSWITCH_WAITPOLLINTERVALMS));
	}
}

void CRTCContext::resetMicrovectorStreamSession()
{
	m_StreamSession = sMicrovectorStreamSession();
}

bool CRTCContext::BeginMicrovectorStreaming(const LibMCDriver_ScanLab_uint64 nMicrovectorArrayBufferSize, const LibMCDriver_ScanLab::sMicroVector* pMicrovectorArrayBuffer)
{
	if ((m_StreamSession.eState == eMicrovectorStreamState::Writing) || (m_StreamSession.eState == eMicrovectorStreamState::WaitingForList))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DRIVERERROR,
			"BeginMicrovectorStreaming: a microvector download session is already active (" + std::to_string(m_StreamSession.nWritten)
			+ " of " + std::to_string(m_StreamSession.nTotal) + " microvectors written).");
	resetMicrovectorStreamSession();

	if (nMicrovectorArrayBufferSize == 0) {
		m_StreamSession.eState = eMicrovectorStreamState::Complete;
		return false;
	}
	if (pMicrovectorArrayBuffer == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	invalidateMicrovectorPowerCache();

	// Exact number of list positions this block takes when written from a fresh power cache:
	// one micro_vector_abs per vector plus one power command per change of the quantized power.
	uint64_t nPowerPositions = countMicrovectorPowerPositions(pMicrovectorArrayBuffer, nMicrovectorArrayBufferSize);
	uint64_t nNeededPositions = nMicrovectorArrayBufferSize + nPowerPositions + (uint64_t)RTCCONTEXT_LISTCAPACITY_SAFETYMARGIN;

	// Streaming starts list execution after a prebuffer and appends the rest while the laser
	// marks (see the constant block above). It requires the explicit opt-in via
	// SetMicrovectorStreamingEnabled and stays off for small layers and when execution is
	// already running (a second block in the same list must not issue another
	// execute_list_pos).
	bool bStreamDownload = m_bMicrovectorStreamingEnabled
		&& (nMicrovectorArrayBufferSize >= m_nMicrovectorStreamMinLayerSize)
		&& (!m_pMicrovectorStreamExecutionStarted->load());

	// Refuse to overrun the open list. The RTC6 does not report this: once the input pointer
	// reaches the end of a list it silently wraps to the start of that same list and keeps
	// loading (RTC6 manual, ch. 6.4.1), overwriting the beginning of the layer. With list
	// switching enabled a block that does not fit is written as segments instead.
	bool bSwitchLists = false;
	uint64_t nRoomLeft = std::numeric_limits<uint64_t>::max();
	sListLocation inputLocation = resolveListLocation(0);
	inputLocation.nListIndex = 0;

	if (m_nConfiguredListSizeA > 0) {
		uint64_t nInputPointer = m_pScanLabSDK->n_get_input_pointer(m_CardNo);
		inputLocation = resolveListLocation(nInputPointer);

		// A pointer beyond both lists means the protected "List3" area, where this check does
		// not apply.
		if (inputLocation.nListIndex != 0) {
			uint64_t nCapacity = effectiveListCapacity(inputLocation);
			nRoomLeft = (inputLocation.nOffset < nCapacity) ? (nCapacity - inputLocation.nOffset) : 0;

			bool bCanSwitch = bStreamDownload && m_bMicrovectorListSwitchingEnabled && (m_nConfiguredListSizeB > 0);
			if (bCanSwitch) {
				bSwitchLists = (nNeededPositions + (uint64_t)m_nMicrovectorSegmentTailReserve > nRoomLeft);
			}
			else if (nNeededPositions > nRoomLeft) {
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DRIVERERROR,
					"RTC list capacity exceeded: " + std::to_string(nMicrovectorArrayBufferSize)
					+ " microvectors need " + std::to_string(nNeededPositions) + " list positions ("
					+ std::to_string(nPowerPositions) + " power commands, " + std::to_string((uint64_t)RTCCONTEXT_LISTCAPACITY_SAFETYMARGIN)
					+ " margin), but only " + std::to_string(nRoomLeft) + " are left in list " + std::to_string(inputLocation.nListIndex)
					+ " (input pointer at " + std::to_string(nInputPointer) + ")."
					+ (m_bMicrovectorListSwitchingEnabled
						? " List switching is enabled but needs the streamed download for this layer (check cardconfig/enablemicrovectorstreaming and the minimum layer size)."
						: " Enable cardconfig/enablemicrovectorlistswitching to execute oversized layers alternately from both lists."));
			}
		}
	}

	m_pDriverEnvironment->LogMessage("Microvector layer: " + std::to_string(nMicrovectorArrayBufferSize) + " vectors, "
		+ std::to_string(nPowerPositions) + " power positions, needs " + std::to_string(nNeededPositions) + " list positions, "
		+ ((nRoomLeft == std::numeric_limits<uint64_t>::max()) ? std::string("list capacity unknown") : (std::to_string(nRoomLeft) + " left in list " + std::to_string(inputLocation.nListIndex)))
		+ (bStreamDownload ? ", streamed" : ", sequential")
		+ (bSwitchLists ? ", list switching" : ""));

	// The loops below write the list without querying n_get_last_error per command. Clear the
	// accumulated error first so the check after the loop reports only this block. Nothing can
	// be masked: the checkGlobalErrorOfCard above already threw on any pre-existing error.
	m_pScanLabSDK->n_reset_error(m_CardNo, 0xffffffff);

	auto tLoadStartTime = std::chrono::steady_clock::now();
	uint64_t nPowerCommandsBefore = m_nMicrovectorPowerCommandsWritten;

	if (!bStreamDownload) {

		// Sequential path - unchanged behavior: write the whole block, check once.
		emitMicroVectorsToOpenList(pMicrovectorArrayBuffer, nMicrovectorArrayBufferSize);

		m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

		// One summary line per block, not per vector. Reports both the achieved download rate and
		// the power deduplication hit rate, which is what determines how many list positions the
		// block actually consumed.
		double dLoadDurationInMS = std::chrono::duration_cast<std::chrono::duration<double, std::milli>>
			(std::chrono::steady_clock::now() - tLoadStartTime).count();
		uint64_t nPowerCommands = m_nMicrovectorPowerCommandsWritten - nPowerCommandsBefore;

		m_pDriverEnvironment->LogMessage("Wrote " + std::to_string(nMicrovectorArrayBufferSize)
			+ " microvectors in " + std::to_string(dLoadDurationInMS) + " ms ("
			+ std::to_string((dLoadDurationInMS * 1000.0) / (double)nMicrovectorArrayBufferSize)
			+ " us/vector), " + std::to_string(nPowerCommands) + " power commands, "
			+ std::to_string(nMicrovectorArrayBufferSize + nPowerCommands) + " list positions used");

		m_nLastLayerSegmentCount = 1;
		m_nLastLayerFallbackCount = 0;
		m_nLastLayerMinMargin = 0;
		m_nLastLayerMaxWaitInMS = 0;

		invalidateMicrovectorPowerCache();

		// Nothing is executing: the caller starts the list as usual.
		m_StreamSession.eState = eMicrovectorStreamState::Complete;
		return false;
	}

	uint64_t nPrebufferCount = (uint64_t)((double)nMicrovectorArrayBufferSize * m_dMicrovectorStreamPrebufferFraction);
	if (nPrebufferCount < (uint64_t)RTCCONTEXT_MICROVECTORSTREAM_MINPREBUFFER)
		nPrebufferCount = (uint64_t)RTCCONTEXT_MICROVECTORSTREAM_MINPREBUFFER;
	if (nPrebufferCount > nMicrovectorArrayBufferSize)
		nPrebufferCount = nMicrovectorArrayBufferSize;

	if (bSwitchLists) {
		// The first segment must hold the prebuffer, two check blocks in the worst case and the
		// tail reserve, otherwise it would close before execution has started.
		uint64_t nReservedPositions = listSwitchFirstSegmentReserve((uint64_t)m_nMicrovectorSegmentTailReserve);
		uint64_t nPrebufferRoom = (nRoomLeft > nReservedPositions) ? (nRoomLeft - nReservedPositions) : 0;
		uint64_t nMaxPrebufferCount = nPrebufferRoom / (uint64_t)RTCCONTEXT_LISTPOSITIONS_PER_MICROVECTOR;
		if (nPrebufferCount > nMaxPrebufferCount)
			nPrebufferCount = nMaxPrebufferCount;
		if (nPrebufferCount == 0)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DRIVERERROR,
				"List switching: the open list has no room for a prebuffer (" + std::to_string(nRoomLeft)
				+ " positions left in list " + std::to_string(inputLocation.nListIndex) + ", "
				+ std::to_string(nReservedPositions) + " reserved).");
	}

	auto& session = m_StreamSession;
	session.pVectors = pMicrovectorArrayBuffer;
	session.nTotal = nMicrovectorArrayBufferSize;
	session.nPrebufferCount = nPrebufferCount;
	session.bSwitchLists = bSwitchLists;
	session.nRoomLeft = nRoomLeft;
	session.inputLocation = inputLocation;
	session.nMinObservedMargin = std::numeric_limits<uint64_t>::max();
	session.nMaxWaitInMS = 0;
	session.nPowerCommandsBefore = nPowerCommandsBefore;
	session.tLoadStart = tLoadStartTime;
	session.eState = eMicrovectorStreamState::Writing;

	try {
		emitMicroVectorsToOpenList(pMicrovectorArrayBuffer, nPrebufferCount);
		session.nWritten = nPrebufferCount;
		session.nSegmentVectors = nPrebufferCount;

		// The prologue and the prebuffer must be known-good before the laser starts on them.
		m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

		// Start execution at the position SetStartList opened the list at, so the prologue
		// (laser pins, delays, OIE trigger) runs first. Simultaneous loading and execution of
		// the same list is explicitly supported (manual p. 447). Deliberately NOT routed
		// through ExecuteList(), because that would issue a duplicate execution request.
		// The microvector power cache remains valid across the prebuffer and append chunks.
		m_pScanLabSDK->n_execute_list_pos(m_CardNo, m_nCurrentStartListIndex, m_nCurrentStartListPosition);
		m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
		m_pMicrovectorStreamExecutionStarted->store(true);
		m_pMicrovectorStreamDownloadActive->store(true);
		session.bExecutionStarted = true;

		if (bSwitchLists) {
			// Arm the change at the end of segment 0 now: execute_list_pos is synchronous, the
			// card is BUSY, so the change cannot fire early (manual p. 383). It takes effect at
			// the set_end_of_list closeSegment() writes once this list is full.
			m_pScanLabSDK->n_auto_change_pos(m_CardNo, 0);
			m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
			m_bListChangeArmed = true;
		}

		// Clear again: the append steps run without per-command checks too.
		m_pScanLabSDK->n_reset_error(m_CardNo, 0xffffffff);

		// A layer that the prebuffer covers completely has nothing left to stream.
		if (session.nWritten >= session.nTotal)
			finishMicrovectorStreamSession();
	}
	catch (const std::exception&) {
		abortMicrovectorStreamSession();
		throw;
	}

	return true;
}

bool CRTCContext::ContinueMicrovectorStreaming(const LibMCDriver_ScanLab_uint32 nTimeBudgetInMS)
{
	auto& session = m_StreamSession;

	switch (session.eState) {
	case eMicrovectorStreamState::None:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DRIVERERROR,
			"ContinueMicrovectorStreaming: no microvector download session is active, call BeginMicrovectorStreaming first.");
	case eMicrovectorStreamState::Complete:
		return true;
	default:
		break;
	}

	auto tStepStart = std::chrono::steady_clock::now();

	try {
		for (;;) {
			if (session.eState == eMicrovectorStreamState::WaitingForList) {
				// The card still executes the list the next segment goes into. Not waited for
				// here: the caller has its own work to do meanwhile (recording readout).
				if (!pollListConsumed())
					return false;
				finishOpenNextSegmentList();
			}

			writeNextMicrovectorBlock();

			if (session.nWritten >= session.nTotal) {
				finishMicrovectorStreamSession();
				return true;
			}

			// The block closed its segment and the next list is not free yet.
			if (session.eState == eMicrovectorStreamState::WaitingForList)
				return false;

			double dElapsedInMS = std::chrono::duration_cast<std::chrono::duration<double, std::milli>>
				(std::chrono::steady_clock::now() - tStepStart).count();
			if (dElapsedInMS >= (double)nTimeBudgetInMS)
				return false;
		}
	}
	catch (const std::exception&) {
		abortMicrovectorStreamSession();
		throw;
	}
}

void CRTCContext::AbortMicrovectorStreaming()
{
	if ((m_StreamSession.eState != eMicrovectorStreamState::Writing) && (m_StreamSession.eState != eMicrovectorStreamState::WaitingForList))
		return;

	m_pDriverEnvironment->LogWarning("Microvector streaming: download aborted by the caller after " + std::to_string(m_StreamSession.nWritten)
		+ " of " + std::to_string(m_StreamSession.nTotal) + " microvectors. Execution is stopped.");
	abortMicrovectorStreamSession();
}

void CRTCContext::writeNextMicrovectorBlock()
{
	auto& session = m_StreamSession;
	const LibMCDriver_ScanLab::sMicroVector* pVectors = session.pVectors;

	uint64_t nChunk = session.nTotal - session.nWritten;
	if (nChunk > (uint64_t)RTCCONTEXT_MICROVECTORSTREAM_CHECKINTERVAL)
		nChunk = (uint64_t)RTCCONTEXT_MICROVECTORSTREAM_CHECKINTERVAL;

	if (session.bSwitchLists && !session.bRestFitsExactly) {
		// Worst case for the next block: two positions per vector plus the tail reserve.
		// Only when that does not fit, count the rest exactly; if even the exact rest does
		// not fit, close the segment here (it ends with a micro_vector_abs, p. 355).
		uint64_t nWorstCasePositions = nChunk * (uint64_t)RTCCONTEXT_LISTPOSITIONS_PER_MICROVECTOR
			+ (uint64_t)m_nMicrovectorSegmentTailReserve;
		if (nWorstCasePositions > session.nRoomLeft) {
			uint64_t nRestVectors = session.nTotal - session.nWritten;
			uint64_t nRestPositions = nRestVectors
				+ countMicrovectorPowerPositions(pVectors + session.nWritten, nRestVectors)
				+ (uint64_t)RTCCONTEXT_LISTCAPACITY_SAFETYMARGIN + (uint64_t)m_nMicrovectorSegmentTailReserve;
			if (nRestPositions <= session.nRoomLeft) {
				session.bRestFitsExactly = true;
			}
			else {
				closeSegment(session.nSegmentVectors);
				m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
				session.nSegmentVectors = 0;

				// Opens the other list at once (first switch) or starts waiting for it; in the
				// latter case this block is written once the list is free.
				beginOpenNextSegmentList();
				if (session.eState == eMicrovectorStreamState::WaitingForList)
					return;
			}
		}
	}

	emitMicroVectorsToOpenList(pVectors + session.nWritten, nChunk);
	session.nWritten += nChunk;
	session.nSegmentVectors += nChunk;

	if (m_bPendingExplicitStart
		&& ((session.nSegmentVectors >= (uint64_t)RTCCONTEXT_MICROVECTORSTREAM_MINPREBUFFER) || (session.nWritten == session.nTotal))) {
		// Fallback start of a segment the card could not change into automatically. Like
		// the initial prebuffer: the written part must be known-good before the laser
		// starts on it, and the rest is appended under the margin check.
		m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
		m_pScanLabSDK->n_execute_list_pos(m_CardNo, m_nCurrentOpenListIndex, 0);
		m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
		m_bPendingExplicitStart = false;
		m_pScanLabSDK->n_reset_error(m_CardNo, 0xffffffff);

		m_pDriverEnvironment->LogMessage("List switching: segment " + std::to_string(m_nSegmentsClosed)
			+ " started explicitly in list " + std::to_string(m_nCurrentOpenListIndex) + " after "
			+ std::to_string(session.nSegmentVectors) + " microvectors.");
	}

	session.nMinObservedMargin = checkStreamMargin(session.nMinObservedMargin, session.inputLocation);
	session.nRoomLeft = (session.inputLocation.nListIndex != 0)
		? ((session.inputLocation.nOffset < effectiveListCapacity(session.inputLocation)) ? (effectiveListCapacity(session.inputLocation) - session.inputLocation.nOffset) : 0)
		: std::numeric_limits<uint64_t>::max();
}

void CRTCContext::finishMicrovectorStreamSession()
{
	auto& session = m_StreamSession;

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	double dLoadDurationInMS = std::chrono::duration_cast<std::chrono::duration<double, std::milli>>
		(std::chrono::steady_clock::now() - session.tLoadStart).count();
	uint64_t nPowerCommands = m_nMicrovectorPowerCommandsWritten - session.nPowerCommandsBefore;

	m_nLastLayerSegmentCount = m_nSegmentsClosed + 1;
	m_nLastLayerFallbackCount = m_nListSwitchFallbackCount;
	m_nLastLayerMinMargin = session.nMinObservedMargin;
	m_nLastLayerMaxWaitInMS = session.nMaxWaitInMS;

	// The minimum observed margin is the main tuning indicator: close to MINMARGIN means
	// PREBUFFERFRACTION has to grow; a large value means exposure time is wasted.
	m_pDriverEnvironment->LogMessage("Wrote " + std::to_string(session.nTotal)
		+ " microvectors in " + std::to_string(dLoadDurationInMS) + " ms ("
		+ std::to_string((dLoadDurationInMS * 1000.0) / (double)session.nTotal)
		+ " us/vector), " + std::to_string(nPowerCommands) + " power commands, "
		+ std::to_string(session.nTotal + nPowerCommands) + " list positions used"
		+ " (streamed: execution started after " + std::to_string(session.nPrebufferCount)
		+ " vectors, min margin " + std::to_string(session.nMinObservedMargin) + " list positions"
		+ (session.bSwitchLists
			? (", list switching: " + std::to_string(m_nLastLayerSegmentCount) + " segments, "
				+ std::to_string(m_nLastLayerFallbackCount) + " fallbacks, max list wait " + std::to_string(session.nMaxWaitInMS) + " ms")
			: std::string(""))
		+ ")");

	// The change armed for the last segment (if any) fires when the card reaches the end of the
	// segment before it. m_bListChangeArmed stays set: SetStartList or StopExecution consume the
	// change, in case the card is stopped before it has fired.

	invalidateMicrovectorPowerCache();

	// From here on a BUSY drop is the end of the layer again (see CRTCRecordingInstance).
	m_pMicrovectorStreamDownloadActive->store(false);

	session.eState = eMicrovectorStreamState::Complete;
	session.pVectors = nullptr;
}

void CRTCContext::abortMicrovectorStreamSession()
{
	// Stop the list before leaving: past this point the card could run into stale list
	// memory with the laser armed. stop_execution also switches the laser signals off
	// (manual p. 962). A list change that is still armed is consumed so that it cannot
	// fire in the next layer.
	m_pScanLabSDK->n_stop_execution(m_CardNo);
	m_pMicrovectorStreamExecutionStarted->store(false);
	m_pMicrovectorStreamDownloadActive->store(false);
	if (m_bListChangeArmed)
		drainPendingListChange();
	resetListSwitchingLayerState();
	resetMicrovectorStreamSession();
}

void CRTCContext::SetMicrovectorListSwitchingEnabled(const bool bEnabled, const LibMCDriver_ScanLab_uint32 nListCapacityLimit, const LibMCDriver_ScanLab_uint32 nTailReserve)
{
	uint32_t nEffectiveTailReserve = (nTailReserve == 0) ? (uint32_t)RTCCONTEXT_LISTSWITCH_TAILRESERVE : nTailReserve;
	if (nEffectiveTailReserve < (uint32_t)RTCCONTEXT_LISTCAPACITY_SAFETYMARGIN)
		nEffectiveTailReserve = (uint32_t)RTCCONTEXT_LISTCAPACITY_SAFETYMARGIN;

	// The minimum depends on the tail reserve that is actually used.
	uint64_t nMinCapacityLimit = listSwitchMinCapacityLimit((uint64_t)nEffectiveTailReserve);
	if (nMinCapacityLimit > (uint64_t)std::numeric_limits<uint32_t>::max())
		nMinCapacityLimit = (uint64_t)std::numeric_limits<uint32_t>::max();

	uint32_t nEffectiveLimit = nListCapacityLimit;
	if ((nEffectiveLimit != 0) && ((uint64_t)nEffectiveLimit < nMinCapacityLimit)) {
		m_pDriverEnvironment->LogMessage("Microvector list capacity limit " + std::to_string(nEffectiveLimit)
			+ " is below the minimum for a tail reserve of " + std::to_string(nEffectiveTailReserve)
			+ " positions, clamping to " + std::to_string(nMinCapacityLimit) + " positions.");
		nEffectiveLimit = (uint32_t)nMinCapacityLimit;
	}

	if (bEnabled && !m_bMicrovectorStreamingEnabled)
		m_pDriverEnvironment->LogWarning("Microvector list switching is enabled without the streamed download: oversized layers are still rejected until streaming is enabled.");

	m_bMicrovectorListSwitchingEnabled = bEnabled;
	m_nMicrovectorListCapacityLimit = nEffectiveLimit;
	m_nMicrovectorSegmentTailReserve = nEffectiveTailReserve;
}

void CRTCContext::GetMicrovectorListSwitchingStatistics(LibMCDriver_ScanLab_uint32& nSegmentCount, LibMCDriver_ScanLab_uint32& nFallbackCount, LibMCDriver_ScanLab_uint64& nMinMargin, LibMCDriver_ScanLab_uint64& nMaxListWaitInMS)
{
	nSegmentCount = m_nLastLayerSegmentCount;
	nFallbackCount = m_nLastLayerFallbackCount;
	nMinMargin = m_nLastLayerMinMargin;
	nMaxListWaitInMS = m_nLastLayerMaxWaitInMS;
}


void CRTCContext::SetMicrovectorStreamingEnabled(const bool bEnabled, const LibMCDriver_ScanLab_uint32 nMinLayerSize, const LibMCDriver_ScanLab_double dPrebufferFraction)
{
	uint64_t nEffectiveMinLayerSize = (nMinLayerSize == 0)
		? (uint64_t)RTCCONTEXT_MICROVECTORSTREAM_MINLAYERSIZE
		: (uint64_t)nMinLayerSize;

	// Below the prebuffer minimum the prebuffer would cover the whole layer: execution would
	// start only after everything is written and the margin checks would never run, so the
	// overrun detector could not do its job. Clamp instead of failing.
	if (nEffectiveMinLayerSize < (uint64_t)RTCCONTEXT_MICROVECTORSTREAM_MINPREBUFFER) {
		m_pDriverEnvironment->LogMessage("Microvector streaming minimum layer size "
			+ std::to_string(nEffectiveMinLayerSize) + " is below the prebuffer minimum, clamping to "
			+ std::to_string((uint64_t)RTCCONTEXT_MICROVECTORSTREAM_MINPREBUFFER) + " microvectors.");
		nEffectiveMinLayerSize = (uint64_t)RTCCONTEXT_MICROVECTORSTREAM_MINPREBUFFER;
	}

	double dEffectivePrebufferFraction = (dPrebufferFraction == 0.0)
		? RTCCONTEXT_MICROVECTORSTREAM_PREBUFFERFRACTION
		: dPrebufferFraction;

	if ((dEffectivePrebufferFraction < 0.0) || (dEffectivePrebufferFraction > 1.0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM,
			"invalid microvector streaming prebuffer fraction: " + std::to_string(dPrebufferFraction));

	// Deliberately accepted, not clamped: a too small fraction is the documented way to test
	// the overrun detector (the layer aborts with a clear error instead of marking garbage).
	if (dEffectivePrebufferFraction < RTCCONTEXT_MICROVECTORSTREAM_MINSAFEPREBUFFERFRACTION)
		m_pDriverEnvironment->LogWarning("Microvector streaming prebuffer fraction "
			+ std::to_string(dEffectivePrebufferFraction) + " is below the safe minimum of "
			+ std::to_string(RTCCONTEXT_MICROVECTORSTREAM_MINSAFEPREBUFFERFRACTION)
			+ " - streamed layers are likely to abort on the download margin check.");

	m_bMicrovectorStreamingEnabled = bEnabled;
	m_nMicrovectorStreamMinLayerSize = nEffectiveMinLayerSize;
	m_dMicrovectorStreamPrebufferFraction = dEffectivePrebufferFraction;
}


void CRTCContext::AddFreeVariable(const LibMCDriver_ScanLab_uint32 nVariableNo, const LibMCDriver_ScanLab_uint32 nValue)
{
	if (nVariableNo > 7)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDFREEVARIABLEINDEX);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_set_free_variable_list(m_CardNo, nVariableNo, nValue);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

}

void CRTCContext::StopExecution()
{
	// A stepwise download that is still being written ends with the list: it is aborted as by
	// AbortMicrovectorStreaming (stop_execution, armed list change consumed, session dropped).
	// The next ContinueMicrovectorStreaming then reports that no download is active instead of
	// writing on into stopped lists, and possibly starting a later segment explicitly.
	if ((m_StreamSession.eState == eMicrovectorStreamState::Writing) || (m_StreamSession.eState == eMicrovectorStreamState::WaitingForList)) {
		m_pDriverEnvironment->LogWarning("Microvector streaming: execution stopped during the download after " + std::to_string(m_StreamSession.nWritten)
			+ " of " + std::to_string(m_StreamSession.nTotal) + " microvectors, the download is aborted.");
		abortMicrovectorStreamSession();
		return;
	}

	m_pScanLabSDK->n_stop_execution(m_CardNo);
	uint32_t nLastError = m_pScanLabSDK->n_get_last_error(m_CardNo);

	// Stopped in the segment before the last one of a list-switched layer, the card has not
	// consumed the list change armed for the last segment (see SetStartList). Consume it now.
	if (m_bListChangeArmed)
		drainPendingListChange();

	m_pScanLabSDK->checkError(nLastError);
}

bool CRTCContext::LaserPowerCalibrationIsLinear()
{
	return m_pPowerMapping->getLaserPowerCalibrationIsLinear();
}



void CRTCContext::GetLaserPowerCalibration(LibMCDriver_ScanLab_double& dLaserPowerAt0Percent, LibMCDriver_ScanLab_double& dLaserPowerAt100Percent, LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, LibMCDriver_ScanLab_uint64* pCalibrationPointsNeededCount, LibMCDriver_ScanLab::sLaserCalibrationPoint* pCalibrationPointsBuffer)
{
	dLaserPowerAt0Percent = m_pPowerMapping->get0PercentLaserPowerInWatts();
	dLaserPowerAt100Percent = m_pPowerMapping->get100PercentLaserPowerInWatts();

	auto percentToWattTable = m_pPowerMapping->getPercentToWattTable();

	if (percentToWattTable.size() < 2) {
		if (pCalibrationPointsNeededCount != nullptr)
			*pCalibrationPointsNeededCount = 0;

	}
	else {
		if (pCalibrationPointsNeededCount != nullptr)
			*pCalibrationPointsNeededCount = percentToWattTable.size() - 2;

		if (pCalibrationPointsBuffer != nullptr) {
			if (nCalibrationPointsBufferSize < percentToWattTable.size() - 2)
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_BUFFERTOOSMALL);

			auto pTarget = pCalibrationPointsBuffer;
			for (size_t nIndex = 1; nIndex < percentToWattTable.size() - 1; nIndex++) {
				auto iIter = percentToWattTable.at (nIndex);
				pTarget->m_PowerSetPointInPercent = iIter.x;
				pTarget->m_PowerOutputInWatts = iIter.y;
				pTarget++;
			}
		}

	}
		


}

void CRTCContext::SetLinearLaserPowerCalibration(const LibMCDriver_ScanLab_double dLaserPowerAt0Percent, const LibMCDriver_ScanLab_double dLaserPowerAt100Percent)
{
	m_pPowerMapping->setMaxLaserPowerLinearPowerCorrection(dLaserPowerAt0Percent, dLaserPowerAt100Percent);
}

void CRTCContext::SetPiecewiseLinearLaserPowerCalibration(const LibMCDriver_ScanLab_double dLaserPowerAt0Percent, const LibMCDriver_ScanLab_double dLaserPowerAt100Percent, const LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, const LibMCDriver_ScanLab::sLaserCalibrationPoint* pCalibrationPointsBuffer) 
{

	if (nCalibrationPointsBufferSize > 0) {
		if (pCalibrationPointsBuffer == nullptr)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

		std::map<double, double> nonLinearPoints;

		for (uint64_t nIndex = 0; nIndex < nCalibrationPointsBufferSize; nIndex++) {
			auto pPoint = &pCalibrationPointsBuffer[nIndex];

			nonLinearPoints.insert (std::make_pair (pPoint->m_PowerSetPointInPercent, pPoint->m_PowerOutputInWatts));
		}

		m_pPowerMapping->setMaxLaserPowerNonlinearPowerCorrection(dLaserPowerAt0Percent, dLaserPowerAt100Percent, nonLinearPoints);

	}
	else {
		m_pPowerMapping->setMaxLaserPowerLinearPowerCorrection(dLaserPowerAt0Percent, dLaserPowerAt100Percent);
	}
}

LibMCDriver_ScanLab_double CRTCContext::MapPowerPercentageToWatts(const LibMCDriver_ScanLab_double dLaserPowerInPercent)
{
	double dLaserPowerInWatts = 0.0;
	bool bSuccess = m_pPowerMapping->mapLaserPowerFromPercentToWatts(dLaserPowerInPercent, dLaserPowerInWatts);
	if (!bSuccess)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTCONVERTLASERPOWERTOWATTS, "could not convert laser power to watts: " + std::to_string (dLaserPowerInPercent) + "%");

	return dLaserPowerInWatts;
}

LibMCDriver_ScanLab_double CRTCContext::MapPowerWattsToPercent(const LibMCDriver_ScanLab_double dLaserPowerInWatts)
{
	double dLaserPowerInPercent = 0.0;
	bool bSuccess = m_pPowerMapping->mapLaserPowerFromWattsToPercent(dLaserPowerInWatts, dLaserPowerInPercent);
	if (!bSuccess)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTCONVERTLASERPOWERTOPERCENT, "could not convert laser power to watts: " + std::to_string(dLaserPowerInWatts) + "W");

	return dLaserPowerInPercent;

}

void CRTCContext::SetLaserPowerPolicy(const LibMCDriver_ScanLab::eLaserPowerPolicy ePolicy)
{
	switch (ePolicy) {
	case eLaserPowerPolicy::Strict:
	case eLaserPowerPolicy::Clamp:
		break;
	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERPOWERPOLICY, "invalid laser power policy: " + std::to_string((int)ePolicy));
	}

	m_LaserPowerPolicy = ePolicy;
}

LibMCDriver_ScanLab::eLaserPowerPolicy CRTCContext::GetLaserPowerPolicy()
{
	return m_LaserPowerPolicy;
}

bool CRTCContext::CheckBuildLaserPowerRange(LibMCEnv::PBuild pBuild, LibMCDriver_ScanLab_double& dMinPowerInWatts, LibMCDriver_ScanLab_double& dMaxPowerInWatts)
{
	if (pBuild.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	dMinPowerInWatts = 0.0;
	dMaxPowerInWatts = 0.0;

	int64_t nCurrentLaserIndex = GetLaserIndex();

	pBuild->LoadToolpath();
	auto pToolpath = pBuild->CreateToolpathAccessor();

	bool bFound = false;
	uint32_t nProfileCount = pToolpath->GetProfileCount();
	for (uint32_t nProfileIndex = 0; nProfileIndex < nProfileCount; nProfileIndex++) {
		int64_t nLaserIndexOfProfile = (int64_t)round(pToolpath->GetProfileDoubleValueDef(nProfileIndex, "", "laserindex", 0.0));
		if (nLaserIndexOfProfile != nCurrentLaserIndex)
			continue;

		double dProfileMinPower = 0.0;
		double dProfileMaxPower = 0.0;
		if (pToolpath->GetProfileTypedValueRange(nProfileIndex, LibMCEnv::eToolpathProfileValueType::LaserPower, dProfileMinPower, dProfileMaxPower)) {
			if (!bFound || (dProfileMinPower < dMinPowerInWatts))
				dMinPowerInWatts = dProfileMinPower;
			if (!bFound || (dProfileMaxPower > dMaxPowerInWatts))
				dMaxPowerInWatts = dProfileMaxPower;
			bFound = true;
		}
	}

	if (!bFound)
		return true;

	return (dMinPowerInWatts >= m_pPowerMapping->get0PercentLaserPowerInWatts() - RTCCONTEXT_LASERPOWERPOLICY_TOLERANCEINWATTS)
		&& (dMaxPowerInWatts <= m_pPowerMapping->get100PercentLaserPowerInWatts() + RTCCONTEXT_LASERPOWERPOLICY_TOLERANCEINWATTS);
}

void CRTCContext::checkLaserPowerIsInCalibratedRange(double dLaserPowerInWatts, const std::string& sProfileUUID)
{
	double d0PercentLaserPowerInWatts = m_pPowerMapping->get0PercentLaserPowerInWatts();
	double d100PercentLaserPowerInWatts = m_pPowerMapping->get100PercentLaserPowerInWatts();

	// The calibration limits themselves are valid, even after a round trip through single precision.
	bool bIsInRange = (dLaserPowerInWatts >= d0PercentLaserPowerInWatts - RTCCONTEXT_LASERPOWERPOLICY_TOLERANCEINWATTS) && (dLaserPowerInWatts <= d100PercentLaserPowerInWatts + RTCCONTEXT_LASERPOWERPOLICY_TOLERANCEINWATTS);
	if (!bIsInRange)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_LASERPOWEROUTOFRANGE, "profile " + sProfileUUID + " has a laser power of " + std::to_string(dLaserPowerInWatts) + " W, outside of the calibrated range " + std::to_string(d0PercentLaserPowerInWatts) + " W - " + std::to_string(d100PercentLaserPowerInWatts) + " W");
}


void CRTCContext::SetPiecewiseLinearDefocusCorrectionByPower(const LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, const LibMCDriver_ScanLab::sDefocusCorrectionPoint* pCalibrationPointsBuffer)
{
	if (nCalibrationPointsBufferSize == 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDDEFOCUSCORRECTIONTABLE, "defocus correction table must not be empty");

	if (pCalibrationPointsBuffer == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	std::map<double, double> defocusMap;
	for (uint64_t i = 0; i < nCalibrationPointsBufferSize; i++) {
		const auto& point = pCalibrationPointsBuffer[i];
		defocusMap.insert(std::make_pair(point.m_PowerInWatts, point.m_DefocusOffsetInMM));
	}

	auto pDefocusCorrection = std::make_shared<CRTCDefocusCorrectionByPower>();
	pDefocusCorrection->setDefocusCorrectionTable(defocusMap);
	m_pDefocusCorrectionByPower = pDefocusCorrection;
}

void CRTCContext::DisableDefocusCorrectionByPower()
{
	m_pDefocusCorrectionByPower = nullptr;
}

bool CRTCContext::DefocusCorrectionByPowerIsEnabled()
{
	return (m_pDefocusCorrectionByPower != nullptr);
}

void CRTCContext::GetDefocusCorrectionByPower(LibMCDriver_ScanLab_uint64 nCalibrationPointsBufferSize, LibMCDriver_ScanLab_uint64* pCalibrationPointsNeededCount, LibMCDriver_ScanLab::sDefocusCorrectionPoint* pCalibrationPointsBuffer)
{
	if (m_pDefocusCorrectionByPower == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DEFOCUSCORRECTIONNOTENABLED, "defocus correction by power is not enabled");

	auto& table = m_pDefocusCorrectionByPower->getTable();
	size_t nTableSize = table.size();

	if (pCalibrationPointsNeededCount != nullptr)
		*pCalibrationPointsNeededCount = (LibMCDriver_ScanLab_uint64)nTableSize;

	if (pCalibrationPointsBuffer != nullptr) {
		if (nCalibrationPointsBufferSize < nTableSize)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_BUFFERTOOSMALL);

		for (size_t i = 0; i < nTableSize; i++) {
			pCalibrationPointsBuffer[i].m_PowerInWatts = table[i].x;
			pCalibrationPointsBuffer[i].m_DefocusOffsetInMM = table[i].y;
		}
	}
}

LibMCDriver_ScanLab_double CRTCContext::MapDefocusCorrectionFromPower(const LibMCDriver_ScanLab_double dLaserPowerInWatts)
{
	if (m_pDefocusCorrectionByPower == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DEFOCUSCORRECTIONNOTENABLED, "defocus correction by power is not enabled");

	double dDefocusOffset = 0.0;
	m_pDefocusCorrectionByPower->mapPowerToDefocusOffset(dLaserPowerInWatts, dDefocusOffset);
	return dDefocusOffset;
}

void CRTCContext::EnableSpatialLaserPowerModulation(const LibMCDriver_ScanLab::SpatialPowerModulationCallback pModulationCallback, const LibMCDriver_ScanLab_pvoid pUserData)
{
	if (pModulationCallback == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDMODULATIONCALLBACK);

	m_pModulationCallback = pModulationCallback;
	m_pModulationCallbackUserData = pUserData;
}

void CRTCContext::DisablePowerModulation()
{
	m_pModulationCallback = nullptr;
	m_pModulationCallbackUserData = nullptr;
}

void CRTCContext::EnableLineSubdivision(const LibMCDriver_ScanLab_double dLengthThreshold)
{
	if (dLengthThreshold < RTCCONTEXT_MIN_LINESUBDIVISIONTHRESHOLD)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSUBDIVISIONTHRESHOLD);
	if (dLengthThreshold > RTCCONTEXT_MAX_LINESUBDIVISIONTHRESHOLD)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSUBDIVISIONTHRESHOLD);

	m_dLineSubdivisionThreshold = dLengthThreshold;
	m_bEnableLineSubdivision = true;
}

void CRTCContext::DisableLineSubdivision()
{
	m_dLineSubdivisionThreshold = RTCCONTEXT_MAX_LINESUBDIVISIONTHRESHOLD;
	m_bEnableLineSubdivision = false;

}

void CRTCContext::SetMinimumJumpDistance(const LibMCDriver_ScanLab_double dMinimumJumpDistanceInMM)
{
	if (!m_pJumpFilter->setMinimumJumpDistance(dMinimumJumpDistanceInMM))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDMINIMUMJUMPDISTANCE, "Invalid minimum jump distance: " + std::to_string(dMinimumJumpDistanceInMM));
}

LibMCDriver_ScanLab_double CRTCContext::GetMinimumJumpDistance()
{
	return m_pJumpFilter->getMinimumJumpDistance();
}

void CRTCContext::SetPowerRampStepLength(const LibMCDriver_ScanLab_double dStepLengthInMM)
{
	if (!std::isfinite(dStepLengthInMM) || !(dStepLengthInMM > 0.0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOWERRAMPSTEPLENGTH, "Invalid power ramp step length: " + std::to_string(dStepLengthInMM));

	m_dPowerRampStepLengthInMM = dStepLengthInMM;
}

LibMCDriver_ScanLab_double CRTCContext::GetPowerRampStepLength()
{
	return m_dPowerRampStepLengthInMM;
}

void CRTCContext::SetPowerRampSubdivision(const LibMCDriver_ScanLab::ePowerRampSubdivision eSubdivision, const LibMCDriver_ScanLab_double dToleranceInWatts)
{
	if ((eSubdivision != ePowerRampSubdivision::OnPowerChange) && (eSubdivision != ePowerRampSubdivision::Always))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOWERRAMPSUBDIVISION, "Invalid power ramp subdivision mode: " + std::to_string((int)eSubdivision));
	if (!std::isfinite(dToleranceInWatts) || (dToleranceInWatts < 0.0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOWERRAMPSUBDIVISION, "Invalid power ramp tolerance: " + std::to_string(dToleranceInWatts));

	m_PowerRampSubdivision = eSubdivision;
	m_dPowerRampToleranceInWatts = dToleranceInWatts;
}

void CRTCContext::GetPowerRampSubdivision(LibMCDriver_ScanLab::ePowerRampSubdivision& eSubdivision, LibMCDriver_ScanLab_double& dToleranceInWatts)
{
	eSubdivision = m_PowerRampSubdivision;
	dToleranceInWatts = m_dPowerRampToleranceInWatts;
}


double CRTCContext::adjustLaserPowerCalibration(double dLaserPowerInPercent, double dPowerOffsetInPercent, double dPowerOutputScaling)
{
	return (dLaserPowerInPercent * dPowerOutputScaling + dPowerOffsetInPercent);
}


void CRTCContext::AddSetPower(const LibMCDriver_ScanLab_single fPowerInPercent)
{
	writePower(fPowerInPercent, false, false);
}

void CRTCContext::AddSetAnalogOut(const LibMCDriver_ScanLab::eLaserPort eLaserPort, const LibMCDriver_ScanLab_single fOutputValue)
{

	float fClippedValue = fOutputValue;
	if (fClippedValue < 0.0f)
		fClippedValue = 0.0f;
	if (fClippedValue > 1.0f)
		fClippedValue = 1.0f;

	int32_t nDigitalValue = (int32_t)round(fClippedValue * 4095.0);
	if (nDigitalValue < 0)
		nDigitalValue = 0;
	if (nDigitalValue > 4095)
		nDigitalValue = 4095;

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	switch (eLaserPort) {		
		case eLaserPort::Port12BitAnalog1:
			m_pScanLabSDK->n_write_da_1_list(m_CardNo, nDigitalValue);
			m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
			break;

		case eLaserPort::Port12BitAnalog2:
			m_pScanLabSDK->n_write_da_2_list(m_CardNo, nDigitalValue);
			m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
			break;

		case eLaserPort::Port12BitAnalog1andAnalog2:
			m_pScanLabSDK->n_write_da_1_list(m_CardNo, nDigitalValue);
			m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

			m_pScanLabSDK->n_write_da_2_list(m_CardNo, nDigitalValue);
			m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
			break;

		default:
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_PORTNUMBERISNOTANALOG);
	}

}

void CRTCContext::AddSetDigitalOut(const LibMCDriver_ScanLab::eLaserPort eLaserPort, const LibMCDriver_ScanLab_single fOutputValue)
{
	float fClippedValue = fOutputValue;
	if (fClippedValue < 0.0f)
		fClippedValue = 0.0f;
	if (fClippedValue > 1.0f)
		fClippedValue = 1.0f;

	int32_t nDigitalValue;
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	switch (eLaserPort) {
	case eLaserPort::Port16bitDigital:
		nDigitalValue = (int32_t)round(fClippedValue * 65535.0);
		if (nDigitalValue < 0)
			nDigitalValue = 0;
		if (nDigitalValue > 65535)
			nDigitalValue = 65535;

		m_pScanLabSDK->n_write_io_port_list(m_CardNo, nDigitalValue);
		m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
		break;

	case eLaserPort::Port8bitDigital:
		nDigitalValue = (int32_t)round(fClippedValue * 255.0);
		if (nDigitalValue < 0)
			nDigitalValue = 0;
		if (nDigitalValue > 255)
			nDigitalValue = 255;

		m_pScanLabSDK->n_write_8bit_port_list(m_CardNo, nDigitalValue);
		m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
		break;

	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_PORTNUMBERISNOTDIGITAL);

	}

}


void CRTCContext::AddSetPowerForPIDControl(const LibMCDriver_ScanLab_single fPowerInPercent)
{
	writePower(fPowerInPercent, true, false);
}


void CRTCContext::AddSetJumpSpeed(const LibMCDriver_ScanLab_single fJumpSpeedInMMPerSecond)
{
	writeJumpSpeed(fJumpSpeedInMMPerSecond);
}

void CRTCContext::AddSetMarkSpeed(const LibMCDriver_ScanLab_single fMarkSpeedInMMPerSecond)
{
	writeMarkSpeed(fMarkSpeedInMMPerSecond);
}

void CRTCContext::AddTimedMarkMovement(const LibMCDriver_ScanLab_double dTargetX, const LibMCDriver_ScanLab_double dTargetY, const LibMCDriver_ScanLab_double dDurationInMicroseconds)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	double dX = round((dTargetX - m_dLaserOriginX) * m_dCorrectionFactor);
	double dY = round((dTargetY - m_dLaserOriginY) * m_dCorrectionFactor);

	int32_t intX = (int32_t)dX;
	int32_t intY = (int32_t)dY;

	m_pScanLabSDK->n_timed_mark_abs(m_CardNo, intX, intY, dDurationInMicroseconds);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	m_nCurrentScanPositionX = intX;
	m_nCurrentScanPositionY = intY;
}


LibMCDriver_ScanLab_uint32 CRTCContext::GetCurrentFreeVariable(const LibMCDriver_ScanLab_uint32 nVariableNo)
{
	if (nVariableNo > 7)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDFREEVARIABLEINDEX);

	return m_pScanLabSDK->n_get_free_variable(m_CardNo, nVariableNo);

}

LibMCDriver_ScanLab_uint32 CRTCContext::GetTimeStamp()
{
	// See set_trigger in Scanlab documentation. 52 is time stamp counter.
	return m_pScanLabSDK->n_get_value(m_CardNo, 52);
}

void CRTCContext::AddCustomDelay(const LibMCDriver_ScanLab_uint32 nDelay)
{
	if ((nDelay % 10) != 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_DELAYSMUSTBEMULTIPLEOF10);

	uint32_t DelayInBits = nDelay / 10;

	m_pScanLabSDK->n_long_delay(m_CardNo, DelayInBits);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
}

LibMCDriver_ScanLab_double CRTCContext::GetCorrectionFactor()
{
	return m_dCorrectionFactor;
}

void CRTCContext::GetStatus(bool & bBusy, LibMCDriver_ScanLab_uint32 & nPosition)
{
	uint32_t Status = 0;
	uint32_t Pos = 0;
	m_pScanLabSDK->n_get_status(m_CardNo, &Status, &Pos);

	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	bBusy = ((Status & ((1UL << 0) | (1UL << 7) | (1UL << 15))) != 0);
	nPosition = Pos;
}

void CRTCContext::GetHeadStatus(const LibMCDriver_ScanLab_uint32 nHeadNo, bool& bPositionXisOK, bool& bPositionYisOK, bool& bTemperatureisOK, bool& bPowerisOK)
{
	uint32_t Status = m_pScanLabSDK->n_get_head_status(m_CardNo, nHeadNo);
	bPositionXisOK = (Status & (1UL << 3)) != 0;
	bPositionYisOK = (Status & (1UL << 4)) != 0;
	bTemperatureisOK = (Status & (1UL << 6)) != 0;
	bPowerisOK = (Status & (1UL << 7)) != 0;
}


LibMCDriver_ScanLab_uint32 CRTCContext::GetInputPointer()
{
	uint32_t Pos = m_pScanLabSDK->n_get_input_pointer(m_CardNo);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));
	return Pos;
}

void CRTCContext::GetRTCVersion(LibMCDriver_ScanLab_uint32& nRTCVersion, LibMCDriver_ScanLab_uint32& nRTCType, LibMCDriver_ScanLab_uint32& nDLLVersion, LibMCDriver_ScanLab_uint32& nHEXVersion, LibMCDriver_ScanLab_uint32& nBIOSVersion) 
{

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	nDLLVersion = m_pScanLabSDK->get_dll_version();
	nRTCVersion = m_pScanLabSDK->n_get_rtc_version(m_CardNo);
	nRTCType = m_pScanLabSDK->n_get_card_type(m_CardNo);
	nBIOSVersion = m_pScanLabSDK->n_get_bios_version(m_CardNo);
	nHEXVersion = m_pScanLabSDK->n_get_hex_version(m_CardNo);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

}

void CRTCContext::GetStateValues(bool& bLaserIsOn, LibMCDriver_ScanLab_int32& nPositionX, LibMCDriver_ScanLab_int32& nPositionY, LibMCDriver_ScanLab_int32& nPositionZ, LibMCDriver_ScanLab_int32& nCorrectedPositionX, LibMCDriver_ScanLab_int32& nCorrectedPositionY, LibMCDriver_ScanLab_int32& nCorrectedPositionZ, LibMCDriver_ScanLab_int32& nFocusShift, LibMCDriver_ScanLab_int32& nMarkSpeed)
{
	bLaserIsOn = m_pScanLabSDK->n_get_value(m_CardNo, 0); // LASERON
	nPositionX = m_pScanLabSDK->n_get_value(m_CardNo, 7); // SampleX
	nPositionY = m_pScanLabSDK->n_get_value(m_CardNo, 8); // SampleY
	nPositionZ = m_pScanLabSDK->n_get_value(m_CardNo, 9); // SampleZ
	nCorrectedPositionX = m_pScanLabSDK->n_get_value(m_CardNo, 10); // SampleXCorr
	nCorrectedPositionY = m_pScanLabSDK->n_get_value(m_CardNo, 11); // SampleYCorr
	nCorrectedPositionZ = m_pScanLabSDK->n_get_value(m_CardNo, 12); // SampleZCorr
	nFocusShift = m_pScanLabSDK->n_get_value(m_CardNo, 32); // Focus shift
	nMarkSpeed = m_pScanLabSDK->n_get_value(m_CardNo, 45); // Mark Speed
}

void CRTCContext::SetCommunicationTimeouts(const LibMCDriver_ScanLab_double dInitialTimeout, const LibMCDriver_ScanLab_double dMaxTimeout, const LibMCDriver_ScanLab_double dMultiplier)
{
	setCommunicationTimeoutsEx(m_pScanLabSDK, m_CardNo, dInitialTimeout, dMaxTimeout, dMultiplier);
}

void CRTCContext::GetCommunicationTimeouts(LibMCDriver_ScanLab_double& dInitialTimeout, LibMCDriver_ScanLab_double& dMaxTimeout, LibMCDriver_ScanLab_double& dMultiplier)
{
	double dRetrievedInitialTimeout = 0.0;
	double dRetrievedMaxTimeout = 0.0;
	double dRetrievedMultiplier = 0.0;
	uint32_t nRetrievedMode = 0;
	m_pScanLabSDK->n_eth_get_com_timeouts_auto(m_CardNo, &dRetrievedInitialTimeout, &dRetrievedMaxTimeout, &dRetrievedMultiplier, &nRetrievedMode);

	dInitialTimeout = dRetrievedInitialTimeout;
	dMaxTimeout = dRetrievedMaxTimeout;
	dMultiplier = dRetrievedMultiplier;
}

void CRTCContext::InitializeForOIE(const LibMCDriver_ScanLab_uint64 nSignalChannelsBufferSize, const LibMCDriver_ScanLab_uint32* pSignalChannelsBuffer, const LibMCDriver_ScanLab::eOIEOperationMode eOperationMode)
{

	switch (eOperationMode) {
		case LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion2:
			m_OIEOperationMode = LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion2;
			break;

		case LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion3Compatibility:
			m_OIEOperationMode = LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion3Compatibility;
			break;

		case LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion3:
			m_OIEOperationMode = LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion3;
			break;

		default:
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_UNSUPPORTEDOIEOPERATIONMODE);
	}

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	// Configure Scanhead backchannels
	m_pScanLabSDK->n_control_command(m_CardNo, 1, 1, 0x0501);  //00 XY status word, 01 actual position, 02 set position, 03 position error
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_control_command(m_CardNo, 1, 2, 0x0501);  //00 XY status word, 01 actual position, 02 set position, 03 position error
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	if ((nSignalChannelsBufferSize == 0) || (pSignalChannelsBuffer == nullptr))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDOIESIGNALBUFFERARRAY);

	m_MCBSPSignalChannels.resize(nSignalChannelsBufferSize);
	for (size_t nIndex = 0; nIndex < nSignalChannelsBufferSize; nIndex++)
		m_MCBSPSignalChannels.at(nIndex) = pSignalChannelsBuffer[nIndex];
		
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	// Frequency should be 6MHz by specification
	uint32_t nMCBSPSignalFrequency = 6000000;
	m_pScanLabSDK->n_set_mcbsp_freq(m_CardNo, nMCBSPSignalFrequency);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	// Magic number parameters, MUST be 1, 1
	m_pScanLabSDK->n_mcbsp_init(m_CardNo, 1, 1);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	switch (eOperationMode) {
	case LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion2:
	case LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion3Compatibility:
	{
		// Set signal channels
		uint32_t nTransferLaserOnFlag = (1UL << 31);
		m_pScanLabSDK->n_set_mcbsp_out_ptr(m_CardNo, (uint32_t)m_MCBSPSignalChannels.size() | nTransferLaserOnFlag, m_MCBSPSignalChannels.data());
		m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

		break;
	}

	case LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion3:
	{
		// Set signal channels
		if (m_MCBSPSignalChannels.size() < 2)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDOIECHANNELSIZE);

		m_pScanLabSDK->n_set_mcbsp_out_oie_ctrl(m_CardNo, m_MCBSPSignalChannels.at(0), m_MCBSPSignalChannels.at(1));
		m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

		// See documentation. 8192 is the packet stream size,
		// The 1 means datastreaming is on
		m_pScanLabSDK->n_eth_config_waveform_streaming_ctrl(m_CardNo, 8192, 1);
		m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

		break;
	}

	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_UNSUPPORTEDOIEOPERATIONMODE);
	}


	// No PID control for now
	m_pScanLabSDK->n_set_multi_mcbsp_in(m_CardNo, 0, 0, 0);


	// Check Error
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

}


void CRTCContext::DisableOnTheFlyForOIE()
{
	// Check Error
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	// Workaround: Ensure that MCBSP Mark On The Fly is disabled!
	SetStartList(1, 0);
	m_pScanLabSDK->n_set_fly_2d(m_CardNo, 1.0, 1.0);
	m_pScanLabSDK->n_long_delay(m_CardNo, 10);
	m_pScanLabSDK->n_fly_return(m_CardNo, 0, 0);
	SetEndOfList();
	ExecuteList(1, 0);

	bool Busy = true;
	uint32_t Pos = 0;
	uint32_t nMaxRetries = 256;

	for (uint32_t nRetries = 0; nRetries < nMaxRetries; nRetries++) {
		GetStatus(Busy, Pos);
		if (!Busy)
			break;

		m_pDriverEnvironment->Sleep(10);
	}

	if (Busy)
		throw std::runtime_error("could not properly intialise MCBSP connection to OIE");


	// Check Error
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

}


uint32_t CRTCContext::getCurrentFreeVariable0()
{
	return m_nCurrentFreeVariable0;
}


void CRTCContext::sendFreeVariable0(uint32_t nValue)
{
	if (m_OIEOperationMode == LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion3) {
		m_pScanLabSDK->n_list_nop(m_CardNo);
	}
	else {
		m_pScanLabSDK->n_long_delay(m_CardNo, (uint32_t)m_MCBSPSignalChannels.size());
	}
	
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_set_free_variable_list(m_CardNo, 0, nValue);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_list_nop(m_CardNo);

	m_nCurrentFreeVariable0 = nValue;
}

void CRTCContext::sendOIEMeasurementTag(uint32_t nCurrentVectorID)
{
	if (m_bMeasurementTagging) {

		m_CurrentMeasurementTagInfo.m_VectorID = nCurrentVectorID;
		uint32_t nMeasurementTag = m_pMeasurementTagMap->addTag(m_CurrentMeasurementTagInfo);

		m_pScanLabSDK->n_set_free_variable_list(m_CardNo, 1, (uint32_t) (nMeasurementTag & ((1UL << 22) - 1)));
		m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	}

}

void CRTCContext::SetLaserPinOut(const bool bLaserOut1, const bool bLaserOut2)
{
	uint32_t nPins = 0;
	if (bLaserOut1)
		nPins |= 1;
	if (bLaserOut2)
		nPins |= 2;

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_set_laser_pin_out(m_CardNo, nPins);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::GetLaserPinIn(bool& bLaserOut1, bool& bLaserOut2)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	uint32_t nPins = m_pScanLabSDK->n_get_laser_pin_in(m_CardNo);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	bLaserOut1 = (nPins & 1UL) != 0;
	bLaserOut2 = (nPins & 2UL) != 0;
}

void CRTCContext::AddLaserPinOutToList(const bool bLaserOut1, const bool bLaserOut2)
{
	uint32_t nPins = 0;
	if (bLaserOut1)
		nPins |= 1;
	if (bLaserOut2)
		nPins |= 2;

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_set_laser_pin_out_list(m_CardNo, nPins);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::LaserSignalOff()
{
	// RTC6 manual p. 564: laser_signal_off is not executed while a list is running; the card
	// reports RTC6_BUSY then, and checkLastErrorOfCard throws.
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_laser_signal_off(m_CardNo);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
}

void CRTCContext::AddLaserSignalOffToList()
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_laser_signal_off_list(m_CardNo);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
}


void CRTCContext::AddWriteDigitalIOList(const LibMCDriver_ScanLab_uint32 nDigitalOutput)
{
	if (nDigitalOutput > 65535)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDDIGITALOUTPUTVALUE);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_write_io_port_list(m_CardNo, nDigitalOutput);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::AddWriteMaskedDigitalIOList(const LibMCDriver_ScanLab_uint32 nDigitalOutput, const LibMCDriver_ScanLab_uint32 nOutputMask)
{
	if (nDigitalOutput > 65535)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDDIGITALOUTPUTVALUE);
	if (nOutputMask > 65535)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDDIGITALOUTPUTMASK);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_write_io_port_mask_list(m_CardNo, nDigitalOutput, nOutputMask);

	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}


LibMCDriver_ScanLab_uint32 CRTCContext::ReadDigitalInputs()
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	// Only the lower 16 bits carry the digital input state (DIGITAL IN0..IN15).
	uint32_t nInputValue = m_pScanLabSDK->n_read_io_port(m_CardNo) & 0x0000FFFFUL;
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	return nInputValue;
}

bool CRTCContext::ReadDigitalInputBit(const LibMCDriver_ScanLab_uint32 nBitIndex)
{
	if (nBitIndex > 15)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM, "digital input bit index must be between 0 and 15");

	uint32_t nInputValue = ReadDigitalInputs();

	return (nInputValue & (1UL << nBitIndex)) != 0;
}


void CRTCContext::callSetTriggerOIE(uint32_t nPeriod)
{


	if (m_OIEOperationMode == LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion3) {

		std::array<uint32_t, 8> channelArray;
		for (uint32_t nIndex = 0; nIndex < 8; nIndex++) {
			if (nIndex < m_MCBSPSignalChannels.size())
				channelArray.at(nIndex) = m_MCBSPSignalChannels.at(nIndex);
			else
				channelArray.at(nIndex) = 0;
		}

		uint32_t nBufferRoundtripBit = 1UL << 31;

		m_pScanLabSDK->n_set_trigger8(m_CardNo, nPeriod | nBufferRoundtripBit, channelArray[0], channelArray[1], channelArray[2], channelArray[3], channelArray[4], channelArray[5], channelArray[6], channelArray[7]);
		m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
	}
	else {

		// Compatibility with Version less than 3 final.
		m_pScanLabSDK->n_set_trigger4(m_CardNo, nPeriod, 20, 21, 1, 2);
		m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
	}
}


void CRTCContext::EnableOIE()
{
	if (m_OIEOperationMode == LibMCDriver_ScanLab::eOIEOperationMode::OIENotInitialized)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_OIEHASNOTBEENINITIALIZED);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	sendFreeVariable0(1);

	m_pScanLabSDK->n_set_free_variable_list(m_CardNo, 1, 0);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	callSetTriggerOIE(1);


}

void CRTCContext::DisableOIE()
{
	if (m_OIEOperationMode == LibMCDriver_ScanLab::eOIEOperationMode::OIENotInitialized)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_OIEHASNOTBEENINITIALIZED);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	callSetTriggerOIE(0);

	sendFreeVariable0(0);

	m_pScanLabSDK->n_set_free_variable_list(m_CardNo, 1, 0);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

INLightAFXProfileSelector* CRTCContext::CreateNLightAFXBeamProfileSelector()
{
	if (m_pNLightAFXSelectorInstance.get () == nullptr)
		m_pNLightAFXSelectorInstance = std::make_shared <CNLightAFXProfileSelectorInstance> (m_pScanLabSDK, m_CardNo);

	return new CNLightAFXProfileSelector(m_pNLightAFXSelectorInstance);
}

IGPIOSequence* CRTCContext::AddGPIOSequence(const std::string& sIdentifier)
{
	auto iIter = m_GPIOSequences.find(sIdentifier);
	if (iIter != m_GPIOSequences.end())
		throw ELibMCDriver_ScanLabInterfaceException (LIBMCDRIVER_SCANLAB_ERROR_DUPLICATEGPIOSEQUENCEIDENTIFIER, sIdentifier);

	auto pInstance = std::make_shared<CGPIOSequenceInstance>(sIdentifier);

	m_GPIOSequences.insert(std::make_pair (sIdentifier, pInstance));

	return new CGPIOSequence (pInstance);
}

IGPIOSequence* CRTCContext::FindGPIOSequence(const std::string& sIdentifier, const bool bMustExist)
{
	auto iIter = m_GPIOSequences.find(sIdentifier);
	if (iIter != m_GPIOSequences.end())
		return new CGPIOSequence(iIter->second);
	
	if (bMustExist)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTFINDGPIOSEQUENCE, sIdentifier);

	return nullptr;
}

void CRTCContext::DeleteGPIOSequence(const std::string& sIdentifier)
{
	auto iIter = m_GPIOSequences.find(sIdentifier);
	if (iIter != m_GPIOSequences.end())
		m_GPIOSequences.erase(iIter);

}

void CRTCContext::WriteGPIOSequenceToList(const std::string& sIdentifier)
{
	auto iIter = m_GPIOSequences.find(sIdentifier);
	if (iIter == m_GPIOSequences.end())
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTFINDGPIOSEQUENCE, sIdentifier);

	iIter->second->writeToSDKList (m_pScanLabSDK.get (), m_CardNo);

}


void CRTCContext::StartOIEMeasurement()
{
	StartOIEMeasurementEx(false);
}

void CRTCContext::StartOIEMeasurementEx(bool bTriggerOnFlag)
{
	if (m_OIEOperationMode == LibMCDriver_ScanLab::eOIEOperationMode::OIENotInitialized)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_OIEHASNOTBEENINITIALIZED);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	

	uint32_t nFreeVariable = 0;

	switch (m_OIEOperationMode) {
	case LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion2:
		// Bit 8 triggers OIE Measurement Start
		sendFreeVariable0(1UL | (1UL << 8));
		break;

	case LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion3Compatibility:
	case LibMCDriver_ScanLab::eOIEOperationMode::OIEVersion3:
		// Bit 4 triggers OIE Measurement Start
		nFreeVariable = 1UL | (1UL << 4);

		// Bit 5 sets LaserON Trigger flag
		if (bTriggerOnFlag)
			nFreeVariable |= (1UL << 5);

		sendFreeVariable0(nFreeVariable);
		break;
	}
	
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);


}

void CRTCContext::StopOIEMeasurement()
{
	if (m_OIEOperationMode == LibMCDriver_ScanLab::eOIEOperationMode::OIENotInitialized)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_OIEHASNOTBEENINITIALIZED);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	sendFreeVariable0(1);

}

void CRTCContext::SetOIEPIDMode(const LibMCDriver_ScanLab_uint32 nOIEPIDIndex)
{
	if (m_OIEOperationMode == LibMCDriver_ScanLab::eOIEOperationMode::OIENotInitialized)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_OIEHASNOTBEENINITIALIZED);

	if (nOIEPIDIndex > 63)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_OIEPIDVARIABLEOUTOFBOUNDS);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	// That bitmask is 0xFFFFF03F (see documentation?)
	uint32_t nCurrentVariable0 = getCurrentFreeVariable0() & (0xffffffff ^ (63UL << 6));

	sendFreeVariable0 (nCurrentVariable0 | (nOIEPIDIndex << 6));



}

void CRTCContext::ClearOIEMeasurementTags()
{
	m_pMeasurementTagMap = std::make_shared<CRTCMeasurementTagMapInstance>();
}

LibMCDriver_ScanLab_uint32 CRTCContext::GetOIEMaxMeasurementTag()
{
	return m_pMeasurementTagMap->getSize ();
}


void CRTCContext::EnableOIEMeasurementTagging()
{
	m_bMeasurementTagging = true;
}

void CRTCContext::DisableOIEMeasurementTagging()
{
	m_bMeasurementTagging = false;
}

void CRTCContext::MapOIEMeasurementTag(const LibMCDriver_ScanLab_uint32 nMeasurementTag, LibMCDriver_ScanLab_uint32& nPartID, LibMCDriver_ScanLab_uint32& nProfileID, LibMCDriver_ScanLab_uint32& nSegmentID, LibMCDriver_ScanLab_uint32& nVectorID)
{
	sOIEMeasurementTagData tagData;
	if (m_pMeasurementTagMap->findTag (nMeasurementTag, tagData)) {
		nPartID = tagData.m_PartID;
		nSegmentID = tagData.m_SegmentID;
		nProfileID = tagData.m_ProfileID;
		nVectorID = tagData.m_VectorID;

	} else
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDOIEMEASUREMENTTAG, "Invalid OIE Measurement Tag" + std::to_string (nMeasurementTag));
}



IOIEMeasurementTagMap* CRTCContext::RetrieveOIEMeasurementTags()
{
	auto pCurrentInstance = m_pMeasurementTagMap;

	m_pMeasurementTagMap = std::make_shared<CRTCMeasurementTagMapInstance>();

	return new COIEMeasurementTagMap(pCurrentInstance);
}


void CRTCContext::DisableSkyWriting()
{
	m_pScanLabSDK->n_set_sky_writing_mode_list (m_CardNo, 0);
}

void CRTCContext::EnableSkyWritingMode1(const LibMCDriver_ScanLab_double dTimelag, const LibMCDriver_ScanLab_int64 nLaserOnShift, const LibMCDriver_ScanLab_int64 nNPrev, const LibMCDriver_ScanLab_int64 nNPost)
{
	if (dTimelag < 0.0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGTIMELAG);
	if ((nLaserOnShift < (int64_t)INT32_MIN) || (nLaserOnShift > (int64_t)INT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGLASERONSHIFT);
	if ((nNPrev < 0) || (nNPrev > (int64_t) UINT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGNPREV);
	if ((nNPost < 0) || (nNPost > (int64_t)UINT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGNPOST);

	m_pScanLabSDK->n_set_sky_writing_para_list(m_CardNo, dTimelag, (int32_t)nLaserOnShift, (uint32_t)nNPrev, (uint32_t)nNPost);
	m_pScanLabSDK->n_set_sky_writing_mode_list(m_CardNo, 1);
}

void CRTCContext::EnableSkyWritingMode2(const LibMCDriver_ScanLab_double dTimelag, const LibMCDriver_ScanLab_int64 nLaserOnShift, const LibMCDriver_ScanLab_int64 nNPrev, const LibMCDriver_ScanLab_int64 nNPost)
{
	if (dTimelag < 0.0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGTIMELAG);
	if ((nLaserOnShift < (int64_t)INT32_MIN) || (nLaserOnShift > (int64_t)INT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGLASERONSHIFT);
	if ((nNPrev < 0) || (nNPrev > (int64_t) UINT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGNPREV);
	if ((nNPost < 0) || (nNPost > (int64_t)UINT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGNPOST);

	m_pScanLabSDK->n_set_sky_writing_para_list(m_CardNo, dTimelag, (int32_t)nLaserOnShift, (uint32_t)nNPrev, (uint32_t)nNPost);
	m_pScanLabSDK->n_set_sky_writing_mode_list(m_CardNo, 2);
}

void CRTCContext::EnableSkyWritingMode3(const LibMCDriver_ScanLab_double dTimelag, const LibMCDriver_ScanLab_int64 nLaserOnShift, const LibMCDriver_ScanLab_int64 nNPrev, const LibMCDriver_ScanLab_int64 nNPost, const LibMCDriver_ScanLab_double dLimit)
{

	if (dTimelag < 0.0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGTIMELAG);
	if ((nLaserOnShift < (int64_t)INT32_MIN) || (nLaserOnShift > (int64_t)INT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGLASERONSHIFT);
	if ((nNPrev < 0) || (nNPrev > (int64_t) UINT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGNPREV);
	if ((nNPost < 0) || (nNPost > (int64_t)UINT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGNPOST);

	m_pScanLabSDK->n_set_sky_writing_para_list(m_CardNo, dTimelag, (int32_t) nLaserOnShift, (uint32_t) nNPrev, (uint32_t)nNPost);
	m_pScanLabSDK->n_set_sky_writing_limit_list(m_CardNo, dLimit);
	m_pScanLabSDK->n_set_sky_writing_mode_list(m_CardNo, 3);
}

void CRTCContext::EnableSkyWritingMode4(const LibMCDriver_ScanLab_double dTimelag, const LibMCDriver_ScanLab_int64 nLaserOnShift, const LibMCDriver_ScanLab_int64 nNPrev, const LibMCDriver_ScanLab_int64 nNPost, const LibMCDriver_ScanLab_double dLimit)
{

	if (dTimelag < 0.0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGTIMELAG);
	if ((nLaserOnShift < (int64_t)INT32_MIN) || (nLaserOnShift > (int64_t)INT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGLASERONSHIFT);
	if ((nNPrev < 0) || (nNPrev > (int64_t) UINT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGNPREV);
	if ((nNPost < 0) || (nNPost > (int64_t)UINT32_MAX))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDSKYWRITINGNPOST);

	m_pScanLabSDK->n_set_sky_writing_para_list(m_CardNo, dTimelag, (int32_t)nLaserOnShift, (uint32_t)nNPrev, (uint32_t)nNPost);
	m_pScanLabSDK->n_set_sky_writing_limit_list(m_CardNo, dLimit);
	m_pScanLabSDK->n_set_sky_writing_mode_list(m_CardNo, 4);
}


void CRTCContext::SetTransformationAngle(const LibMCDriver_ScanLab_double dAngleInDegrees)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_set_angle(m_CardNo, 1, dAngleInDegrees, 0);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::SetTransformationScale(const LibMCDriver_ScanLab_double dScaleFactor)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_set_scale(m_CardNo, 1, dScaleFactor, 0);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
}

void CRTCContext::SetTransformationOffset(const LibMCDriver_ScanLab_int32 nOffsetX, const LibMCDriver_ScanLab_int32 nOffsetY)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_set_offset(m_CardNo, 1, nOffsetX, nOffsetY, 0);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
}

void CRTCContext::SetTransformationMatrix(const LibMCDriver_ScanLab_double dM11, const LibMCDriver_ScanLab_double dM12, const LibMCDriver_ScanLab_double dM21, const LibMCDriver_ScanLab_double dM22)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_set_matrix(m_CardNo, 1, dM11, dM12, dM21, dM22, 0);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
}

bool CRTCContext::CheckScanheadConnection()
{
	uint32_t nHeadNoXY = 1;
	uint32_t nHeadNoZ = 2;
	
	uint32_t HeadStatus1 = m_pScanLabSDK->n_get_head_status(m_CardNo, nHeadNoXY);
	if ((HeadStatus1 & RTC6_BITFLAG_SCANHEADSTATUS_POWERFLAG) == 0)
	{
		return false;
	}

	uint32_t HeadStatus2 = m_pScanLabSDK->n_get_head_status(m_CardNo, nHeadNoZ);
	if ((HeadStatus2 & RTC6_BITFLAG_SCANHEADSTATUS_POWERFLAG) == 0)
	{
		return false;
	}

	return true;
}

IRTCRecording* CRTCContext::PrepareRecording(const bool bKeepInMemory, const bool bEnableScanheadFeedback, const bool bEnableBacktransformation)
{
	auto pCryptoContext = m_pDriverEnvironment->CreateCryptoContext();
	std::string sUUID = pCryptoContext->CreateUUID();
	// The shared flag lets executeListWithRecording() know when the streamed microvector download
	// has already started list execution, so it must not issue a second execute_list_pos.
	auto pInstance = std::make_shared<CRTCRecordingInstance>(sUUID, m_pScanLabSDK, m_CardNo, m_dCorrectionFactor, m_dZCorrectionFactor, RTC_CHUNKSIZE_DEFAULT, bEnableScanheadFeedback, bEnableBacktransformation, m_pMicrovectorStreamExecutionStarted, m_pMicrovectorStreamDownloadActive);

	std::lock_guard<std::mutex> guard(m_RecordingsMutex);

	if (bKeepInMemory)
		m_Recordings.insert(std::make_pair (pInstance->getUUID(), pInstance));

	return new CRTCRecording(pInstance);
}

bool CRTCContext::HasRecording(const std::string& sUUID)
{
	std::lock_guard<std::mutex> guard(m_RecordingsMutex);

	auto iIter = m_Recordings.find(sUUID);
	return (iIter != m_Recordings.end());
}

IRTCRecording* CRTCContext::FindRecording(const std::string& sUUID)
{
	auto pCryptoContext = m_pDriverEnvironment->CreateCryptoContext();
	std::string sNormalizedUUID = pCryptoContext->NormalizeUUIDString(sUUID);

	std::lock_guard<std::mutex> guard(m_RecordingsMutex);

	auto iIter = m_Recordings.find(sNormalizedUUID);
	if (iIter != m_Recordings.end())
	{
		return new CRTCRecording(iIter->second);
	}
	else
	{
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTFINDRECORDING, "Could not find recording: " + sNormalizedUUID);
	}

}

bool CRTCContext::ClearRecording(const std::string& sUUID)
{
	auto pCryptoContext = m_pDriverEnvironment->CreateCryptoContext();
	std::string sNormalizedUUID = pCryptoContext->NormalizeUUIDString(sUUID);

	std::lock_guard<std::mutex> guard(m_RecordingsMutex);

	auto iIter = m_Recordings.find(sNormalizedUUID);
	if (iIter != m_Recordings.end())
	{
		iIter->second->clear();
		m_Recordings.erase(iIter);
		return true;
	}
	else
	{
		return false;
	}
}

void CRTCContext::ClearAllRecordings()
{
	std::lock_guard<std::mutex> guard(m_RecordingsMutex);
	for (auto iIter : m_Recordings)
		iIter.second->clear();

	m_Recordings.clear();
}


/*void CRTCContext::PrepareRecording()
{
	bool bCheckIfScanHeadIsConnected = false;

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	m_HeadTransform.resize(528520 * 4);
	
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_upload_transform(m_CardNo, 1, m_HeadTransform.data()));
	 
	double CalibrationFactorXY = m_dCorrectionFactor; 

	uint32_t nHeadNoXY = 1;
	uint32_t nHeadNoZ = 2;
	uint32_t nAxisX = 1;
	uint32_t nAxisY = 2;
	uint32_t nAxisZ = 1;

	// check whether scan head is connected
	if (bCheckIfScanHeadIsConnected) {

		// TODO: Check Head Status bits
		uint32_t HeadStatus1 = m_pScanLabSDK->n_get_head_status(m_CardNo, nHeadNoXY);
		if (!HeadStatus1)
		{
			throw std::runtime_error("head status 1 invalid");
		}

		uint32_t HeadStatus2 = m_pScanLabSDK->n_get_head_status(m_CardNo, nHeadNoZ);
		if (!HeadStatus2)
		{
			throw std::runtime_error("head status 2 invalid");
		} 
	}

	uint32_t ControlCommand = 0x0501; // activates actual position recording
	//activate porition recording for each axis induvidually, x-axis = 1, y-axis = 2
	m_pScanLabSDK->n_control_command(m_CardNo, nHeadNoXY, nAxisX, ControlCommand);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_control_command(m_CardNo, nHeadNoXY, nAxisY, ControlCommand);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_control_command(m_CardNo, nHeadNoZ, nAxisZ, ControlCommand);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_control_command(m_CardNo, nHeadNoZ, 2, ControlCommand);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::EnableRecording ()
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	//m_pScanLabSDK->n_set_trigger4(m_CardNo, 1, 1, 2, 4, 32); // record signals: 1=StatusAX (actual x position of first scanhead), 2=StatusAY (actual y position of first scanhead), 0=LaserOn
	m_pScanLabSDK->n_set_trigger4(m_CardNo, 1, 7, 8, 52, 0); // 
	//m_pScanLabSDK->n_set_trigger4(m_CardNo, 1, 10, 11, 12, 0); // 
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::DisableRecording()
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_long_delay(m_CardNo, 1200); // add long delay ~ TODO: tracking error or preview time
	m_pScanLabSDK->n_set_trigger4(m_CardNo, 0, 1, 2, 4, 32); // deactivates signal recording
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

constexpr uint32_t MAXMESPOSITION = (1 << 23) - 1;

uint32_t CRTCContext::saveRecordedDataBlock(std::ofstream& MyFile, uint32_t DataStart, uint32_t DataEnd, double CalibrationFactorXY)
{
	uint32_t Error = 0;
	uint32_t nDataLength = DataEnd - DataStart;

	m_pDriverEnvironment->LogMessage("Saving RTC data block from " + std::to_string(DataStart) + " to " + std::to_string(DataEnd));

	if (nDataLength > 0) {

		std::vector<std::vector<int32_t>> ChannelData;
		std::vector<std::vector<int32_t>> ChannelDataTransformed;
		ChannelData.resize(4);

		for (int64_t Channel = 1; Channel < 5; Channel++)
		{
			ChannelData[Channel - 1].resize(nDataLength);
			m_pScanLabSDK->n_get_waveform_offset(m_CardNo, (uint32_t)Channel, DataStart, nDataLength, ChannelData[Channel - 1].data ());
			m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
		}


		for (uint32_t nDataIndex = 0; nDataIndex < nDataLength; nDataIndex++) {
			// Apply BackTransformation XY
			m_pScanLabSDK->checkError(m_pScanLabSDK->transform(&ChannelData[0].at(nDataIndex), &ChannelData[1].at(nDataIndex), m_HeadTransform.data(), 0));

			// Apply BackTransformation Z
			int32_t nDummy = 0;
			m_pScanLabSDK->checkError(m_pScanLabSDK->transform(&ChannelData[2].at(nDataIndex), &nDummy, m_HeadTransform.data(), 1));

			MyFile << ChannelData[0][nDataIndex] << ", " << ChannelData[1][nDataIndex] << ", " << ChannelData[2][nDataIndex] << ", " << ChannelData[3][nDataIndex] << std::endl;
		}

	}
	return Error;

}

std::string return_current_time_and_date()
{
	auto now = std::chrono::system_clock::now();
	auto in_time_t = std::chrono::system_clock::to_time_t(now);

	std::stringstream ss;
	ss << std::put_time(std::localtime(&in_time_t), "%Y_%m_%d_%H_%M_%S_");
	return ss.str();
}

void CRTCContext::ExecuteListWithRecording(const LibMCDriver_ScanLab_uint32 nListIndex, const LibMCDriver_ScanLab_uint32 nPosition)
{
	m_pScanLabSDK->n_execute_list_pos(m_CardNo, nListIndex, nPosition);
	m_pScanLabSDK->checkError(m_pScanLabSDK->n_get_last_error(m_CardNo));

	uint32_t Busy, Position, MesBusy, MesPosition;
	uint32_t LastPosition = 0;
	uint32_t Increment = 100000;

	std::string sFileName = "c:/temp/recording_out_" + return_current_time_and_date() + ".csv";
	m_pDriverEnvironment->LogMessage("Creating RTC recording file: " + sFileName);

	std::ofstream MyFile;
	MyFile.open(sFileName, std::ios::out);
	if (!MyFile.is_open())
		throw std::runtime_error("could not create file");

	double CalibrationFactorXY = m_dCorrectionFactor;

	m_pDriverEnvironment->LogMessage("Waiting for RTC measurement to start");
	do // Wait for measurement to start
	{
		m_pScanLabSDK->n_measurement_status(m_CardNo, &MesBusy, &MesPosition);
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	} while ((MesBusy == 0) && (MesPosition == (uint32_t)-1));

	do   //blockwise data polling
	{

		m_pScanLabSDK->n_get_status(m_CardNo, &Busy, &Position);
		m_pScanLabSDK->n_measurement_status(m_CardNo, &MesBusy, &MesPosition);
		m_pDriverEnvironment->LogMessage("RTC status: busy=" + std::to_string(Busy)
			+ ", position=" + std::to_string(Position)
			+ ", measurement busy=" + std::to_string(MesBusy)
			+ ", measurement position=" + std::to_string(MesPosition));

		if (MesPosition > LastPosition + Increment)
		{
			saveRecordedDataBlock(MyFile, LastPosition, LastPosition + Increment, CalibrationFactorXY);
			LastPosition += Increment;
		}
		else if (MesPosition < LastPosition)
		{
			saveRecordedDataBlock(MyFile, LastPosition, MAXMESPOSITION, CalibrationFactorXY);
			LastPosition = 0;
		}
		else {
			if (!MesBusy) {
				saveRecordedDataBlock(MyFile, LastPosition, MesPosition, CalibrationFactorXY);
				LastPosition = MesPosition;
			}
		}

		std::this_thread::sleep_for(std::chrono::milliseconds(10));

		m_pScanLabSDK->n_measurement_status(m_CardNo, &MesBusy, &MesPosition);

	} while (MesBusy || (MesPosition != LastPosition));           // Wait for the job to be finished executing

}  */

void CRTCContext::EnableTimelagCompensation(const LibMCDriver_ScanLab_uint32 nTimeLagXYInMicroseconds, const LibMCDriver_ScanLab_uint32 nTimeLagZInMicroseconds)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	if (nTimeLagXYInMicroseconds % 10 != 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_TIMELAGMUSTBEAMULTIPLEOF10);
	if (nTimeLagZInMicroseconds % 10 != 0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_TIMELAGMUSTBEAMULTIPLEOF10);

	uint32_t nTimeLagXYInTicks = nTimeLagXYInMicroseconds / 10;
	uint32_t nTimeLagZInTicks = nTimeLagZInMicroseconds / 10;
	
	m_pScanLabSDK->n_set_timelag_compensation(m_CardNo, 1, nTimeLagXYInTicks, nTimeLagZInTicks);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::DisableTimelagCompensation()
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_set_timelag_compensation(m_CardNo, 1, 0, 0);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}


void CRTCContext::SetLaserOrigin(const LibMCDriver_ScanLab_double dOriginX, const LibMCDriver_ScanLab_double dOriginY)
{
	m_dLaserOriginX = dOriginX;
	m_dLaserOriginY = dOriginY;
}

void CRTCContext::GetLaserOrigin(LibMCDriver_ScanLab_double& dOriginX, LibMCDriver_ScanLab_double& dOriginY)
{
	dOriginX = m_dLaserOriginX;
	dOriginY = m_dLaserOriginY;

}

void CRTCContext::SetLaserField(const LibMCDriver_ScanLab_double dMinX, const LibMCDriver_ScanLab_double dMinY, const LibMCDriver_ScanLab_double dMaxX, const LibMCDriver_ScanLab_double dMaxY)
{	
	if ((dMinX >= dMaxX) || (dMinY >= dMaxY))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERFIELDCOORDINATES);

	updateLaserField(dMinX, dMaxX, dMinY, dMaxY);

	m_bHasLaserField = true;


}

bool CRTCContext::GetLaserField(LibMCDriver_ScanLab_double& dMinX, LibMCDriver_ScanLab_double& dMinY, LibMCDriver_ScanLab_double& dMaxX, LibMCDriver_ScanLab_double& dMaxY)
{
	dMinX = m_dLaserFieldMinX;
	dMaxX = m_dLaserFieldMaxX;
	dMinY = m_dLaserFieldMinY;
	dMaxY = m_dLaserFieldMaxY;
	return m_bHasLaserField;
}



void CRTCContext::ResetLaserField()
{
	m_bHasLaserField = false;
	m_dLaserFieldMinX = 0.0;
	m_dLaserFieldMaxX = 0.0;
	m_dLaserFieldMinY = 0.0;
	m_dLaserFieldMaxY = 0.0;

	clearLaserField();
}

void CRTCContext::EnableRangeChecking()
{
	if (!m_bHasLaserField)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_NOLASERFIELDSET);

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_range_checking(m_CardNo, 1, 2, 4);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::DisableRangeChecking()
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_range_checking(m_CardNo, 0, 0, 0);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::updateLaserField(double dMinXInMM, double dMaxXInMM, double dMinYInMM, double dMaxYInMM)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	int64_t nMinX = (int64_t)(round(dMinXInMM * m_dCorrectionFactor));
	int64_t nMaxX = (int64_t)(round(dMaxXInMM * m_dCorrectionFactor));
	int64_t nMinY = (int64_t)(round(dMinYInMM * m_dCorrectionFactor));
	int64_t nMaxY = (int64_t)(round(dMaxYInMM * m_dCorrectionFactor));

	if (nMinX < SCANLAB_LASERFIELD_MINIMUMUNITS)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERFIELDCOORDINATES);
	if (nMinY < SCANLAB_LASERFIELD_MINIMUMUNITS)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERFIELDCOORDINATES);
	if (nMaxX > SCANLAB_LASERFIELD_MAXIMUMUNITS)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERFIELDCOORDINATES);
	if (nMaxY > SCANLAB_LASERFIELD_MAXIMUMUNITS)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERFIELDCOORDINATES);
	if (nMaxX <= nMinX)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERFIELDCOORDINATES);
	if (nMaxY <= nMinY)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDLASERFIELDCOORDINATES);

	m_pScanLabSDK->n_set_fly_limits(m_CardNo, (int32_t)nMinX, (int32_t)nMaxX, (int32_t)nMinY, (int32_t)nMaxY);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	m_dLaserFieldMinX = dMinXInMM;
	m_dLaserFieldMaxX = dMaxXInMM;
	m_dLaserFieldMinY = dMinYInMM;
	m_dLaserFieldMaxY = dMaxYInMM;

}

void CRTCContext::clearLaserField()
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_set_fly_limits(m_CardNo, SCANLAB_LASERFIELD_MINIMUMUNITS, SCANLAB_LASERFIELD_MAXIMUMUNITS, SCANLAB_LASERFIELD_MINIMUMUNITS, SCANLAB_LASERFIELD_MAXIMUMUNITS);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
}




void CRTCContext::EnableMarkOnTheFly2D(const LibMCDriver_ScanLab_double dScaleXInMMperEncoderStep, const LibMCDriver_ScanLab_double dScaleYInMMperEncoderStep)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	double dBitsPerMM = m_dCorrectionFactor;

	double dScaleXInBitsPerEncoderStep = dScaleXInMMperEncoderStep * dBitsPerMM;
	double dScaleYInBitsPerEncoderStep = dScaleYInMMperEncoderStep * dBitsPerMM;

	double dAbsScaleX = abs(dScaleXInBitsPerEncoderStep);
	double dAbsScaleY = abs(dScaleYInBitsPerEncoderStep);
	if ((dAbsScaleX < (1.0 / 256.0)) || (dAbsScaleX > 16000.0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDENCODERSCALINGINX);
	if ((dAbsScaleY < (1.0 / 256.0)) || (dAbsScaleY > 16000.0))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDENCODERSCALINGINY);

	// Reset Laser position to be sure we are in scope.
	m_pScanLabSDK->n_set_fly_2d(m_CardNo, 0.0, 0.0);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_jump_abs(m_CardNo, 0, 0);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
	m_nCurrentScanPositionX = 0;
	m_nCurrentScanPositionY = 0;

	m_pScanLabSDK->n_init_fly_2d(m_CardNo, 0, 0, 0);
	m_pScanLabSDK->n_set_fly_2d(m_CardNo, dScaleXInBitsPerEncoderStep, dScaleYInBitsPerEncoderStep);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	m_dScaleXInBitsPerEncoderStep = dScaleXInBitsPerEncoderStep;
	m_dScaleYInBitsPerEncoderStep = dScaleYInBitsPerEncoderStep;

	m_b2DMarkOnTheFlyEnabled = true;

}

void CRTCContext::DisableMarkOnTheFly2D()
{
	
	m_b2DMarkOnTheFlyEnabled = false;

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);

	m_pScanLabSDK->n_fly_return(m_CardNo, 0, 0);
	m_nCurrentScanPositionX = 0;
	m_nCurrentScanPositionY = 0;
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
}

void CRTCContext::EnableOIEPIDControl()
{
	m_bEnableOIEPIDControl = true;
}

void CRTCContext::DisableOIEPIDControl()
{
	m_bEnableOIEPIDControl = false;
}


bool CRTCContext::MarkOnTheFly2DIsEnabled()
{
	return m_b2DMarkOnTheFlyEnabled;
}

void CRTCContext::AddLayerToList(LibMCEnv::PToolpathLayer pLayer, bool bFailIfNonAssignedDataExists)
{

	if (pLayer.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	int64_t nAttributeFilterValue = 0;
	std::string sAttributeFilterNameSpace;
	std::string sAttributeFilterName;
	m_pOwnerData->getAttributeFilters(sAttributeFilterNameSpace, sAttributeFilterName, nAttributeFilterValue);
	uint32_t nAttributeFilterID = 0;
	if ((!sAttributeFilterNameSpace.empty()) && (!sAttributeFilterName.empty())) {
		nAttributeFilterID = pLayer->FindCustomSegmentAttributeID(sAttributeFilterNameSpace, sAttributeFilterName);
	}

	LibMCDriver_ScanLab::eOIERecordingMode oieRecordingMode = m_pOwnerData->getOIERecordingMode ();

	addLayerToListEx(pLayer, oieRecordingMode, nAttributeFilterID, nAttributeFilterValue, bFailIfNonAssignedDataExists);
}

void CRTCContext::addGPIOSequenceToList(const std::string& sSequenceName)
{
	auto iIter = m_GPIOSequences.find(sSequenceName);
	if (iIter == m_GPIOSequences.end ())
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_COULDNOTFINDGPIOSEQUENCE, "Could not find GPIO sequence: " + sSequenceName);

	auto pSequence = iIter->second;
	if (pSequence->getAutomaticSelection () == false)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SELECTEDGPIOSEQUENCEISDISABLED, "Selected GPIO sequence is disabled: " + sSequenceName);

	pSequence->writeToSDKList(m_pScanLabSDK.get(), m_CardNo);

}


double readSkywritingLimitInCosine(LibMCEnv::CToolpathLayer * pLayer, uint32_t nSegmentIndex)
{
	double dSkywritingLimit_Cosine = pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "limit", -100.0);
	double dSkywritingLimit_Degree = pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "limit_degree", -100.0);

	bool bCosineIsInRange = (dSkywritingLimit_Cosine >= -1.0) && (dSkywritingLimit_Cosine <= 1.0);
	bool bDegreeIsInRange = (dSkywritingLimit_Degree >= 0.0) && (dSkywritingLimit_Degree <= 180.0);

	if (!bCosineIsInRange && !bDegreeIsInRange)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDORNOSKYWRITINGLIMITPROVIDEDINPROFILE);
	
	if (bCosineIsInRange) {
		// Cosine is given
		return dSkywritingLimit_Cosine;

	}
	else if (bDegreeIsInRange) {
		// Degree is given
		return cos (dSkywritingLimit_Degree / 180.0 * 3.14159265358979);
	}
	else {
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SKYWRITINGLIMITPROVIDEDTWICEINPROFILE);
	}

}

double readSkywritingTimeLagInMicroseconds(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex)
{
	double dSkywritingTimelag = pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "timelag", -100.0);
	double dSkywritingTimelag_us = pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "timelag_us", -100.0);

	bool bTimelagIsInRange = (dSkywritingTimelag >= 0.0) && (dSkywritingTimelag <= 1000000.0);
	bool bTimelagUsIsInRange = (dSkywritingTimelag_us >= 0.0) && (dSkywritingTimelag_us <= 1000000.0);

	if (!bTimelagIsInRange && !bTimelagUsIsInRange)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDORNOSKYWRITINGTIMELAGPROVIDEDINPROFILE);

	if (bTimelagIsInRange) {
		// Cosine is given
		return dSkywritingTimelag;

	}
	else if (bTimelagUsIsInRange) {
		// Degree is given
		return dSkywritingTimelag_us;
	}
	else {
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SKYWRITINGTIMELAGPROVIDEDTWICEINPROFILE);
	}
}

int64_t readSkywritingLaserOnShiftIn64thus(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex)
{
	int64_t nLaserOnShiftIn64thus = pLayer->GetSegmentProfileIntegerValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "laseronshift", -10000000);
	double nLaserOnShiftInus = pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "laseronshift_us", -10000000.0);

	bool bLaserOnShiftIsInRange = (nLaserOnShiftIn64thus > -1000000) && (nLaserOnShiftIn64thus < 1000000);
	bool bLaserOnShiftUsIsInRange = (nLaserOnShiftInus > -1000000.0) && (nLaserOnShiftInus < 1000000.0);

	if (!bLaserOnShiftIsInRange && !bLaserOnShiftUsIsInRange)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDORNOSKYWRITINGLASERONSHIFTPROVIDEDINPROFILE);

	if (bLaserOnShiftIsInRange) {
		return nLaserOnShiftIn64thus;
	}
	else if (bLaserOnShiftUsIsInRange) {
		// Microseconds is given
		return (int64_t) round(nLaserOnShiftInus * 64.0);
	}
	else {
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SKYWRITINGLASERONSHIFTPROVIDEDTWICEINPROFILE);
	}
}


void updateMinimumJumpDistanceOverride(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex, double dBitsPerMM, CRTCJumpFilter* pJumpFilter)
{
	bool bHasValueInMM = pLayer->SegmentProfileHasValue(nSegmentIndex, RTCJUMPFILTER_PROFILENAMESPACE, RTCJUMPFILTER_PROFILEVALUE_MM);
	bool bHasValueInBits = pLayer->SegmentProfileHasValue(nSegmentIndex, RTCJUMPFILTER_PROFILENAMESPACE, RTCJUMPFILTER_PROFILEVALUE_BITS);

	double dValueInMM = 0.0;
	if (bHasValueInMM)
		dValueInMM = pLayer->GetSegmentProfileDoubleValue(nSegmentIndex, RTCJUMPFILTER_PROFILENAMESPACE, RTCJUMPFILTER_PROFILEVALUE_MM);

	double dValueInBits = 0.0;
	if (bHasValueInBits)
		dValueInBits = pLayer->GetSegmentProfileDoubleValue(nSegmentIndex, RTCJUMPFILTER_PROFILENAMESPACE, RTCJUMPFILTER_PROFILEVALUE_BITS);

	double dMinimumJumpDistanceInMM = 0.0;
	switch (CRTCJumpFilter::resolveSegmentOverride(bHasValueInMM, dValueInMM, bHasValueInBits, dValueInBits, dBitsPerMM, dMinimumJumpDistanceInMM)) {
	case eRTCJumpFilterOverride::Valid:
		pJumpFilter->setSegmentOverride(dMinimumJumpDistanceInMM);
		break;
	case eRTCJumpFilterOverride::NoOverride:
		pJumpFilter->clearSegmentOverride();
		break;
	case eRTCJumpFilterOverride::ProvidedTwice:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_MINIMUMJUMPDISTANCEPROVIDEDTWICEINPROFILE);
	default:
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDMINIMUMJUMPDISTANCEINPROFILE, "Invalid minimum jump distance in profile of segment " + std::to_string(nSegmentIndex));
	}
}

int64_t readSkywritingRunInPhaseInBits(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex)
{
	// We think 1 Million should be enough, even if RTC Documentation says it can go up to 2^32
	int64_t nMaxNPrev = 1000000;

	// See RTC Documentation set_sky_writing_para for details about the interpretation of the delays
	double dFactor = 10.0;

	int64_t nPrevInBits = pLayer->GetSegmentProfileIntegerValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "nprev", -10000000);
	double nPrevInMicroseconds = pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "nprev_us", -10000000);

	bool bPrevInBitsIsInRange = (nPrevInBits >= 0) && (nPrevInBits < nMaxNPrev);
	bool bPrevInMicrosecondsIsInRange = (nPrevInMicroseconds >= 0.0) && (nPrevInMicroseconds < (nMaxNPrev * dFactor));

	if (!bPrevInBitsIsInRange && !bPrevInMicrosecondsIsInRange)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDORNOSKYWRITINGNPREVPROVIDEDINPROFILE);

	if (bPrevInBitsIsInRange) {
		return nPrevInBits;
	}
	else if (bPrevInMicrosecondsIsInRange) {
		// Microseconds is given
		return (int64_t)round(nPrevInMicroseconds / dFactor);
	}
	else {
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SKYWRITINGNPREVPROVIDEDTWICEINPROFILE);
	}
}


int64_t readSkywritingRunOutPhaseInBits(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex)
{
	// We think 1 Million should be enough, even if RTC Documentation says it can go up to 2^32
	int64_t nMaxNPost = 1000000;

	// See RTC Documentation set_sky_writing_para for details about the interpretation of the delays
	double dFactor = 10.0;

	int64_t nPostInBits = pLayer->GetSegmentProfileIntegerValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "npost", -10000000);
	double nPostInMicroseconds = pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "npost_us", -10000000);

	bool bPostInBitsIsInRange = (nPostInBits >= 0) && (nPostInBits < nMaxNPost);
	bool bPostInMicrosecondsIsInRange = (nPostInMicroseconds >= 0.0) && (nPostInMicroseconds < (nMaxNPost * dFactor));

	if (!bPostInBitsIsInRange && !bPostInMicrosecondsIsInRange)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDORNOSKYWRITINGNPOSTPROVIDEDINPROFILE);

	if (bPostInBitsIsInRange) {
		return nPostInBits;
	}
	else if (bPostInMicrosecondsIsInRange) {
		// Microseconds is given
		return (int64_t)round(nPostInMicroseconds / dFactor);
	}
	else {
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SKYWRITINGNPOSTPROVIDEDTWICEINPROFILE);
	}
}

void CRTCContext::validateProfileModifiersOfLayer(LibMCEnv::CToolpathLayer* pLayer)
{
	if (pLayer == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	int64_t nCurrentLaserIndex = GetLaserIndex();

	std::set<std::string> checkedProfiles;
	uint32_t nSegmentCount = pLayer->GetSegmentCount();
	for (uint32_t nSegmentIndex = 0; nSegmentIndex < nSegmentCount; nSegmentIndex++) {
		std::string sProfileUUID = pLayer->GetSegmentProfileUUID(nSegmentIndex);
		if (!checkedProfiles.insert(sProfileUUID).second)
			continue;

		int64_t nLaserIndexOfProfile = (int64_t)round(pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "", "laserindex", 0));

		if ((m_LaserPowerPolicy == eLaserPowerPolicy::Strict) && (nLaserIndexOfProfile == nCurrentLaserIndex) && pLayer->SegmentProfileHasValue(nSegmentIndex, "", "laserpower"))
			checkLaserPowerIsInCalibratedRange(pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower), sProfileUUID);

		if (nLaserIndexOfProfile == nCurrentLaserIndex)
			resolvePowerRampSettingsOfSegment(pLayer, nSegmentIndex);

		uint32_t nModifierCount = pLayer->GetSegmentProfileModifierCount(nSegmentIndex);
		for (uint32_t nModifierIndex = 0; nModifierIndex < nModifierCount; nModifierIndex++) {
			std::string sNamespace;
			std::string sValueName;
			LibMCEnv::eToolpathProfileModificationType modificationType = LibMCEnv::eToolpathProfileModificationType::NoModification;
			LibMCEnv::eToolpathProfileModificationFactor modificationFactor = LibMCEnv::eToolpathProfileModificationFactor::Unknown;
			double dMinValue = 0.0;
			double dMaxValue = 0.0;
			pLayer->GetSegmentProfileModifierInfo(nSegmentIndex, nModifierIndex, sNamespace, sValueName, modificationType, modificationFactor, dMinValue, dMaxValue);

			if (modificationType == LibMCEnv::eToolpathProfileModificationType::NoModification)
				continue;

			std::string sAttribute = sNamespace.empty() ? sValueName : (sNamespace + ":" + sValueName);
			if (!(sNamespace.empty() && (sValueName == "laserpower")))
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_UNSUPPORTEDPROFILEMODIFIER, "profile " + sProfileUUID + " modifies " + sAttribute);

			if (modificationFactor == LibMCEnv::eToolpathProfileModificationFactor::Unknown)
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_UNSUPPORTEDPROFILEMODIFIER, "profile " + sProfileUUID + " has an unknown modification factor for " + sAttribute);

			// Every modulated value lies between the min and max value of the modifier.
			if ((m_LaserPowerPolicy == eLaserPowerPolicy::Strict) && (nLaserIndexOfProfile == nCurrentLaserIndex)) {
				double dPercent = 0.0;
				if (!m_pPowerMapping->mapLaserPowerFromWattsToPercent(dMinValue, dPercent) || !m_pPowerMapping->mapLaserPowerFromWattsToPercent(dMaxValue, dPercent))
					throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_MODIFIEDLASERPOWEROUTOFRANGE, "profile " + sProfileUUID + " modulates the laser power between " + std::to_string(dMinValue) + " W and " + std::to_string(dMaxValue) + " W");
			}
		}
	}
}

bool CRTCContext::evaluatePolylinePowerModulation(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex, std::vector<double>& linePowersInPercent)
{
	linePowersInPercent.clear();
	if (pLayer->GetSegmentProfileTypedModificationType(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower) == LibMCEnv::eToolpathProfileModificationType::NoModification)
		return false;

	std::vector<double> linePowersInWatts;
	pLayer->EvaluateTypedPolylineProfileModifier(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower, linePowersInWatts);

	linePowersInPercent.resize(linePowersInWatts.size());
	for (size_t nLineIndex = 0; nLineIndex < linePowersInWatts.size(); nLineIndex++)
		m_pPowerMapping->mapLaserPowerFromWattsToPercent(linePowersInWatts[nLineIndex], linePowersInPercent[nLineIndex]);

	return true;
}

sRTCPowerRampSettings CRTCContext::getPowerRampSettings()
{
	return { m_dPowerRampStepLengthInMM, (m_PowerRampSubdivision == ePowerRampSubdivision::Always), m_dPowerRampToleranceInWatts };
}

sRTCPowerRampSettings CRTCContext::resolvePowerRampSettingsOfSegment(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex)
{
	auto profileValues = CRTCPowerRamp::readProfileValues(pLayer, nSegmentIndex);

	sRTCPowerRampSettings resolvedSettings = { 0.0, false, 0.0 };
	auto result = CRTCPowerRamp::resolveSegmentSettings(profileValues, getPowerRampSettings(), resolvedSettings);
	if (result != eRTCPowerRampOverride::Valid)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOWERRAMPINPROFILE, "profile " + pLayer->GetSegmentProfileUUID(nSegmentIndex) + " has an invalid power ramp " + CRTCPowerRamp::getOverrideErrorMessage(result, profileValues));

	return resolvedSettings;
}

bool CRTCContext::evaluateHatchPowerModulation(LibMCEnv::CToolpathLayer* pLayer, uint32_t nSegmentIndex, const std::vector<sHatch2D>& hatches, CRTCPowerRampList& powerRamps)
{
	powerRamps.clear();

	auto modificationType = pLayer->GetSegmentProfileTypedModificationType(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower);
	if (modificationType == LibMCEnv::eToolpathProfileModificationType::NoModification)
		return false;

	auto powerRampSettings = resolvePowerRampSettingsOfSegment(pLayer, nSegmentIndex);

	std::vector<double> startPowersInWatts;
	std::vector<double> endPowersInWatts;
	pLayer->EvaluateTypedHatchProfileModifier(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower, startPowersInWatts, endPowersInWatts);
	if ((startPowersInWatts.size() != hatches.size()) || (endPowersInWatts.size() != hatches.size()))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT, "hatch power count does not match hatch count");

	std::vector<uint32_t> subInterpolationCounts;
	std::vector<LibMCEnv::sHatch2DSubInterpolationData> subInterpolationData;
	if (modificationType == LibMCEnv::eToolpathProfileModificationType::NonlinearModification) {
		pLayer->EvaluateTypedHatchProfileInterpolation(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower, subInterpolationCounts, subInterpolationData);
		if (!subInterpolationCounts.empty() && (subInterpolationCounts.size() != hatches.size()))
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT, "hatch interpolation count does not match hatch count");
	}

	std::vector<sRTCPowerRampSupportPoint> supportPoints;
	std::vector<sRTCPowerRampStep> steps;
	size_t nSubInterpolationOffset = 0;

	for (size_t nHatchIndex = 0; nHatchIndex < hatches.size(); nHatchIndex++) {
		supportPoints.clear();
		if (!subInterpolationCounts.empty()) {
			size_t nSubInterpolationCount = subInterpolationCounts[nHatchIndex];
			if (nSubInterpolationOffset + nSubInterpolationCount > subInterpolationData.size())
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT, "hatch interpolation data overflow");

			for (size_t nSubIndex = 0; nSubIndex < nSubInterpolationCount; nSubIndex++) {
				auto& subData = subInterpolationData[nSubInterpolationOffset + nSubIndex];
				supportPoints.push_back({ subData.m_Parameter, subData.m_Value });
			}
			nSubInterpolationOffset += nSubInterpolationCount;
		}

		auto& hatch = hatches[nHatchIndex];
		double dDeltaX = (double)hatch.m_X2 - (double)hatch.m_X1;
		double dDeltaY = (double)hatch.m_Y2 - (double)hatch.m_Y1;
		double dLengthInMM = sqrt(dDeltaX * dDeltaX + dDeltaY * dDeltaY);

		CRTCPowerRamp::computeSteps(dLengthInMM, startPowersInWatts[nHatchIndex], endPowersInWatts[nHatchIndex], supportPoints.data(), supportPoints.size(), powerRampSettings, steps);

		for (auto& step : steps) {
			double dPowerInPercent = 0.0;
			m_pPowerMapping->mapLaserPowerFromWattsToPercent(step.m_dValue, dPowerInPercent);
			step.m_dValue = dPowerInPercent;
		}

		powerRamps.addElement(steps);
	}

	return true;
}

uint32_t CRTCContext::segmentWaitTimeInTicks(double dWaitTimeInMicroseconds)
{
	double dTicks = round(dWaitTimeInMicroseconds * 0.1);
	if (!(dTicks > 0.0))
		return 0;
	if (dTicks > (double)(RTCCONTEXT_MAXSEGMENTDELAY_ONEHOURIN100KHZ))
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SEGMENTDELAYEXCEEDSONEHOUR);

	return (uint32_t)dTicks;
}

void CRTCContext::addLayerToListEx(LibMCEnv::PToolpathLayer pLayer, eOIERecordingMode oieRecordingMode, uint32_t nAttributeFilterID, int64_t nAttributeFilterValue, bool bFailIfNonAssignedDataExists)
{
	if (pLayer.get() == nullptr)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPARAM);

	// Before the first list command, so that a rejected layer leaves the list untouched.
	validateProfileModifiersOfLayer(pLayer.get());

	double dUnits = pLayer->GetUnits();

	std::vector<double> linePowersInPercent;
	CRTCPowerRampList hatchPowerRamps;

	switch (oieRecordingMode) {
	case eOIERecordingMode::OIEEnableAndContinuousMeasurement:
	case eOIERecordingMode::OIEEnableAndLaserActiveMeasurement:
		EnableOIE();
		break;
	}

	switch (oieRecordingMode) {
	case eOIERecordingMode::OIEContinuousMeasurement:
	case eOIERecordingMode::OIEEnableAndContinuousMeasurement:
		StartOIEMeasurementEx (false);
		break;
	case eOIERecordingMode::OIELaserActiveMeasurement:
	case eOIERecordingMode::OIEEnableAndLaserActiveMeasurement:
		StartOIEMeasurementEx(true);
		break;
	}

	if (m_bEnableOIEPIDControl) {
		SetOIEPIDMode(0);
	}


	int32_t nCustomPreDelaySegmentAttributeID = -1;
	int32_t nCustomPostDelaySegmentAttributeID = -1;
	if (pLayer->HasCustomSegmentAttribute("http://schemas.scanlab.com/delay/2023/01", "predelay")) {
		nCustomPreDelaySegmentAttributeID = (int32_t) pLayer->FindCustomSegmentAttributeID("http://schemas.scanlab.com/delay/2023/01", "predelay");
	}
	if (pLayer->HasCustomSegmentAttribute("http://schemas.scanlab.com/delay/2023/01", "postdelay")) {
		nCustomPostDelaySegmentAttributeID = (int32_t)pLayer->FindCustomSegmentAttributeID("http://schemas.scanlab.com/delay/2023/01", "postdelay");
	}

	CRTCJumpFilterSegmentScope jumpFilterSegmentScope(m_pJumpFilter.get());

	uint32_t nSegmentCount = pLayer->GetSegmentCount();
	for (uint32_t nSegmentIndex = 0; nSegmentIndex < nSegmentCount; nSegmentIndex++) {

		m_CurrentMeasurementTagInfo.m_SegmentID = (uint32_t) (nSegmentIndex + 1);
		m_CurrentMeasurementTagInfo.m_ProfileID = (uint32_t) pLayer->GetSegmentProfileIntegerValueDef(nSegmentIndex, "http://schemas.scanlab.com/oie/2023/08", "measurementid", 0);
		m_CurrentMeasurementTagInfo.m_PartID = (uint32_t)pLayer->GetSegmentLocalPartID(nSegmentIndex);

		LibMCEnv::eToolpathSegmentType eSegmentType;
		uint32_t nPointCount;
		pLayer->GetSegmentInfo(nSegmentIndex, eSegmentType, nPointCount);
		
		bool bDrawSegment = true;
		if (nAttributeFilterID != 0) {
			int64_t segmentAttributeValue = pLayer->GetSegmentIntegerAttribute(nSegmentIndex, nAttributeFilterID);
			bDrawSegment = (segmentAttributeValue == nAttributeFilterValue);
		}

		if (bDrawSegment && (nPointCount >= 2)) {

			// Run GPIO Pre-Sequence
			auto sPreSequence = pLayer->GetSegmentProfileValueDef(nSegmentIndex, "http://schemas.scanlab.com/gpiosequence/2025/01", "presequence", "");
			if (!sPreSequence.empty()) {
				addGPIOSequenceToList (sPreSequence);
			}

			// Update nLight AFX Mode if necessary
			if (m_pNLightAFXSelectorInstance.get() != nullptr) {
				if (m_pNLightAFXSelectorInstance->isEnabled()) {
					int64_t nLightAFXMode = pLayer->GetSegmentProfileIntegerValueDef(nSegmentIndex, "http://schemas.nlight.com/afx/2024/09", "afxmode", 0);
					if (nLightAFXMode < 0) 
						throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDNLIGHTAFXMODE, "Invalid nLightAFXMode: " + std::to_string(nLightAFXMode));
					if (nLightAFXMode > (int64_t) m_pNLightAFXSelectorInstance->getMaxAFXMode ())
						throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDNLIGHTAFXMODE, "Invalid nLightAFXMode: " + std::to_string(nLightAFXMode));

					m_pNLightAFXSelectorInstance->selectAFXModeIfNecessary((uint32_t)nLightAFXMode);

				}
			}


			float fJumpSpeedInMMPerSecond = (float)pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::JumpSpeed);
			float fMarkSpeedInMMPerSecond = (float)pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::Speed);
			float fPowerInWatts = (float)pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserPower);
			
			// Out of range powers are clamped. With the Strict laser power policy, validateProfileModifiersOfLayer has rejected them already.
			double dPowerInPercent = 0.0;
			m_pPowerMapping->mapLaserPowerFromWattsToPercent((double)fPowerInWatts, dPowerInPercent);
				
			float fLaserFocus = (float)pLayer->GetSegmentProfileTypedValue(nSegmentIndex, LibMCEnv::eToolpathProfileValueType::LaserFocus);
			double dPreWaitTimeInMicroseconds = 0.0;
			double dPostWaitTimeInMicroseconds = 0.0;
			pLayer->GetSegmentWaitTimes(nSegmentIndex, dPreWaitTimeInMicroseconds, dPostWaitTimeInMicroseconds);

			uint32_t nOIEPIDControlIndex = 0;
			if (m_bEnableOIEPIDControl) {
				nOIEPIDControlIndex = (uint32_t) pLayer->GetSegmentProfileIntegerValueDef(nSegmentIndex, "http://schemas.scanlab.com/oie/2023/08", "pidindex", 0);
			}

			// Legacy fix: There might be 3MFs with double values as laser index (like 1.0000)
			// Ensure that they are at least approximately installers
			double dLaserIndexOfSegment = pLayer->GetSegmentProfileDoubleValueDef(nSegmentIndex, "", "laserindex", 0);
			int64_t nLaserIndexOfSegment = (int64_t)round(dLaserIndexOfSegment);
			if (abs(dLaserIndexOfSegment - double(nLaserIndexOfSegment)) > 0.001)
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SEGMENTHASINVALIDLASERINDEX, "Segment has invalid laser index: " + std::to_string(dLaserIndexOfSegment));

			int64_t nCurrentLaserIndex = GetLaserIndex();

			if (nLaserIndexOfSegment == 0) {
				if (bFailIfNonAssignedDataExists)
					throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_LASERINDEXHASNOASSIGNEDSCANNER, "Laser index has no assigned scanner: " + std::to_string(nLaserIndexOfSegment));
			}

			if (nLaserIndexOfSegment == nCurrentLaserIndex) {

				updateMinimumJumpDistanceOverride(pLayer.get(), nSegmentIndex, m_dCorrectionFactor, m_pJumpFilter.get());

				int64_t nSkywritingMode = pLayer->GetSegmentProfileIntegerValueDef(nSegmentIndex, "http://schemas.scanlab.com/skywriting/2023/01", "mode", 0);

				if (nSkywritingMode != 0) {

					double dSkywritingTimeLag = readSkywritingTimeLagInMicroseconds(pLayer.get(), nSegmentIndex);


					int64_t nSkywritingLaserOnShift = readSkywritingLaserOnShiftIn64thus(pLayer.get(), nSegmentIndex);
					int64_t nSkywritingPrev = readSkywritingRunInPhaseInBits (pLayer.get(), nSegmentIndex);
					int64_t nSkywritingPost = readSkywritingRunOutPhaseInBits (pLayer.get(), nSegmentIndex);

					double dSkywritingLimit = 0.0;
					if ((nSkywritingMode == 3) || (nSkywritingMode == 4)) {

						dSkywritingLimit = readSkywritingLimitInCosine(pLayer.get(), nSegmentIndex);


					}


					switch (nSkywritingMode) {
					case 1:
						EnableSkyWritingMode1(dSkywritingTimeLag, nSkywritingLaserOnShift, nSkywritingPrev, nSkywritingPost);
						break;
					case 2:
						EnableSkyWritingMode2(dSkywritingTimeLag, nSkywritingLaserOnShift, nSkywritingPrev, nSkywritingPost);
						break;
					case 3:
						EnableSkyWritingMode3(dSkywritingTimeLag, nSkywritingLaserOnShift, nSkywritingPrev, nSkywritingPost, dSkywritingLimit);
						break;
					case 4:
						EnableSkyWritingMode4(dSkywritingTimeLag, nSkywritingLaserOnShift, nSkywritingPrev, nSkywritingPost, dSkywritingLimit);
						break;
					default:
						DisableSkyWriting();
					}

				}

				{
					// Handle pre Segment Delays

					// First take the pre wait time from the profile
					uint32_t nPreSegmentDelayInTicks = segmentWaitTimeInTicks(dPreWaitTimeInMicroseconds);

					// Check for a Presegment delay override for each segment in the Scanlab Namespace
					if (nCustomPreDelaySegmentAttributeID >= 0) {
						int64_t nScanlabPreSegmentDelayInMicroseconds = pLayer->GetSegmentIntegerAttribute(nSegmentIndex, (uint32_t)nCustomPreDelaySegmentAttributeID);
						if (nScanlabPreSegmentDelayInMicroseconds >= 0)
							nPreSegmentDelayInTicks = (uint32_t)(nScanlabPreSegmentDelayInMicroseconds / 10);
					}

					if (nPreSegmentDelayInTicks > 0) {
						if (nPreSegmentDelayInTicks > RTCCONTEXT_MAXSEGMENTDELAY_ONEHOURIN100KHZ)
							throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SEGMENTDELAYEXCEEDSONEHOUR);

						m_pScanLabSDK->n_long_delay(m_CardNo, nPreSegmentDelayInTicks);
					}
				}

				switch (eSegmentType) {
				case LibMCEnv::eToolpathSegmentType::Polyline:
				{

					std::vector<LibMCEnv::sPosition2D> Points;
					pLayer->GetSegmentPolylineData(nSegmentIndex, Points);

					if (nPointCount != Points.size())
						throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT);

					std::vector<sPoint2D> ContourPoints;
					ContourPoints.resize(nPointCount);

					for (uint32_t nPointIndex = 0; nPointIndex < nPointCount; nPointIndex++) {
						auto pContourPoint = &ContourPoints.at(nPointIndex);
						pContourPoint->m_X = (float)(Points[nPointIndex].m_Coordinates[0] * dUnits);
						pContourPoint->m_Y = (float)(Points[nPointIndex].m_Coordinates[1] * dUnits);
					}

					const double* pLinePowersInPercent = nullptr;
					if (evaluatePolylinePowerModulation(pLayer.get(), nSegmentIndex, linePowersInPercent)) {
						if (linePowersInPercent.size() + 1 != ContourPoints.size())
							throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT, "polyline power count does not match line count");
						pLinePowersInPercent = linePowersInPercent.data();
					}

					drawPolylineEx(nPointCount, ContourPoints.data(), fMarkSpeedInMMPerSecond, fJumpSpeedInMMPerSecond, (float) dPowerInPercent, fLaserFocus, nOIEPIDControlIndex, pLinePowersInPercent);

					break;
				}

				case LibMCEnv::eToolpathSegmentType::Hatch:
				{
					if (nPointCount % 2 == 1)
						throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_INVALIDPOINTCOUNT);

					uint64_t nHatchCount = nPointCount / 2;

					std::vector<LibMCEnv::sHatch2D> HatchData;
					pLayer->GetSegmentHatchData(nSegmentIndex, HatchData);

					std::vector<sHatch2D> RTCHatches;
					RTCHatches.resize(nHatchCount);

					for (uint64_t nHatchIndex = 0; nHatchIndex < nHatchCount; nHatchIndex++) {
						auto& srcHatch = HatchData.at(nHatchIndex);
						auto & targetHatch = RTCHatches.at(nHatchIndex);
						targetHatch.m_X1 = (float)(srcHatch.m_X1 * dUnits);
						targetHatch.m_Y1 = (float)(srcHatch.m_Y1 * dUnits);
						targetHatch.m_X2 = (float)(srcHatch.m_X2 * dUnits);
						targetHatch.m_Y2 = (float)(srcHatch.m_Y2 * dUnits);
					}

					const CRTCPowerRampList* pHatchPowerRamps = nullptr;
					if (evaluateHatchPowerModulation(pLayer.get(), nSegmentIndex, RTCHatches, hatchPowerRamps))
						pHatchPowerRamps = &hatchPowerRamps;

					drawHatchesEx(RTCHatches.size(), RTCHatches.data(), fMarkSpeedInMMPerSecond, fJumpSpeedInMMPerSecond, (float)dPowerInPercent, fLaserFocus, nOIEPIDControlIndex, pHatchPowerRamps);

					break;
				}

				}

				{
					// Handle PostSegmentDelay

					// First take the post wait time from the profile
					uint32_t nPostSegmentDelayInTicks = segmentWaitTimeInTicks(dPostWaitTimeInMicroseconds);

					// Check for a Postsegment delay override for each segment in the Scanlab Namespace
					if (nCustomPostDelaySegmentAttributeID >= 0) {
						int64_t nScanlabPostSegmentDelayInMicroseconds = pLayer->GetSegmentIntegerAttribute(nSegmentIndex, (uint32_t)nCustomPostDelaySegmentAttributeID);
						if (nScanlabPostSegmentDelayInMicroseconds >= 0)
							nPostSegmentDelayInTicks = (uint32_t)(nScanlabPostSegmentDelayInMicroseconds / 10);
					}

					if (nPostSegmentDelayInTicks > 0) {
						if (nPostSegmentDelayInTicks > RTCCONTEXT_MAXSEGMENTDELAY_ONEHOURIN100KHZ)
							throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SEGMENTDELAYEXCEEDSONEHOUR);

						m_pScanLabSDK->n_long_delay(m_CardNo, nPostSegmentDelayInTicks);
					}
				}

			}

		}

		// Run GPIO Post-Sequence
		auto sPostSequence = pLayer->GetSegmentProfileValueDef(nSegmentIndex, "http://schemas.scanlab.com/gpiosequence/2025/01", "postsequence", "");
		if (!sPostSequence.empty()) {
			addGPIOSequenceToList(sPostSequence);
		}
	}



	if (m_bEnableOIEPIDControl) {
		SetOIEPIDMode(0);
	}

	if ((oieRecordingMode != eOIERecordingMode::OIERecordingDisabled))
		StopOIEMeasurement();

	// Disable AFX Mode
	if (m_pNLightAFXSelectorInstance.get() != nullptr) {
		if (m_pNLightAFXSelectorInstance->isEnabled())
			m_pNLightAFXSelectorInstance->selectAFXModeIfNecessary (0);
	}

	switch (oieRecordingMode) {
	case eOIERecordingMode::OIEEnableAndContinuousMeasurement:
	case eOIERecordingMode::OIEEnableAndLaserActiveMeasurement:
		DisableOIE();
		break;
	}

}

void CRTCContext::WaitForEncoderX(const LibMCDriver_ScanLab_double dPositionInMM, const bool bInPositiveHalfPlane)
{
	if (!m_b2DMarkOnTheFlyEnabled)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_MARKONTHEFLYISDISABLED);
	if (m_dScaleXInBitsPerEncoderStep <= 0.0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_MARKONTHEFLYISDISABLED);

	double dBitsPerMM = m_dCorrectionFactor;
	double dPositionInBits = dPositionInMM * dBitsPerMM;

	double dEncoderSteps = dPositionInBits / m_dScaleXInBitsPerEncoderStep;
	int32_t nEncoderSteps = (int32_t)round(dEncoderSteps);

	if (m_dScaleXInBitsPerEncoderStep > 0) {
		WaitForEncoderXSteps(nEncoderSteps, bInPositiveHalfPlane);
	} 
	else {
		// If scaling is negative, positive half plane changes
		WaitForEncoderXSteps(nEncoderSteps, !bInPositiveHalfPlane);
	}
}

void CRTCContext::WaitForEncoderY(const LibMCDriver_ScanLab_double dPositionInMM, const bool bInPositiveHalfPlane)
{
	if (!m_b2DMarkOnTheFlyEnabled)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_MARKONTHEFLYISDISABLED);
	if (m_dScaleYInBitsPerEncoderStep <= 0.0)
		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_MARKONTHEFLYISDISABLED);

	double dBitsPerMM = m_dCorrectionFactor;
	double dPositionInBits = dPositionInMM * dBitsPerMM;

	double dEncoderSteps = dPositionInBits / m_dScaleYInBitsPerEncoderStep;

	int32_t nEncoderSteps = (int32_t)round(dEncoderSteps);

	if (m_dScaleYInBitsPerEncoderStep > 0) {
		WaitForEncoderYSteps(nEncoderSteps, bInPositiveHalfPlane);
	}
	else {
		// If scaling is negative, positive half plane changes sign too
		WaitForEncoderYSteps(nEncoderSteps, !bInPositiveHalfPlane);
	}

}

void CRTCContext::WaitForEncoderXSteps(const LibMCDriver_ScanLab_int32 nPositionValue, const bool bInPositiveHalfPlane)
{
	int32_t nMode;
	if (bInPositiveHalfPlane)
		nMode = 1;
	else
		nMode = -1;

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_wait_for_encoder_mode(m_CardNo, nPositionValue, 0, nMode);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::WaitForEncoderYSteps(const LibMCDriver_ScanLab_int32 nPositionValue, const bool bInPositiveHalfPlane)
{
	int32_t nMode;
	if (bInPositiveHalfPlane)
		nMode = 1;
	else
		nMode = -1;

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_wait_for_encoder_mode(m_CardNo, nPositionValue, 1, nMode);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}


void CRTCContext::Get2DMarkOnTheFlyPosition(LibMCDriver_ScanLab_int32& nPositionX, LibMCDriver_ScanLab_int32& nPositionY)
{
	nPositionX = 0;
	nPositionY = 0;

	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_get_encoder(m_CardNo, &nPositionX, &nPositionY);

	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
	

}

LibMCDriver_ScanLab_uint32 CRTCContext::CheckOnTheFlyError(const bool bFailIfError)
{
	if (m_b2DMarkOnTheFlyEnabled) {
		uint32_t nMarkingInfo = m_pScanLabSDK->n_get_marking_info(m_CardNo);

		if (bFailIfError) {
			if (nMarkingInfo != 0)
				throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_ONTHEFLYMARKINGERROR, "Scanlab on the fly marking error: " + std::to_string(nMarkingInfo));
		}

		return nMarkingInfo;
	}
	else
		return 0;
}

LibMCDriver_ScanLab_int32 CRTCContext::ReadMultiMCBSP(const LibMCDriver_ScanLab_uint32 nRegisterNo)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	int32_t nRegisterContent = m_pScanLabSDK->n_read_multi_mcbsp(m_CardNo, nRegisterNo);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	return nRegisterContent;
}

IUARTConnection* CRTCContext::CreateUARTConnection(const LibMCDriver_ScanLab_uint32 nDesiredBaudRate)
{
	return new CUARTConnection(m_pScanLabSDK, nDesiredBaudRate, m_CardNo, m_pDriverEnvironment);
}


void CRTCContext::EnableScanAhead(const LibMCDriver_ScanLab_uint32 nHeadNo, const LibMCDriver_ScanLab_uint32 nTableNo)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	uint32_t nErrorCode = m_pScanLabSDK->n_set_scanahead_params(m_CardNo, 1, nHeadNo, nTableNo, 0, 0, 0.0);
	if (nErrorCode) {

		// See RTC documentation for detailed information about the error codes
		if (nErrorCode == 1)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_NOSCANAHEADOPTION);
		if (nErrorCode == 3)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_NOEXCELLISCAN);
		if (nErrorCode == 5)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADLISTISACTIVE);
		if (nErrorCode == 6)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADPARAMETERERROR);
		if (nErrorCode == 7)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADSCALINGERROR);
		if (nErrorCode == 8)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADMISSINGRTCRESPONSE);
		if (nErrorCode == 11)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADPCIERROR);

		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADUNKNOWNERROR, "Scanahead unknown error: " + std::to_string(nErrorCode));
	}

	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);


}

void CRTCContext::DisableScanAhead()
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	uint32_t nErrorCode = m_pScanLabSDK->n_set_scanahead_params(m_CardNo, 0, 0, 0, 0, 0, 0.0);
	if (nErrorCode) {

		// See RTC documentation for detailed information about the error codes
		if (nErrorCode == 1)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_NOSCANAHEADOPTION);
		if (nErrorCode == 3)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_NOEXCELLISCAN);
		if (nErrorCode == 5)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADLISTISACTIVE);
		if (nErrorCode == 6)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADPARAMETERERROR);
		if (nErrorCode == 7)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADSCALINGERROR);
		if (nErrorCode == 8)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADMISSINGRTCRESPONSE);
		if (nErrorCode == 11)
			throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADPCIERROR);

		throw ELibMCDriver_ScanLabInterfaceException(LIBMCDRIVER_SCANLAB_ERROR_SCANAHEADUNKNOWNERROR, "Scanahead unknown error: " + std::to_string(nErrorCode));
	}

	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::ActivateScanAheadAutoDelays()
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_activate_scanahead_autodelays(m_CardNo, 1);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
}

void CRTCContext::DeactivateScanAheadAutoDelays()
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_activate_scanahead_autodelays(m_CardNo, 0);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);
}

bool CRTCContext::ScanAheadAutoDelaysAreActivated()
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	int32_t nAutoDelayMode = m_pScanLabSDK->n_activate_scanahead_autodelays(m_CardNo, -1);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

	return (nAutoDelayMode == 1);

}

void CRTCContext::SetScanAheadLaserShiftsInMicroseconds(const LibMCDriver_ScanLab_double dLaserOnShiftInMicroSeconds, const LibMCDriver_ScanLab_double dLaserOffShiftInMicroSeconds)
{
	SetScanAheadLaserShiftsInUnits((int32_t)round(dLaserOnShiftInMicroSeconds * 64.0), (int32_t)round(dLaserOffShiftInMicroSeconds * 64.0));
}

void CRTCContext::SetScanAheadLaserShiftsInUnits(const LibMCDriver_ScanLab_int32 nLaserOnShift, const LibMCDriver_ScanLab_int32 nLaserOffShift)
{
	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_set_scanahead_laser_shifts (m_CardNo, nLaserOnShift, nLaserOffShift);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

void CRTCContext::SetScanAheadLineParameters(const LibMCDriver_ScanLab_uint32 nCornerScale, const LibMCDriver_ScanLab_uint32 nEndScale, const LibMCDriver_ScanLab_uint32 nAccelerationScale)
{
	uint32_t nCappedCornerScale = nCornerScale;
	if (nCappedCornerScale > 100)
		nCappedCornerScale = 100;
	uint32_t nCappedEndScale = nEndScale;
	if (nCappedEndScale > 100)
		nCappedEndScale = 100;
	uint32_t nCappedAccScale = nAccelerationScale;
	if (nCappedAccScale > 100)
		nCappedAccScale = 100;


	m_pScanLabSDK->checkGlobalErrorOfCard(m_CardNo);
	m_pScanLabSDK->n_set_scanahead_line_params(m_CardNo, nCappedCornerScale, nCappedEndScale, nCappedAccScale);
	m_pScanLabSDK->checkLastErrorOfCard(m_CardNo);

}

LibMCDriver_ScanLab_int32 CRTCContext::GetRTCChannel(const LibMCDriver_ScanLab::eRTCChannelType eChannelType)
{
	uint32_t nInternalSignalID = (uint32_t)eChannelType;
	if ((nInternalSignalID == 0) || (nInternalSignalID >= (uint32_t)LibMCDriver_ScanLab::eRTCChannelType::ChannelLaserOn))
		throw ELibMCDriver_ScanLabInterfaceException (LIBMCDRIVER_SCANLAB_ERROR_INVALIDCHANNELTYPE);

	return m_pScanLabSDK->n_get_value(m_CardNo, nInternalSignalID);

}

LibMCDriver_ScanLab_int32 CRTCContext::GetRTCInternalValue(const LibMCDriver_ScanLab_uint32 nInternalSignalID)
{
	return m_pScanLabSDK->n_get_value(m_CardNo, nInternalSignalID);
}

