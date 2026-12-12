#pragma once

#include <hiredis/hiredis.h>
#include <grid-files/common/ThreadLock.h>
#include <grid-files/common/Typedefs.h>
#include <grid-files/grid/Typedefs.h>
#include <ctime>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "../definition/ServiceInterface.h"
#include "../definition/ContentInfo.h"
#include "../definition/EventInfo.h"
#include "../definition/FileInfo.h"
#include <atomic>

namespace SmartMet
{
namespace T
{
class ContentInfoList;
class FileAndContent;
class FileInfoList;
class ForecastTime;
class GenerationInfo;
class GenerationInfoList;
class GeometryInfo;
class GeometryInfoList;
class ProducerInfo;
class ProducerInfoList;
}
}


namespace SmartMet
{
namespace ContentServer
{

// ====================================================================================
/*! \brief ContentServer backend that stores all metadata in a Redis key-value store.
 *
 *  Uses hiredis to connect to a primary Redis instance and optionally a secondary
 *  (replica) instance for read fallback.  Supports distributed locking via Redis
 *  commands and emits change events consumed by CacheImplementation.  This is the
 *  canonical persistent backend in a standard SmartMet Server deployment. */
// ====================================================================================
class RedisImplementation : public ServiceInterface
{
  public:
                    RedisImplementation();
     ~RedisImplementation() override;
     RedisImplementation(const RedisImplementation&) = delete;
     RedisImplementation& operator=(const RedisImplementation&) = delete;

     virtual void   init(const char *redisAddress,int redisPort,const char *tablePrefix,const char *redisPassword);
     virtual void   init(const char *redisAddress,int redisPort,const char *tablePrefix,bool databaseLockEnabled,const char *redisPassword);
     virtual void   init(const char *redisAddress,int redisPort,const char *tablePrefix,const char *redisSecondaryAddress,int redisSecondaryPort,bool databaseLockEnabled,bool reloadRequired,const char *redisPassword);
     void   shutdown() override;
     virtual void   syncFilenames();
     void   getStateAttributes(std::shared_ptr<T::AttributeNode> parent) override;

     virtual void   lock(const char *function,uint line,UInt64 & key,uint waitTimeInSec,bool resetLock);
     virtual void   unlock(UInt64 key);

   protected:

     int    _clear(T::SessionId sessionId) override;
     int    _reload(T::SessionId sessionId) override;
     int    _getContentChangeTime(T::SessionId sessionId,time_t& changeTime) override;

     int    _addProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo) override;
     int    _deleteProducerInfoById(T::SessionId sessionId,T::ProducerId producerId) override;
     int    _deleteProducerInfoByName(T::SessionId sessionId,const std::string& producerName) override;
     int    _deleteProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId) override;
     int    _getProducerInfoById(T::SessionId sessionId,T::ProducerId producerId,T::ProducerInfo& producerInfo) override;
     int    _getProducerInfoByName(T::SessionId sessionId,const std::string& producerName,T::ProducerInfo& producerInfo) override;
     int    _getProducerInfoList(T::SessionId sessionId,T::ProducerInfoList& producerInfoList) override;
     int    _getProducerInfoListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ProducerInfoList& producerInfoList) override;
     int    _getProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::ProducerInfoList& producerInfoList) override;
     int    _getProducerInfoCount(T::SessionId sessionId,uint& count) override;
     int    _getProducerNameAndGeometryList(T::SessionId sessionId,std::set<std::string>& list) override;
     int    _getProducerParameterList(T::SessionId sessionId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list) override;
     int    _getProducerParameterListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list) override;
     int    _setProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo) override;

     int    _addGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo) override;
     int    _deleteGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId) override;
     int    _deleteGenerationInfoByName(T::SessionId sessionId,const std::string& generationName) override;
     int    _deleteGenerationInfoListByIdList(T::SessionId sessionId,std::set<T::GenerationId>& generationIdList) override;
     int    _deleteGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId) override;
     int    _deleteGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName) override;
     int    _deleteGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId) override;
     int    _getGenerationIdGeometryIdAndForecastTimeList(T::SessionId sessionId,std::set<std::string>& list) override;
     int    _getGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GenerationInfo& generationInfo) override;
     int    _getGenerationInfoByName(T::SessionId sessionId,const std::string& generationName,T::GenerationInfo& generationInfo) override;
     int    _getGenerationInfoList(T::SessionId sessionId,T::GenerationInfoList& generationInfoList) override;
     int    _getGenerationInfoListByGeometryId(T::SessionId sessionId,T::GeometryId geometryId,T::GenerationInfoList& generationInfoList) override;
     int    _getGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationInfoList& generationInfoList) override;
     int    _getGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::GenerationInfoList& generationInfoList) override;
     int    _getGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GenerationInfoList& generationInfoList) override;
     int    _getLastGenerationInfoByProducerIdAndStatus(T::SessionId sessionId,T::ProducerId producerId,uchar generationStatus,T::GenerationInfo& generationInfo) override;
     int    _getLastGenerationInfoByProducerNameAndStatus(T::SessionId sessionId,const std::string& producerName,uchar generationStatus,T::GenerationInfo& generationInfo) override;
     int    _getGenerationInfoCount(T::SessionId sessionId,uint& count) override;
     int    _setGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo) override;
     int    _setGenerationInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,uchar status) override;
     int    _setGenerationInfoStatusByName(T::SessionId sessionId,const std::string& generationName,uchar status) override;

     int    _addGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo) override;
     int    _deleteGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId) override;
     int    _deleteGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId) override;
     int    _deleteGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId) override;
     int    _deleteGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId) override;
     int    _getGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::GeometryInfo& geometryInfo) override;
     int    _getGeometryInfoList(T::SessionId sessionId,T::GeometryInfoList& geometryInfoList) override;
     int    _getGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryInfoList& geometryInfoList) override;
     int    _getGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GeometryInfoList& geometryInfoList) override;
     int    _getGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GeometryInfoList& geometryInfoList) override;
     int    _getGeometryInfoCount(T::SessionId sessionId,uint& count) override;
     int    _setGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo) override;
     int    _setGeometryInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,uchar status) override;

     int    _addFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo) override;
     int    _addFileInfoWithContentList(T::SessionId sessionId,T::FileInfo& fileInfo,T::ContentInfoList& contentInfoList) override;
     int    _addFileInfoListWithContent(T::SessionId sessionId,uint requestFlags,std::vector<T::FileAndContent>& fileAndContentList) override;
     int    _deleteFileInfoById(T::SessionId sessionId,T::FileId fileId) override;
     int    _deleteFileInfoByName(T::SessionId sessionId,const std::string& filename) override;
     int    _deleteFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId) override;
     int    _deleteFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName) override;
     int    _deleteFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId) override;
     int    _deleteFileInfoListByGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ForecastType forecastType,T::ForecastNumber forecastNumber,time_t forecastTime) override;
     int    _deleteFileInfoListByForecastTimeList(T::SessionId sessionId,std::vector<T::ForecastTime>& forecastTimeList) override;
     int    _deleteFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName) override;
     int    _deleteFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId) override;
     int    _deleteFileInfoListByFileIdList(T::SessionId sessionId,std::set<T::FileId>& fileIdList) override;
     int    _getFileInfoById(T::SessionId sessionId,T::FileId fileId,T::FileInfo& fileInfo) override;
     int    _getFileInfoByName(T::SessionId sessionId,const std::string& filename,T::FileInfo& fileInfo) override;
     int    _getFileInfoList(T::SessionId sessionId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
     int    _getFileInfoListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::FileInfoList& fileInfoList) override;
     int    _getFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
     int    _getFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
     int    _getFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
     int    _getFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
     int    _getFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
     int    _getFileInfoCount(T::SessionId sessionId,uint& count) override;
     int    _getFileInfoCountByProducerId(T::SessionId sessionId,T::ProducerId producerId,uint& count) override;
     int    _getFileInfoCountByGenerationId(T::SessionId sessionId,T::GenerationId generationId,uint& count) override;
     int    _getFileInfoCountBySourceId(T::SessionId sessionId,T::SourceId sourceId,uint& count) override;
     int    _setFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo) override;

     int    _addEventInfo(T::SessionId sessionId,T::EventInfo& eventInfo) override;
     int    _getLastEventInfo(T::SessionId sessionId,uint requestingServerId,T::EventInfo& eventInfo) override;
     int    _getEventInfoList(T::SessionId sessionId,uint requestingServerId,T::EventId startEventId,int maxRecords,T::EventInfoList& eventInfoList) override;
     int    _getEventInfoCount(T::SessionId sessionId,uint& count) override;

     int    _addContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo) override;
     int    _setContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo) override;
     int    _addContentList(T::SessionId sessionId,T::ContentInfoList& contentInfoList) override;
     int    _deleteContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex) override;
     int    _deleteContentListByFileId(T::SessionId sessionId,T::FileId fileId) override;
     int    _deleteContentListByFileName(T::SessionId sessionId,const std::string& filename) override;
     int    _deleteContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId) override;
     int    _deleteContentListByProducerName(T::SessionId sessionId,const std::string& producerName) override;
     int    _deleteContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId) override;
     int    _deleteContentListByGenerationName(T::SessionId sessionId,const std::string& generationName) override;
     int    _deleteContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId) override;

     int    _getContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ContentInfo& contentInfo) override;
     int    _getContentList(T::SessionId sessionId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByFileId(T::SessionId sessionId,T::FileId fileId,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByFileName(T::SessionId sessionId,const std::string& filename,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,uint requestFlags,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByGenerationIdAndTimeRange(T::SessionId sessionId,T::GenerationId generationId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByGenerationNameAndTimeRange(T::SessionId sessionId,const std::string& generationName,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList) override;
     int    _getContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList) override;

     int    _getContentListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByParameterAndGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByParameterAndGenerationName(T::SessionId sessionId,const std::string& generationName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByParameterAndProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByParameterAndProducerName(T::SessionId sessionId,const std::string& producerName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList) override;
     int    _getContentListByParameterGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel level,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t forecastTime,T::ContentInfoList& contentInfoList) override;

     int    _getContentListOfInvalidIntegrity(T::SessionId sessionId,T::ContentInfoList& contentInfoList) override;

     int    _getContentGeometryIdListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<T::GeometryId>& geometryIdList) override;
     int    _getContentLevelListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList) override;
     int    _getContentLevelListByParameterGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::string parameterKey,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList) override;
     int    _getContentParamListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ContentInfoList& contentParamList) override;
     int    _getContentParamKeyListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList) override;
     int    _getContentParamKeyListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList) override;
     int    _getContentParamKeyListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList) override;
     int    _getContentTimeListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<std::string>& contentTimeList) override;
     int    _getContentTimeListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::set<std::string>& contentTimeList) override;
     int    _getContentTimeListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<std::string>& contentTimeList) override;
     int    _getContentTimeListByProducerId(T::SessionId sessionId,T::ProducerId producerId,std::set<std::string>& contentTimeList) override;
     int    _getContentTimeRangeByProducerAndGenerationId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationId generationId,time_t& startTime,time_t& endTime) override;
     int    _getContentTimeRangeByGenerationId(T::SessionId sessionId,T::GenerationId generationId,time_t& startTime,time_t& endTime) override;

     int    _getContentCount(T::SessionId sessionId,uint& count) override;
     int    _getHashByProducerId(T::SessionId sessionId,T::ProducerId producerId,UInt64 & hash) override;

     int    _getLevelInfoList(T::SessionId sessionId,T::LevelInfoList& levelInfoList) override;

   

     bool           isConnectionValid();
     int            openConnection();
     void           closeConnection();
     bool           isSessionValid(T::SessionId sessionId);

     T::EventId     addEvent(uint eventType,UInt64 id1,UInt64 id2,UInt64 id3,UInt64 flags);

     int            deleteProducerById(T::ProducerId producerId,bool deleteGenerations,bool deleteGeometries,bool deleteFiles,bool deleteContent);
     int            deleteProducerListBySourceId(T::SourceId sourceId,bool deleteGenerations,bool deleteGeometries,bool deleteFiles,bool deleteContent);
     int            getProducerById(T::ProducerId producerId,T::ProducerInfo& producerInfo);
     int            getProducerByName(const std::string& producerName,T::ProducerInfo& producerInfo);
     int            getProducerList(T::ProducerInfoList& producerInfoList);
     int            getProducerListBySourceId(T::SourceId sourceId,T::ProducerInfoList& producerInfoList);

     int            deleteGenerationById(T::GenerationId generationId,bool deleteGeometries,bool deleteFiles,bool deleteContent);
     int            deleteGenerationListByProducerId(T::ProducerId producerId,bool deleteGeometries,bool deleteFiles,bool deleteContent);
     int            deleteGenerationListBySourceId(T::SourceId sourceId,bool deleteGeometries,bool deleteFiles,bool deleteContent);
     int            getGenerationById(T::GenerationId generationId,T::GenerationInfo& generationInfo);
     int            getGenerationByName(const std::string& generationName,T::GenerationInfo& generationInfo);
     int            getGenerationList(T::GenerationInfoList& generationInfoList);
     int            getGenerationListByProducerId(T::ProducerId producerId,T::GenerationInfoList& generationInfoList);
     int            getGenerationListByGeometryId(T::GeometryId geometryId,T::GenerationInfoList& generationInfoList);
     int            getGenerationListBySourceId(T::SourceId sourceId,T::GenerationInfoList& generationInfoList);

     int            deleteGeometryById(T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,bool deleteFiles,bool deleteContent);
     int            deleteGeometryListByGenerationId(T::GenerationId generationId,bool deleteFiles,bool deleteContent);
     int            deleteGeometryListByProducerId(T::ProducerId producerId,bool deleteFiles,bool deleteContent);
     int            deleteGeometryListBySourceId(T::SourceId sourceId,bool deleteFiles,bool deleteContent);
     int            getGeometryById(T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::GeometryInfo& geometryInfo);
     int            getGeometryList(T::GeometryInfoList& geometryInfoList);
     int            getGeometryListByProducerId(T::ProducerId producerId,T::GeometryInfoList& geometryInfoList);
     int            getGeometryListByGenerationId(T::GenerationId generationId,T::GeometryInfoList& geometryInfoList);
     int            getGeometryListByGenerationIdList(std::set<T::GenerationId>& generationIdList,T::GeometryInfoList& geometryInfoList);
     int            getGeometryListBySourceId(T::SourceId sourceId,T::GeometryInfoList& geometryInfoList);
     int            deleteGeometryListByGenerationIdList(std::set<T::GenerationId>& generationIdList,bool deleteFiles,bool deleteContent);

     int            deleteFileById(T::FileId fileId,bool deleteContent);
     int            deleteFileListByGenerationId(T::GenerationId generationId,bool deleteContent);
     int            deleteFileListByGenerationIdList(std::set<T::GenerationId>& generationIdList,bool deleteContent);
     int            deleteFileListByProducerId(T::ProducerId producerId,bool deleteContent);
     int            deleteFileListBySourceId(T::SourceId sourceId,bool deleteContent);
     int            getFileById(T::FileId fileId,T::FileInfo& fileInfo);
     int            getFileList(T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList);
     int            getFileListByGenerationId(T::GenerationId generationId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList);
     int            getFileListByGenerationIdList(std::set<T::GenerationId>& generationIdList,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList);
     int            getFileListByProducerId(T::ProducerId producerId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList);
     int            getFileListBySourceId(T::SourceId sourceId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList);

     int            setContent(const T::ContentInfo& contentInfo);
     int            deleteContent(T::FileId fileId,T::MessageIndex messageIndex);
     int            removeContentRecord(T::FileId fileId,T::MessageIndex messageIndex);
     int            removeGeometryRecord(T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId);
     int            deleteContentByFileId(T::FileId fileId);
     int            deleteContentByGenerationId(T::GenerationId generationId);
     int            deleteContentByGeometry(T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId);
     int            deleteContentByGenerationIdList(std::set<T::GenerationId>& generationIdList);
     int            deleteContentByProducerId(T::ProducerId producerId);
     int            deleteContentBySourceId(T::SourceId sourceId);
     int            getContent(T::FileId fileId,T::MessageIndex messageIndex,T::ContentInfo& contentInfo);
     int            getContent(T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList);
     int            getContentByFileId(T::FileId fileId,T::ContentInfoList& contentInfoList);
     int            getContentByGenerationId(T::GenerationId generationId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList);
     int            getContentByGenerationIdList(std::set<T::GenerationId>& generationIdList,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList);
     int            getContentByGenerationIdAndTimeRange(T::GenerationId generationId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList);
     int            getContentByForecastTimeList(const std::vector<T::ForecastTime>& forecastTimeList,T::ContentInfoList& contentInfoList);
     int            getContentByProducerId(T::ProducerId producerId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList);
     int            getContentBySourceId(T::SourceId sourceId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList);
     int            getContentByParameterId(T::ParamKeyType parameterKeyType,const std::string& parameterKey,T::ContentInfoList& contentInfoList);
     int            getContentByParameterIdAndTimeRange(T::ParamKeyType parameterKeyType,const std::string& parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList);
     int            getContentByParameterIdAndGeneration(T::GenerationId generationId,T::ParamKeyType parameterKeyType,const std::string& parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList);
     int            getContentByParameterIdAndProducer(T::ProducerId producerId,T::ParamKeyType parameterKeyType,const std::string& parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList);
     int            getGenerationTimeAndGeometryList(std::set<std::string>& list);

     void           truncateEvents();

     int            addFilename(const std::string& filename,T::FileId fileId);
     int            addFileContentList(const T::FileInfo& fileInfo,T::ContentInfoList& contentInfoList);
     int            checkContentReferences(const T::ContentInfo& info,T::ProducerInfo& producerInfo,T::GenerationInfo& generationInfo,T::FileInfo& fileInfo);
     void           setEventData(T::EventInfo& eventInfo);
     void           registerLockOwner(UInt64 lockRequestCounter);
     bool           isLockOwnerAlive(UInt64 releaseCounter);
     UInt64         getLockReleaseCounter();
     int            connectRedis(redisContext*& context);
     void           setConnection(redisContext *context);
     bool           authenticateRedis(redisContext *context,int& result);
     int            storeFileOfContentList(T::FileAndContent& ff,uint requestFlags,T::FileId& fileId);
     int            storeNewContentsOfFile(T::FileAndContent& ff,uint requestFlags,T::FileId fileId);
     int            deleteFilename(const std::string& filename);
     T::FileId      getFileId(const std::string& filename);
     void           getFilenames(std::map<std::string,T::FileId>& fileList);


     redisContext*  mContext;                //!< Active hiredis connection context.
     std::string    mTablePrefix;           //!< Prefix prepended to all Redis key names.
     time_t         mStartTime;             //!< Unix timestamp when the implementation was initialised.
     T::EventInfo   mLastEvent;             //!< Most recently written event, used for continuity checks.
     std::string    mRedisAddress;          //!< Hostname or IP of the primary Redis instance.
     int            mRedisPort;             //!< Port of the primary Redis instance.
     std::string    mRedisSecondaryAddress; //!< Hostname or IP of the optional secondary Redis instance.
     int            mRedisSecondaryPort;    //!< Port of the optional secondary Redis instance.
     std::string    mRedisPassword;         //!< Password for default user.
     std::string    mFunction;              //!< Name of the currently executing function, used for lock diagnostics.
     uint           mLine;                  //!< Source line of the current lock acquisition, used for diagnostics.
     std::atomic<bool> mShutdownRequested;     //!< True after shutdown() has been called.
     bool           mDatabaseLockEnabled;   //!< True if distributed Redis locking is used for write operations.
     bool           mReloadRequired;        //!< True if the cache should perform a full reload on startup.
     bool           mConnected = false;     //!< True after the first connection was taken into use.
     long long      mClearCounter = 0;      //!< The clear counter of the Redis when it was read last.
     bool           mClearCounterKnown = false; //!< True if mClearCounter has been read from this connection.
     ThreadLock     mThreadLock;            //!< Serialises concurrent Redis operations.
     time_t         mContentChangeTime;     //!< Time of the most recent content change.
};


}
}
