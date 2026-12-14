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

#ifdef _WIN32
#define CPPHTTPLIB_OPENSSL_SUPPORT
#endif

#include "Libraries/cpp-httplib/httplib.h"

#include "amc_server.hpp"
#include "common_httprange.hpp"
#include "common_utils.hpp"
#include <iostream>

using namespace AMC;

#define __STRINGIZE(x) #x
#define __STRINGIZE_VALUE_OF(x) __STRINGIZE(x)

#define PEMMAXLENGTH (1024 * 1024)

#define AMC_SERVER_THREADPOOLSIZE 64
// Streamed downloads are read from disk and written to the socket in chunks of this size.
#define AMC_SERVER_DOWNLOADCHUNKSIZE (4 * 1024 * 1024)
// Timeout of one socket write. It also bounds how long a cancel needs to reach a connection whose
// client paused reading; a slower client is cut off and resumes with a range request.
#define AMC_SERVER_WRITETIMEOUT_SEC 30
#define AMC_SERVER_MAXEVENTSTREAMS 32
#define AMC_SERVER_EVENTSTREAM_RETRY_MS 3000
#define AMC_SERVER_EVENTSTREAM_MAXEVENTIDLENGTH 18

// httplib's defaults (SO_REUSEADDR on Windows, SO_REUSEPORT on Linux) let a second process bind an already used port without an error.
static void setExclusiveServerSocketOptions(socket_t sock)
{
	int nEnable = 1;
#ifdef _WIN32
	setsockopt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<char*>(&nEnable), sizeof(nEnable));
#else
	setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<void*>(&nEnable), sizeof(nEnable));
#endif
}

#ifdef _WIN32
class CX509Certificate {
private:
	BIO * m_pIOObject;
	X509* m_pX509Object;
public:
	CX509Certificate()
		: m_pIOObject (nullptr), m_pX509Object (nullptr)
	{

	}

	~CX509Certificate()
	{
		clear();
	}

	void clear()
	{
		if (m_pX509Object != nullptr) {
			X509_free(m_pX509Object);
			m_pX509Object = nullptr;
		}

		if (m_pIOObject != nullptr) {
			BIO_free(m_pIOObject);
			m_pIOObject = nullptr;
		}

	}

	void setPEM(const std::string& sPEMString)
	{
		if (sPEMString.length() > PEMMAXLENGTH)
			throw std::runtime_error("invalid PEM string");

		clear();

		m_pIOObject = BIO_new(BIO_s_mem());
		BIO_write(m_pIOObject, sPEMString.c_str (), (int32_t) sPEMString.length ());
		BIO_seek(m_pIOObject, 0);

		m_pX509Object = PEM_read_bio_X509(m_pIOObject, nullptr, 0, 0);
	}

	X509* getCertificate()
	{
		if (m_pX509Object == nullptr)
			throw std::runtime_error("invalid X509 Certificate");

		return m_pX509Object;
	}
	

};



class CServerPrivateKey {
private:
	BIO* m_pIOObject;
	EVP_PKEY* m_pPKeyObject;
public:
	CServerPrivateKey()
		: m_pIOObject(nullptr), m_pPKeyObject(nullptr)
	{

	}

	~CServerPrivateKey()
	{
		clear();
	}

	void clear()
	{
		if (m_pPKeyObject != nullptr) {
			EVP_PKEY_free(m_pPKeyObject);
			m_pPKeyObject = nullptr;
		}

		if (m_pIOObject != nullptr) {
			BIO_free(m_pIOObject);
			m_pIOObject = nullptr;
		}

	}

	void setPEM(const std::string& sPEMString)
	{
		if (sPEMString.length() > PEMMAXLENGTH)
			throw std::runtime_error("invalid PEM string");

		clear();

		m_pIOObject = BIO_new(BIO_s_mem());
		BIO_write(m_pIOObject, sPEMString.c_str(), (int32_t)sPEMString.length());
		BIO_seek(m_pIOObject, 0);

		m_pPKeyObject = PEM_read_bio_PrivateKey(m_pIOObject, nullptr, 0, 0);

	}

	EVP_PKEY* getPrivateKey()
	{
		if (m_pPKeyObject == nullptr)
			throw std::runtime_error("invalid Private Key");

		return m_pPKeyObject;
	}


};

#endif // _WIN32

CServer::CServer(PServerIO pServerIO)
	: m_pServerIO (pServerIO), m_pListeningServerInstance (nullptr), m_nPort (0), m_bUseHTTPS (false), m_bServiceHasBeenStarted (false), m_bFatalErrorOccurred (false), m_nOpenEventStreams (0)
{
	if (pServerIO.get() == nullptr)
		throw LibMC::ELibMCException(LIBMC_ERROR_INVALIDPARAM, "invalid parameter");

	m_sVersionString = std::to_string (LIBMC_VERSION_MAJOR) + "." + std::to_string(LIBMC_VERSION_MINOR) + "." + std::to_string(LIBMC_VERSION_MICRO);
	m_sGitHash = __STRINGIZE_VALUE_OF(__GITHASH);

	log("----------------------------------------------------------------------------------");
	log("Autodesk Machine Control Framework v" + m_sVersionString + " (" + m_sGitHash + ")");
	log("----------------------------------------------------------------------------------");


}

CServer::~CServer()
{
	m_pContext = nullptr;
	m_pWrapper = nullptr;
	m_pDataModel = nullptr;
	m_pDataWrapper = nullptr;

}

void onLogMessage(const char* pLogMessage, const char* pSubSystem, LibMCData::eLogLevel eLogLevel, const char* pTimeStamp, LibMCData_pvoid pUserData)
{
	if ((pLogMessage != nullptr) && (pSubSystem != nullptr) && (pTimeStamp != nullptr) && (pUserData != nullptr)) {
		std::string sLogMessage(pLogMessage);
		std::string sSubSystem(pSubSystem);
		std::string sTimeStamp(pTimeStamp);
		CServer* pServer = (CServer*)pUserData;

		size_t nLength = sSubSystem.length();
		if (nLength > 8) {
			sSubSystem = sSubSystem.substr(0, 8);
		} else {
			for (size_t nIndex = nLength; nIndex < 8; nIndex++)
				sSubSystem += " ";
		}		

		pServer->log(sTimeStamp + " | " + sSubSystem + " | " + sLogMessage);
	}
}

void CServer::executeBlocking(const std::string& sConfigurationFileName)
{
	m_pContext = nullptr;
	m_pWrapper = nullptr;
	m_pDataModel = nullptr;
	m_pDataWrapper = nullptr;
	m_pListeningServerInstance = nullptr;
	m_bFatalErrorOccurred = false;

	try {
		uint32_t nMajorDataVersion = 0;
		uint32_t nMinorDataVersion = 0;
		uint32_t nMicroDataVersion = 0;

		uint32_t nMajorFrameworkVersion = 0;
		uint32_t nMinorFrameworkVersion = 0;
		uint32_t nMicroFrameworkVersion = 0;

		log("Framework version: " + m_sVersionString);
		log("Git hash: " + m_sGitHash);
		log("Loading server configuration...");

		std::string sConfigurationXML = m_pServerIO->readConfigurationString(sConfigurationFileName);
		m_pServerConfiguration = std::make_shared<CServerConfiguration>(sConfigurationXML, m_pServerIO);

		log("Loading data model...");

		m_pDataWrapper = LibMCData::CWrapper::loadLibrary(m_pServerConfiguration->getLibraryPath("datamodel"));
		m_pDataWrapper->GetVersion(nMajorDataVersion, nMinorDataVersion, nMicroDataVersion);
		log("Found data model interface " + std::to_string(nMajorDataVersion) + "." + std::to_string(nMinorDataVersion) + "." + std::to_string(nMicroDataVersion));

		m_pDataModel = m_pDataWrapper->CreateDataModelInstance();

		m_pDataModel->SetBaseTempDirectory(m_pServerConfiguration->getBaseTempDirectory ());

		// MUST be set before InitialiseDatabase, which is where the telemetry data file is created.
		if (!m_pServerConfiguration->getTelemetryEnabled())
			log("Telemetry recording is disabled.");
		m_pDataModel->SetTelemetryEnabled(m_pServerConfiguration->getTelemetryEnabled());

		log("Initialising Database...");
		m_pDataModel->InitialiseDatabase(m_pServerConfiguration->getDataDirectory(), m_pServerConfiguration->getDataBaseType(), m_pServerConfiguration->getConnectionString());

		log("Loading framework...");
		m_pWrapper = LibMC::CWrapper::loadLibrary(m_pServerConfiguration->getLibraryPath("core"));
		m_pWrapper->GetVersion(nMajorFrameworkVersion, nMinorFrameworkVersion, nMicroFrameworkVersion);
		log("Found framework interface " + std::to_string(nMajorFrameworkVersion) + "." + std::to_string(nMinorFrameworkVersion) + "." + std::to_string(nMicroFrameworkVersion));

		m_pWrapper->InjectComponent("LibMCData", m_pDataWrapper->GetSymbolLookupMethod());

		m_pDataModel->SetLogCallback (onLogMessage, this);

		log("Initializing framework...");
		m_pContext = m_pWrapper->CreateMCContext(m_pDataModel);

		//Register Library Path
		auto libraryList = m_pServerConfiguration->getLibraryNames();
		for (auto sLibraryName : libraryList) {
			m_pContext->RegisterLibraryPath(sLibraryName, m_pServerConfiguration->getLibraryPath(sLibraryName), m_pServerConfiguration->getResourcePath(sLibraryName));
		}

		std::string sFirstRunSetupCode = m_pServerConfiguration->getFirstRunSetupCode();
		if (!sFirstRunSetupCode.empty())
			m_pContext->SetFirstRunSetupCode(sFirstRunSetupCode);

		m_pContext->Log("Loading " + m_pServerConfiguration->getPackageName() + " (" + m_pServerConfiguration->getPackageConfig() + ")", LibMC::eLogSubSystem::System, LibMC::eLogLevel::Message);
		std::string sPackageConfigurationXML = m_pServerIO->readConfigurationString(m_pServerConfiguration->getPackageConfig());

		m_pContext->Log("Parsing package configuration", LibMC::eLogSubSystem::System, LibMC::eLogLevel::Message);
		m_pContext->ParseConfiguration(sPackageConfigurationXML);

		for (auto iParameterOverride : m_ParameterOverrides) {
			m_pContext->Log("Overriding parameter: " + iParameterOverride.first + " = " + iParameterOverride.second, LibMC::eLogSubSystem::System, LibMC::eLogLevel::Message);
			m_pContext->SetParameterOverride(iParameterOverride.first, iParameterOverride.second);
		}

		m_pContext->Log("Loading HTTP Client from " + m_pServerConfiguration->getPackageCoreClient() + "...", LibMC::eLogSubSystem::System, LibMC::eLogLevel::Message);
		m_pContext->LoadClientPackage(m_pServerConfiguration->getPackageCoreClient());

		std::string sAPIDocsPackage = m_pServerConfiguration->getPackageAPIDocs();
		if (!sAPIDocsPackage.empty()) {
			m_pContext->Log("Loading API Documentation from " + sAPIDocsPackage + "...", LibMC::eLogSubSystem::System, LibMC::eLogLevel::Message);
			m_pContext->LoadAPIDocumentation(sAPIDocsPackage);
		} else {
			m_pContext->Log("No API Documentation package defined.", LibMC::eLogSubSystem::System, LibMC::eLogLevel::Message);
		}


		std::string sHostName = m_pServerConfiguration->getHostName();
		uint32_t nPort = m_pServerConfiguration->getPort();

		m_bUseHTTPS = m_pServerConfiguration->useSSL();
		m_nPort = nPort;
		m_sHostName = sHostName;

		m_pContext->StartAllThreads();

		try {

			auto streamHandler = [this](const httplib::Request& req, httplib::Response& res) {

				try {

				std::string sPath = req.path;
				if (sPath.length() > 8) {
					if (sPath.substr(0, 8) == "/stream/") {

						//std::cout << req.path << std::endl;

						std::string sStreamIdentifier = sPath.substr(8);
						if (!AMCCommon::CUtils::stringIsUUIDString(sStreamIdentifier)) {
							res.status = 404;
							res.set_content("Stream not found", "text/plain");
							return;
						}

						std::string sStreamUUID = AMCCommon::CUtils::normalizeUUIDString(sStreamIdentifier);

						std::string sBoundary = AMCCommon::CUtils::calculateRandomSHA256String(4) + "_" + sStreamUUID;


						auto pStreamConnection = m_pContext->CreateStreamConnection(sStreamUUID);

						auto streamType = pStreamConnection->GetStreamType();

						std::string sContentType;
						switch (streamType) {
							case LibMC::eStreamConnectionType::JSONEventStream: 
								sContentType = "text/event-stream";
								break;

							case LibMC::eStreamConnectionType::JPEGImageStream:
								sContentType = "multipart/x-mixed-replace;boundary=" + sBoundary;
								break;

							default:
								res.status = 404;
								res.set_content("Stream not found", "text/plain");
								return;
						}
							
						// Handle CORS preflight requests
						if (req.method == "OPTIONS") {
							res.set_header("Access-Control-Allow-Origin", "*"); // Allow all origins
							res.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
							res.set_header("Access-Control-Allow-Headers", "Authorization, Content-Type");
							res.status = 200; // HTTP OK
							return;
						}

						// Add CORS headers to regular responses
						res.set_header("Access-Control-Allow-Origin", "*");
						res.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
						res.set_header("Access-Control-Allow-Headers", "Authorization, Content-Type");

						res.set_header("Connection", "keep-alive");
						res.set_header("Cache-Control", "no-cache");

						httplib::ContentProviderResourceReleaser resourceReleaser = nullptr;

						if (streamType == LibMC::eStreamConnectionType::JSONEventStream) {

							// Native EventSource reconnects send Last-Event-ID; clients that open a new ticket pass lastEventId instead.
							std::string sLastEventID = req.get_header_value("Last-Event-ID");
							if (sLastEventID.empty() && req.has_param("lastEventId"))
								sLastEventID = req.get_param_value("lastEventId");

							uint64_t nResumeEventID = 0;
							if ((!sLastEventID.empty()) && (sLastEventID.length() <= AMC_SERVER_EVENTSTREAM_MAXEVENTIDLENGTH) && (sLastEventID.find_first_not_of("0123456789") == std::string::npos))
								nResumeEventID = std::stoull(sLastEventID);
							pStreamConnection->SetResumeEventID(nResumeEventID);

							// Every open event stream occupies one worker thread of the HTTP server.
							if (m_nOpenEventStreams.fetch_add(1) >= AMC_SERVER_MAXEVENTSTREAMS) {
								m_nOpenEventStreams.fetch_sub(1);
								res.status = 503;
								res.set_header("Retry-After", "5");
								res.set_content("Too many open event streams", "text/plain");
								return;
							}

							auto pReleased = std::make_shared<std::atomic<bool>>(false);
							resourceReleaser = [this, pReleased](bool) {
								if (!pReleased->exchange(true))
									m_nOpenEventStreams.fetch_sub(1);
							};

							res.set_header("X-Accel-Buffering", "no");
						}

						res.set_content_provider(
							sContentType.c_str (),
							[pStreamConnection, this, streamType, sBoundary](size_t offset, httplib::DataSink& sink) -> bool {
								try {
									if (!sink.is_writable())
										return false;

									if (streamType == LibMC::eStreamConnectionType::JSONEventStream) {
										if (offset == 0) {
											std::string sInitial = "retry: " + std::to_string(AMC_SERVER_EVENTSTREAM_RETRY_MS) + "\n: connected\n\n";
											sink.os.write(sInitial.c_str(), sInitial.length());
											sink.os.flush();
										}

										if (!pStreamConnection->IsActive()) {
											sink.done();
											return true;
										}
									}

									uint32_t nIdleDelay = pStreamConnection->GetIdleDelay();
									if (nIdleDelay > 0)
										std::this_thread::sleep_for(std::chrono::milliseconds(nIdleDelay));

									auto pContent = pStreamConnection->GetNewContent();
									if (pContent.get() != nullptr) {
										std::vector<uint8_t> dataBuffer;
										pContent->GetData(dataBuffer);
										std::string sMIMEType = pContent->GetMIMEType();

										if (dataBuffer.size() > 0) {

											switch (streamType) {
												case LibMC::eStreamConnectionType::JSONEventStream: {
													// The stream delivers fully framed SSE events.
													sink.os.write(reinterpret_cast<char*>(dataBuffer.data()), dataBuffer.size());
													sink.os.flush(); // Force immediate sending

													break;
												}

												case LibMC::eStreamConnectionType::JPEGImageStream: {
													std::string sHeader = "--" + sBoundary + "\r\n" +
														"Content-Type: " + sMIMEType + "\r\n" +
														"Content-Length: " + std::to_string (dataBuffer.size()) + "\r\n\r\n";

													sink.os.write(sHeader.c_str(), sHeader.length());
													sink.os.write((char*)dataBuffer.data(), dataBuffer.size());
													std::string sTrailer = "\r\n";
													sink.os.write(sTrailer.c_str(), sTrailer.length());
													sink.os.flush(); // Force immediate sending of frame

													break;
												}

											}									


										}
									}
								}
								catch (std::exception& E) {
									this->log("Internal stream error: " + std::string(E.what()));
									return false;
								}

								return true;
							},
							resourceReleaser
						);
 

					} 
				}


				}
				catch (std::exception& E) {
					this->log("Internal server error: " + std::string(E.what()));
					res.status = 500;
					res.set_content("Internal Server Error", "text/plain");
				}
				catch (...) {
					this->log("Internal server error (Unknown)");

					res.status = 500;
					res.set_content("Internal Server Error", "text/plain");
				}

			};


			auto requestHandler = [this](const httplib::Request& req, httplib::Response& res) {
				try {

					// Handle CORS preflight requests
					if (req.method == "OPTIONS") {
						res.set_header("Access-Control-Allow-Origin", "*"); // Allow all origins
						res.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
						res.set_header("Access-Control-Allow-Headers", "Authorization, Content-Type");
						res.status = 200; // HTTP OK
						return;
					}

					// Add CORS headers to regular responses
					res.set_header("Access-Control-Allow-Origin", "*");
					res.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
					res.set_header("Access-Control-Allow-Headers", "Authorization, Content-Type");

					std::string sAuthorization = std::string(req.get_header_value("authorization"));
					std::string sURL = std::string(req.path);
					std::string sMethod = req.method;

					std::vector <uint8_t> Buffer;
					std::vector <uint8_t> ResultBuffer;
					std::string sContentType;
					uint32_t nHttpCode;

					auto pHandler = m_pContext->CreateAPIRequestHandler(sURL, sMethod, sAuthorization);
					pHandler->SetClientAddress(req.remote_addr);

					if ((req.method == "GET") || (req.method == "HEAD")) {
						// In case of a get request, we can use the query parameters
						for (auto iParamIter : req.params) {
							pHandler->SetRequestParameter(iParamIter.first, iParamIter.second);
						}
					}

					uint32_t nFieldCount = 0;
					if (pHandler->ExpectsFormData(nFieldCount)) {
						for (uint32_t nIndex = 0; nIndex < nFieldCount; nIndex++) {
							std::string sName;
							bool bIsFile = false;
							bool bIsMandatory = false;
							pHandler->GetFormDataDetails(nIndex, sName, bIsFile, bIsMandatory);

							if (bIsFile) {
								auto pFormData = req.get_file_value(sName.c_str());
								std::vector <uint8_t> FormData(pFormData.content.begin(), pFormData.content.end());
								pHandler->SetFormDataField(sName, FormData);
							}
							else {
								auto pFormData = req.get_file_value(sName.c_str());
								pHandler->SetFormStringField(sName, pFormData.content);
							}
						}
					}

					if (pHandler->ExpectsRawBody()) {
						auto body = req.body;
						Buffer.reserve(body.length());
						for (auto c : body)
							Buffer.push_back((uint8_t)c);
					}


					pHandler->Handle(Buffer, sContentType, nHttpCode);

					std::string sContentDispositionName = pHandler->GetContentDispositionName();

					if (!sContentDispositionName.empty()) {
						bool bIsAscii = true;
						for (auto ch : sContentDispositionName) {
							if (!(isalnum(ch) || (ch == '.') || (ch == '.') || (ch == '_') || (ch == '-') || (ch == '~') || (ch == ' '))) {
								bIsAscii = false;
							}
						}

						if (bIsAscii) {
							res.set_header("Content-Disposition", "attachment; filename=\"" + sContentDispositionName + "\"");
						}
						else {
							// Encode in RFC 5987 Encoding
							res.set_header("Content-Disposition", "attachment; filename*=" + AMCCommon::CUtils::encodeRFC5987 (sContentDispositionName));
						}
					}

					if (pHandler->HasStreamResult()) {
						// The body is a storage stream on disk; it is sent in chunks through a content provider,
						// so neither the file size nor the 2 GiB limit of one socket write matters.
						LibMC_uint64 nStreamSize = 0;
						std::string sETag, sLastModified;
						pHandler->GetResultStreamInfo(nStreamSize, sETag, sLastModified);

						res.set_header("Accept-Ranges", "bytes");
						res.set_header("ETag", "\"" + sETag + "\"");
						if (!sLastModified.empty())
							res.set_header("Last-Modified", sLastModified);
						res.set_header("Cache-Control", "no-store");

						bool bSendBody = true;
						if (!req.ranges.empty()) {
							std::string sIfRange = req.get_header_value("If-Range");
							if (!AMCCommon::CHTTPRange::ifRangeMatches(sIfRange, sETag, sLastModified)) {
								// A stale validator means the whole body (RFC 7233). The HTTP library keeps the
								// parsed ranges in the request, which belongs to this thread's call; they are
								// cleared in place, since the library offers no other way to ignore them.
								const_cast<httplib::Request&>(req).ranges.clear();
							}
							else {
								// The HTTP library validates ranges only for bodies in memory; for a content
								// provider it would pass an unsatisfiable range through.
								std::vector<AMCCommon::CHTTPRange::Range> ranges;
								for (auto& range : req.ranges)
									ranges.push_back(AMCCommon::CHTTPRange::Range((int64_t)range.first, (int64_t)range.second));

								if (!AMCCommon::CHTTPRange::normalizeRanges(ranges, nStreamSize)) {
									res.status = 416;
									res.set_header("Content-Range", "bytes */" + std::to_string(nStreamSize));
									res.set_content("", "text/plain");
									bSendBody = false;
								}
								else {
									auto& mutableRanges = const_cast<httplib::Request&>(req).ranges;
									mutableRanges[0].first = (decltype(mutableRanges[0].first))ranges[0].first;
									mutableRanges[0].second = (decltype(mutableRanges[0].second))ranges[0].second;
								}
							}
						}

						if (bSendBody) {
							// The provider runs after this handler returns; the lambdas keep the handler alive.
							// The registry learns about the connection with the first chunk, so HEAD requests and
							// failures before the first byte never count as downloads.
							res.set_content_provider((size_t)nStreamSize, sContentType.c_str(),
								[this, pHandler](size_t nOffset, size_t nLength, httplib::DataSink& sink) -> bool {
									try {
										size_t nChunkLength = nLength;
										if (nChunkLength > AMC_SERVER_DOWNLOADCHUNKSIZE)
											nChunkLength = AMC_SERVER_DOWNLOADCHUNKSIZE;

										std::vector<LibMC_uint8> Chunk;
										pHandler->ReadResultStreamChunk(nOffset, nChunkLength, Chunk);
										if (Chunk.empty())
											return false;

										return sink.write(reinterpret_cast<const char*>(Chunk.data()), Chunk.size());
									}
									catch (const std::exception& E) {
										// Returning false closes the connection; the browser can resume with a range request.
										this->log("Download stream read failed: " + std::string(E.what()));
										return false;
									}
								},
								[this, pHandler](bool bSuccess) {
									// Called from the response destructor for every response, also for HEAD.
									try {
										pHandler->FinishStreamResult(bSuccess);
									}
									catch (const std::exception& E) {
										this->log("Download stream finish failed: " + std::string(E.what()));
									}
								});
							// res.status stays unset: the HTTP library answers 200, or 206 with Content-Range for a range.
						}
					}
					else {
						// Byte ranges only apply to streamed downloads. For every other response, among them the
						// error document of a revoked download ticket, the HTTP library would otherwise cut the
						// small body to the requested range and replace the status by 206 or 416.
						if (!req.ranges.empty())
							const_cast<httplib::Request&>(req).ranges.clear();

						pHandler->GetResultData(ResultBuffer);

						if (!ResultBuffer.empty()) {
							std::string sResult(reinterpret_cast<char*>(ResultBuffer.data()), ResultBuffer.size());

							res.set_content(sResult, sContentType.c_str());

						}
						else {
							res.set_content("", sContentType.c_str());
						}

						res.status = nHttpCode;
						if (nHttpCode == 503)
							res.set_header("Retry-After", "5");
					}

				}
				catch (std::exception& E) {
					this->log("Internal server error: " + std::string(E.what()));
					res.status = 500;
					res.set_content("Internal Server Error", "text/plain");
				}
				catch (...) {
					this->log("Internal server error (Unknown)");

					res.status = 500;
					res.set_content("Internal Server Error", "text/plain");
				}
			};


			if (m_pServerConfiguration->useSSL()) {

#ifdef _WIN32

				CX509Certificate serverCertificate;
				CServerPrivateKey privateKey;

				try {
					serverCertificate.setPEM(m_pServerConfiguration->getServerCertificatePEM());
					privateKey.setPEM(m_pServerConfiguration->getServerPrivateKeyPEM());

					httplib::SSLServer sslsvr(serverCertificate.getCertificate(), privateKey.getPrivateKey());

					sslsvr.new_task_queue = [] { return new httplib::ThreadPool(AMC_SERVER_THREADPOOLSIZE); };
					sslsvr.set_write_timeout(AMC_SERVER_WRITETIMEOUT_SEC, 0);
					sslsvr.Get("^/stream/.*", streamHandler);
					sslsvr.Get("(.*?)", requestHandler);
					sslsvr.Post("(.*?)", requestHandler);
					sslsvr.Put("(.*?)", requestHandler);
					sslsvr.Options("(.*?)", requestHandler);
					sslsvr.set_socket_options(setExclusiveServerSocketOptions);

					if (!sslsvr.bind_to_port(sHostName.c_str(), nPort))
						throw std::runtime_error("could not bind to " + sHostName + ":" + std::to_string(nPort) + " (is the port already in use by another process?)");

					m_bServiceHasBeenStarted = true;

					m_pListeningServerInstance = &sslsvr;
					sslsvr.listen_after_bind();
					m_pListeningServerInstance = nullptr;

					this->log("Terminating all threads...");
					m_pContext->TerminateAllThreads();

				}
				catch (std::exception & E) {
					m_pListeningServerInstance = nullptr;
					this->log("Fatal error: " + std::string(E.what()));

					this->log("Terminating all threads...");
					m_pContext->TerminateAllThreads();
					throw;
				}
#else
				throw std::runtime_error("SSL support is not implemented on this platform!");

#endif // _WIN32
			}
			else {

				try {

					httplib::Server svr;
					svr.new_task_queue = [] { return new httplib::ThreadPool(AMC_SERVER_THREADPOOLSIZE); };
					svr.set_write_timeout(AMC_SERVER_WRITETIMEOUT_SEC, 0);
					svr.Get("^/stream/.*", streamHandler);
					svr.Get("(.*?)", requestHandler);
					svr.Post("(.*?)", requestHandler);
					svr.Put("(.*?)", requestHandler);
					svr.Options("(.*?)", requestHandler);
					svr.set_socket_options(setExclusiveServerSocketOptions);

					if (!svr.bind_to_port(sHostName.c_str(), nPort))
						throw std::runtime_error("could not bind to " + sHostName + ":" + std::to_string(nPort) + " (is the port already in use by another process?)");

					m_pListeningServerInstance = &svr;

					m_bServiceHasBeenStarted = true;

					svr.listen_after_bind();
					m_pListeningServerInstance = nullptr;

					this->log("Terminating all threads...");
					m_pContext->TerminateAllThreads();

				}
				catch (std::exception& E) {
					m_pListeningServerInstance = nullptr;
					this->log("Fatal error: " + std::string(E.what()));

					this->log("Terminating all threads...");
					m_pContext->TerminateAllThreads();
					throw;
				}
			}

			

			this->log("Stopped listening on " + sHostName + ":" + std::to_string(nPort));

		}
		catch (std::exception& E) {

			m_pListeningServerInstance = nullptr;
			m_bFatalErrorOccurred = true;
			this->log("Fatal error while listening on " + sHostName + ":" + std::to_string(nPort));
			this->log(E.what());
		}

	}
	catch (std::exception& E) {
		m_bFatalErrorOccurred = true;
		this->log("Fatal initialization error: " + std::string (E.what ()));
	}
}


void CServer::log(const std::string& sMessage)
{
	m_pServerIO->logMessageString(sMessage);
}

void CServer::addConfigurationParameterOverride(const std::string& sParameterName, const std::string& sParameterValue)
{
	m_ParameterOverrides.emplace_back(sParameterName, sParameterValue);
}


PServerIO CServer::getServerIO()
{
	return m_pServerIO;
}

void CServer::stopListening()
{
	if (m_pListeningServerInstance != nullptr) {
		httplib::Server* pServerInstance = (httplib::Server*)m_pListeningServerInstance;
		pServerInstance->stop();
	}
}

std::string CServer::getServerURL()
{
	if (!m_bServiceHasBeenStarted)
		throw std::runtime_error("service has not been started yet!");

	std::string sIPAddress;
	if (m_sHostName == "0.0.0.0") {
		sIPAddress = "127.0.0.1";
	}
	else {

#ifdef _WIN32

		struct addrinfo hints = { 0 }, * res = nullptr;
		hints.ai_family = AF_INET; // Use IPv4
		hints.ai_socktype = SOCK_STREAM;

		if (getaddrinfo(m_sHostName.c_str(), nullptr, &hints, &res) == 0)
		{
			char ipStr[INET_ADDRSTRLEN] = { 0 };
			sockaddr_in* addr = (sockaddr_in*)res->ai_addr;
			inet_ntop(AF_INET, &(addr->sin_addr), ipStr, sizeof(ipStr));
			freeaddrinfo(res);
			sIPAddress = std::string(ipStr);
		}
		else
		{
			throw std::runtime_error("Unable to resolve hostname " + m_sHostName);
		}

#else
	sIPAddress = m_sHostName;
#endif // _WIN32
	}

	if (m_bUseHTTPS) {
		return "https://" + sIPAddress + ":" + std::to_string(m_nPort);
	}
	else {
		return "http://" + sIPAddress + ":" + std::to_string(m_nPort);
	}
}

bool CServer::getServiceHasBeenStarted()
{
	return m_bServiceHasBeenStarted;
}

bool CServer::getFatalErrorOccurred()
{
	return m_bFatalErrorOccurred;
}

