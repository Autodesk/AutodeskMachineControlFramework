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


#ifndef __AMC_TOOLPATHENTITY
#define __AMC_TOOLPATHENTITY

#include <memory>
#include <string>
#include <thread>
#include <mutex>
#include <set>

#include "amc_toolpathlayerdata.hpp"
#include "amc_toolpathpart.hpp"
#include "amc_xmldocument.hpp"

#include "lib3mf/lib3mf_dynamic.hpp"
#include "libmcdata_dynamic.hpp"


#define AMC_TOOLPATH_MAXREFCOUNT (1024 * 1024 * 1024)

namespace AMC {

	class CToolpathEntity;
	typedef std::shared_ptr<CToolpathEntity> PToolpathEntity;

	enum class eToolpathLayerContent : uint8_t {
		Unknown = 0,
		Empty = 1,
		NonEmpty = 2
	};

	class CToolpathEntity {
	private:		
		uint32_t m_ReferenceCount;

		// ATTENTION: PStorageStream is not thread safe, so it needs to be always protected by a mutex
		std::mutex m_Mutex;
		LibMCData::PStorageStream m_pStorageStream;

		Lib3MF::PWrapper m_p3MFWrapper;
		Lib3MF::PModel m_p3MFModel;
		Lib3MF::PReader m_p3MFReader;
		Lib3MF::PToolpath m_pToolpath;
		Lib3MF::PPersistentReaderSource m_pPersistentSource;

		std::map<std::string, PToolpathPart> m_PartMap;
		std::vector<PToolpathPart> m_PartList;

		std::map<std::pair<std::string, std::string>, PToolpathCustomSegmentAttribute> m_CustomSegmentAttributeMap;
		std::vector<PToolpathCustomSegmentAttribute> m_CustomSegmentAttributes;

		std::map<std::string, Lib3MF::PAttachment> m_Attachments;
		std::map<std::string, Lib3MF::PAttachment> m_AttachmentsByRelationship;

		std::string m_sDebugName;

		// Per-layer emptiness cache. Guarded by m_Mutex.
		std::vector<eToolpathLayerContent> m_LayerContentCache;

		// MUST be called with m_Mutex locked.
		void cacheLayerContent_Unsafe(uint32_t nLayerIndex, bool bHasSegments);

		bool layerHasSegments(uint32_t nLayerIndex);

		void copyMetaDataNode (AMC::PXMLDocumentNodeInstance pTargetNodeInstance, Lib3MF::PCustomXMLNode pSourceNodeInstance);

		Lib3MF::PAttachment findBinaryMetaData(const std::string& sPath, bool bMustExist);
		Lib3MF::PAttachment findUniqueBinaryMetaDataBySchema(const std::string& sRelationShipSchema, bool bMustExist);

		// MUST be called with m_Mutex locked.
		Lib3MF::PToolpathProfile getProfile_Unsafe(uint32_t nProfileIndex);

		// Extends the range by the nominal value and the modifier bounds of the value in one profile.
		static void includeProfileValueRange(Lib3MF::CToolpathProfile* pProfile, const std::string& sNameSpace, const std::string& sValueName, bool& bFound, double& dMinValue, double& dMaxValue);
		

	public:

		CToolpathEntity(LibMCData::PDataModel pDataModel, const std::string & sStorageStreamUUID, Lib3MF::PWrapper p3MFWrapper, const std::string & sDebugName, bool bAllowEmptyToolpath, const std::set<std::string> & attachmentRelationsToRead);
		virtual ~CToolpathEntity();		

		void IncRef();
		bool DecRef();

		uint32_t getLayerCount();	

		PToolpathLayerData readLayer(uint32_t nLayerIndex, const std::set<std::string>& excludedPartUUIDs = std::set<std::string>());

		// Returns false if all layers in the range are empty. nMaxLayerIndex is clamped to the layer count.
		bool findNonEmptyLayer(uint32_t nMinLayerIndex, uint32_t nMaxLayerIndex, bool bFromMinToMax, uint32_t& nFoundLayerIndex);

		double getUnits();

		std::string getDebugName ();
		
		uint32_t getPartCount();
		PToolpathPart getPart(uint32_t nIndex);
		PToolpathPart findPartByUUID(const std::string & sUUID);

		uint32_t getProfileCount();
		void getProfileInfo(uint32_t nProfileIndex, std::string& sUUID, std::string& sName);
		uint32_t getProfileModifierCount(uint32_t nProfileIndex);
		void getProfileModifierInfo(uint32_t nProfileIndex, uint32_t nModifierIndex, std::string& sNameSpace, std::string& sValueName, LibMCEnv::eToolpathProfileModificationType& modificationType, LibMCEnv::eToolpathProfileModificationFactor& modificationFactor, double& dMinValue, double& dMaxValue);

		// Range of a profile value over all profiles of the build, including the bounds of its modifiers.
		// Returns false if no profile defines the value.
		bool getProfileValueRange(const std::string& sNameSpace, const std::string& sValueName, double& dMinValue, double& dMaxValue);

		bool profileHasValue(uint32_t nProfileIndex, const std::string& sNameSpace, const std::string& sValueName);
		double getProfileDoubleValueDef(uint32_t nProfileIndex, const std::string& sNameSpace, const std::string& sValueName, double dDefaultValue);

		// Range of a profile value in one profile, including the bounds of its modifiers.
		// Returns false if the profile neither defines nor modifies the value.
		bool getProfileValueRange(uint32_t nProfileIndex, const std::string& sNameSpace, const std::string& sValueName, double& dMinValue, double& dMaxValue);

		uint32_t getLayerZInUnits(uint32_t nLayerIndex);
		uint32_t getLayerMinZInUnits(uint32_t nLayerIndex);

		uint32_t getMetaDataCount ();
		void getMetaDataInfo (uint32_t nMetaDataIndex, std::string & sNameSpace, std::string& sName);
		PXMLDocumentInstance getMetaData (uint32_t nMetaDataIndex);
		bool hasUniqueMetaData(const std::string& sNameSpace, const std::string& sName);
		PXMLDocumentInstance findUniqueMetaData(const std::string& sNameSpace, const std::string& sName);

		void registerCustomSegmentAttribute(const std::string& sNameSpace, const std::string& sAttributeName, const LibMCEnv::eToolpathAttributeType eAttributeType);

		bool readThumbnail (std::vector<uint8_t>& thumbnailBuffer, std::string & sMimeType);

		bool hasBinaryMetaData(const std::string& sPath);

		void getBinaryMetaData(const std::string& sPath, uint64_t nMetaDataBufferSize, uint64_t* pMetaDataNeededCount, uint8_t* pMetaDataBuffer);

		std::string getBinaryMetaDataAsString(const std::string& sPath);

		bool hasUniqueBinaryMetaDataSchema(const std::string& sRelationshipSchema);

		void getBinaryMetaDataBySchema(const std::string& sRelationshipSchema, uint64_t nMetaDataBufferSize, uint64_t* pMetaDataNeededCount, uint8_t* pMetaDataBuffer);

		std::string getBinaryMetaDataAsStringBySchema(const std::string& sRelationshipSchema);

		std::string getBinaryMetaDataRelationship(const std::string& sPath);

	};

	
}


#endif //__AMC_TOOLPATHENTITY

