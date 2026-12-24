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


#ifndef __LIBMCENV_STATEENVIRONMENT
#define __LIBMCENV_STATEENVIRONMENT

#include "libmcenv_interfaces.hpp"
#include "amc_systemstate.hpp"
#include "amc_parameterhandler.hpp"

// Parent classes
#include "libmcenv_base.hpp"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4250)
#endif

// Include custom headers here.


namespace LibMCEnv {
namespace Impl {


/*************************************************************************************************************************
 Class declaration of CStateEnvironment 
**************************************************************************************************************************/

class CStateEnvironment : public virtual IStateEnvironment, public virtual CBase {
private:

	std::string m_sNextState;
	std::string m_sInstanceName;

	AMC::PSystemState m_pSystemState;
	AMC::PParameterHandler m_pParameterHandler;

	uint64_t m_nAbsoluteStartTimeOfStateInMicroseconds;
	uint64_t m_nAbsoluteEndTimeOfPreviousStateInMicroseconds;

	std::string m_sPreviousStateName;

	AMC::PParameterGroup findParameterGroupOfType(const std::string& sParameterGroup, const std::string& sParameterName, AMC::eParameterDataType eDataType);

protected:


public:

	CStateEnvironment(AMC::PSystemState pSystemState, AMC::PParameterHandler pParameterHandler, std::string sInstanceName, uint64_t nAbsoluteEndTimeOfPreviousStateInMicroseconds, const std::string & sPreviousStateName);

	std::string GetMachineState(const std::string& sMachineInstance);

	std::string GetPreviousState() override;

	ISignalTrigger* PrepareSignal(const std::string& sMachineInstance, const std::string& sSignalName) override;

	bool WaitForSignal(const std::string& sSignalName, const LibMCEnv_uint32 nTimeOut, ISignalHandler*& pHandlerInstance) override;

	ISignalHandler* GetUnhandledSignal(const std::string& sSignalTypeName) override;

	ISignalHandler* ClaimSignalFromQueue(const std::string& sSignalTypeName) override;

	bool SignalQueueIsEmpty(const std::string& sSignalTypeName) override;

	bool QueueHasSignal(const std::string& sSignalTypeName) override;

	ISignalHandler* GetUnhandledSignalByUUID(const std::string& sUUID, const bool bMustExist) override;

	void ClearUnhandledSignalsOfType(const std::string& sSignalTypeName) override;

	void ClearAllUnhandledSignals() override;

	ITelemetryChannel* RegisterTelemetryChannel(const std::string& sChannelIdentifier, const std::string& sChannelDescription, const LibMCEnv::eTelemetryChannelType eChannelType) override;

	ITelemetryChannel* FindTelemetryChannel(const std::string& sChannelIdentifier, const bool bFailIfNotExisting) override;	

	bool HasBuildJob(const std::string& sBuildUUID) override;

	IBuild* GetBuildJob(const std::string& sBuildUUID) override;

	bool HasBuildExecution(const std::string& sExecutionUUID) override;

	IBuildExecution* GetBuildExecution(const std::string& sExecutionUUID) override;

	void UnloadAllToolpathes() override;

	void GetDriverLibrary(const std::string& sDriverName, std::string& sDriverType, LibMCEnv_pvoid& pDriverLookup) override;

	void CreateDriverAccess(const std::string& sDriverName, LibMCEnv_pvoid& pDriverHandle) override;

	void SetNextState(const std::string & sStateName) override;

	std::string getNextState ();

	void LogMessage(const std::string& sLogString) override;

	void LogWarning(const std::string& sLogString) override;

	void LogInfo(const std::string& sLogString) override;

	void Sleep(const LibMCEnv_uint32 nDelay) override;

	bool CheckForTermination() override;

	void StoreSignal(const std::string& sName, ISignalHandler* pHandler) override;

	ISignalHandler* RetrieveSignal(const std::string& sName) override;

	void ClearStoredValue(const std::string& sName) override;

	void SetStringParameter(const std::string& sParameterGroup, const std::string& sParameterName, const std::string& sValue) override;

	void SetUUIDParameter(const std::string& sParameterGroup, const std::string& sParameterName, const std::string& sValue) override;

	void SetDoubleParameter(const std::string& sParameterGroup, const std::string& sParameterName, const LibMCEnv_double dValue) override;

	void SetIntegerParameter(const std::string& sParameterGroup, const std::string& sParameterName, const LibMCEnv_int64 nValue) override;

	void SetBoolParameter(const std::string& sParameterGroup, const std::string& sParameterName, const bool bValue) override;

	std::string GetStringParameter(const std::string& sParameterGroup, const std::string& sParameterName) override;

	std::string GetUUIDParameter(const std::string& sParameterGroup, const std::string& sParameterName) override;

	LibMCEnv_double GetDoubleParameter(const std::string& sParameterGroup, const std::string& sParameterName) override;

	LibMCEnv_int64 GetIntegerParameter(const std::string& sParameterGroup, const std::string& sParameterName) override;

	bool GetBoolParameter(const std::string& sParameterGroup, const std::string& sParameterName) override;

	bool HasParameterGroup(const std::string& sParameterGroup) override;

	bool HasParameter(const std::string& sParameterGroup, const std::string& sParameterName) override;

	LibMCEnv_uint32 GetParameterGroupParameterCount(const std::string& sParameterGroup) override;

	std::string GetParameterGroupParameterName(const std::string& sParameterGroup, const LibMCEnv_uint32 nIndex) override;

	std::string GetParameterGroupParameterDescription(const std::string& sParameterGroup, const LibMCEnv_uint32 nIndex) override;

	LibMCEnv::eParameterDataType GetParameterGroupParameterType(const std::string& sParameterGroup, const std::string& sParameterName) override;

	bool HasSessionVariable(const std::string& sVariableName) override;

	void SetSessionVariableForAllSessions(const std::string& sVariableName, const std::string& sValue) override;

	void SetSessionVariableForAllSessionsAsUUID(const std::string& sVariableName, const std::string& sValue) override;

	void SetSessionVariableForAllSessionsAsDouble(const std::string& sVariableName, const LibMCEnv_double dValue) override;

	void SetSessionVariableForAllSessionsAsInteger(const std::string& sVariableName, const LibMCEnv_int64 nValue) override;

	void SetSessionVariableForAllSessionsAsBool(const std::string& sVariableName, const bool bValue) override;

	IFormula* CreateFormula(const std::string& sFormula) override;

	std::string EvaluateFormula(const std::string& sFormula) override;

	LibMCEnv_double EvaluateFormulaAsDouble(const std::string& sFormula) override;

	LibMCEnv_int64 EvaluateFormulaAsInteger(const std::string& sFormula) override;

	bool EvaluateFormulaAsBool(const std::string& sFormula) override;

	bool HasResourceData(const std::string& sIdentifier) override;

	void LoadResourceData(const std::string& sResourceName, LibMCEnv_uint64 nResourceDataBufferSize, LibMCEnv_uint64* pResourceDataNeededCount, LibMCEnv_uint8* pResourceDataBuffer) override;

	std::string LoadResourceString(const std::string& sResourceName) override;

	IImageData* CreateEmptyImage(const LibMCEnv_uint32 nPixelSizeX, const LibMCEnv_uint32 nPixelSizeY, const LibMCEnv_double dDPIValueX, const LibMCEnv_double dDPIValueY, const LibMCEnv::eImagePixelFormat ePixelFormat) override;

	IImageLoader* CreateImageLoader() override;

	IVideoStream* CreateVideoStream(const LibMCEnv_uint32 nPixelSizeX, const LibMCEnv_uint32 nPixelSizeY, const LibMCEnv_uint32 nDesiredFrameDurationInMicroseconds, const LibMCEnv_uint32 nPauseToleranceInMicroseconds, const LibMCEnv_uint32 nFrameCacheDurationInMicroseconds) override;

	IVideoStream* FindVideoStream(const std::string& sStreamUUID) override;

	LibMCEnv_uint64 GetGlobalTimerInMilliseconds() override;

	LibMCEnv_uint64 GetGlobalTimerInMicroseconds() override;

	LibMCEnv_uint64 GetStartTimeOfStateInMilliseconds() override;

	LibMCEnv_uint64 GetStartTimeOfStateInMicroseconds() override;

	LibMCEnv_uint64 GetEndTimeOfPreviousStateInMicroseconds() override;

	LibMCEnv_uint64 GetEndTimeOfPreviousStateInMilliseconds() override;

	LibMCEnv_uint64 GetElapsedTimeInStateInMilliseconds() override;

	LibMCEnv_uint64 GetElapsedTimeInStateInMicroseconds() override;

	ITestEnvironment* GetTestEnvironment() override;

	IXMLDocument* CreateXMLDocument(const std::string& sRootNodeName, const std::string& sDefaultNamespace) override;

	IXMLDocument* ParseXMLString(const std::string& sXMLString) override;

	IXMLDocument* ParseXMLData(const LibMCEnv_uint64 nXMLDataBufferSize, const LibMCEnv_uint8* pXMLDataBuffer) override;

	IJSONObject* CreateJSONObject() override;

	IJSONObject* ParseJSONString(const std::string& sJSONString) override;

	IJSONObject* ParseJSONData(const LibMCEnv_uint64 nJSONDataBufferSize, const LibMCEnv_uint8* pJSONDataBuffer) override;
	
	IDataTable* CreateDataTable() override;

	IMachineConfigurationHandler* CreateMachineConfigurationHandler() override;

	ILibraryHandler* CreateLibraryHandler() override;

	IScalarFunction* GetScalarFunctionParameter(const std::string& sParameterGroup, const std::string& sParameterName) override;

	IMachineConfigurationAsset* GetAssetParameter(const std::string& sParameterGroup, const std::string& sParameterName) override;

	IScalarFunction* CreateScalarFunction(const LibMCEnv_uint64 nXValuesBufferSize, const LibMCEnv_double* pXValuesBuffer, const LibMCEnv_uint64 nYValuesBufferSize, const LibMCEnv_double* pYValuesBuffer) override;

	std::string GetEnumParameter(const std::string& sParameterGroup, const std::string& sParameterName) override;

	void SetEnumParameter(const std::string& sParameterGroup, const std::string& sParameterName, const std::string& sValue) override;

	bool EnumParameterIs(const std::string& sParameterGroup, const std::string& sParameterName, const std::string& sValue) override;

	IEnumeration* GetEnumeration(const std::string& sEnumerationName) override;

	IUUIDList* GetUUIDListParameter(const std::string& sParameterGroup, const std::string& sParameterName) override;

	void SetUUIDListParameter(const std::string& sParameterGroup, const std::string& sParameterName, IUUIDList* pUUIDListInstance) override;

	bool UUIDListParameterContains(const std::string& sParameterGroup, const std::string& sParameterName, const std::string& sUUID) override;

	IUUIDList* CreateUUIDList() override;

	IDiscreteFieldData2D* CreateDiscreteField2D(const LibMCEnv_uint32 nPixelSizeX, const LibMCEnv_uint32 nPixelSizeY, const LibMCEnv_double dDPIValueX, const LibMCEnv_double dDPIValueY, const LibMCEnv_double dOriginX, const LibMCEnv_double dOriginY, const LibMCEnv_double dDefaultValue) override;	

	IDiscreteFieldData2D* CreateDiscreteField2DFromImage(IImageData* pImageDataInstance, const LibMCEnv_double dBlackValue, const LibMCEnv_double dWhiteValue, const LibMCEnv_double dOriginX, const LibMCEnv_double dOriginY) override;

	bool CheckUserPermission(const std::string& sUserLogin, const std::string& sPermissionIdentifier) override;

	IUserManagementHandler * CreateUserManagement() override;

	IJournalHandler* GetCurrentJournal() override;

	ISceneHandler* CreateSceneHandler() override;

	IDataSeries* CreateDataSeries(const std::string& sName) override;

	bool HasDataSeries(const std::string& sDataSeriesUUID) override;

	IDataSeries* FindDataSeries(const std::string& sDataSeriesUUID) override;

	void ReleaseDataSeries(const std::string& sDataSeriesUUID) override;

	IAlert* CreateAlert(const std::string& sIdentifier, const std::string& sReadableContextInformation, const bool bAutomaticLogEntry) override;

	IAlert* FindAlert(const std::string& sUUID) override;

	bool AlertExists(const std::string& sUUID) override;

	IAlertIterator* RetrieveAlerts(const bool bOnlyActive) override;

	IAlertIterator* RetrieveAlertsByType(const std::string& sIdentifier, const bool bOnlyActive) override;

	bool HasAlertOfType(const std::string& sIdentifier, const bool bOnlyActive) override;

	ICryptoContext* CreateCryptoContext() override;

	ITempStreamWriter* CreateTemporaryStream(const std::string& sName, const std::string& sMIMEType) override;

	IZIPStreamWriter* CreateZIPStream(const std::string& sName) override;

	IStreamReader* LoadStream(const std::string& sUUID, const bool bMustExist) override;

	bool StartStreamDownloadForSession(const std::string& sSessionUUID, const std::string& sStreamUUID, const std::string& sFileName) override;

	void GetStreamDownloadProgress(const std::string& sStreamUUID, LibMCEnv_uint32& nActiveConnections, LibMCEnv_uint64& nDeliveredBytes, LibMCEnv_uint64& nTotalBytes, bool& bCompleted, LibMCEnv_uint64& nMillisecondsSinceActivity) override;

	bool CancelStreamDownloads(const std::string& sStreamUUID) override;

	void DeleteStorageStream(const std::string& sUUID) override;

	LibMCEnv_uint32 EnforceStreamRetention(const std::string& sName, const LibMCEnv_uint32 nKeepCount) override;

	IZIPStreamReader* OpenZIPStream(const std::string& sUUID) override;

	IWorkingDirectory* CreateWorkingDirectory() override;

	void DeleteBuildExecution(const std::string& sExecutionUUID, const bool bAbortRecordingCaptures) override;

	IDateTime* GetCurrentDateTime() override;

	IDateTime* GetCustomDateTime(const LibMCEnv_uint32 nYear, const LibMCEnv_uint32 nMonth, const LibMCEnv_uint32 nDay, const LibMCEnv_uint32 nHour, const LibMCEnv_uint32 nMinute, const LibMCEnv_uint32 nSecond, const LibMCEnv_uint32 nMicrosecond)  override;

	IDateTime* GetStartDateTime() override;

	IOperationSequenceHandler* GetOperationSequenceHandler() override;

	IOperationSequenceExecution* StartOperationSequence(const std::string& sExecutionName, const std::string& sSequenceName, const std::string& sBindingGroup, const std::string& sReturnState) override;

	IOperationSequenceExecution* FindOperationSequenceExecution(const std::string& sExecutionName, const bool bFailIfNotExisting) override;

	bool HasDispatchedOperation() override;

	IDispatchedOperation* GetDispatchedOperation() override;

};

} // namespace Impl
} // namespace LibMCEnv

#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif // __LIBMCENV_STATEENVIRONMENT
