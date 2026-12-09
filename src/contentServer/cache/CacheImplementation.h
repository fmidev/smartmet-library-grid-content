#pragma once

#include <grid-files/common/ModificationLock.h>
#include <pthread.h>
#include <boost/smart_ptr/atomic_shared_ptr.hpp>
#include <grid-files/common/ThreadLock.h>
#include <grid-files/common/Typedefs.h>
#include <grid-files/grid/Typedefs.h>
#include <macgyver/CacheStats.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <ctime>
#include <map>
#include <set>
#include <string>
#include "../definition/ServiceInterface.h"
#include "../definition/ContentInfoList.h"
#include "../definition/EventGap.h"
#include "../definition/EventInfo.h"
#include "../definition/EventInfoList.h"
#include "../definition/FileInfoList.h"
#include "../definition/GenerationInfoList.h"
#include "../definition/GeometryInfoList.h"
#include "../definition/GeometrySummary.h"
#include "../definition/ProducerInfoList.h"

namespace SmartMet
{
namespace T
{
class ContentInfo;
class FileInfo;
class GenerationInfo;
}
}




namespace SmartMet
{
namespace ContentServer
{

#define CONTENT_LIST_COUNT 2

using ContentTimeCache = std::map<T::GenerationId,std::set<std::string>>;  //!< Map from generation id to a set of forecast time strings.

// ====================================================================================
/*! \brief Snapshot of all indexed metadata used for lock-free read queries.
 *
 *  Two instances are maintained and swapped atomically so that readers never block
 *  writers during a content update cycle. */
// ====================================================================================
class SearchStructure
{
  public:
    T::ProducerInfoList    mProducerInfoList;    //!< Indexed producer records.
    T::GenerationInfoList  mGenerationInfoList;  //!< Indexed generation records.
    T::GeometryInfoList    mGeometryInfoList;    //!< Indexed geometry records.
    T::FileInfoList        mFileInfoList;        //!< File records indexed by file id.
    T::FileInfoList        mFileInfoListByName;  //!< File records indexed by filename.
    T::ContentInfoList     mContentInfoList[CONTENT_LIST_COUNT];  //!< Double-buffered content records.
    T::GeometrySummaryMap_sptr mGeometrySummaries;              //!< Content summaries of the generation geometries (built with the generation time ranges).
    uint                   mSummaryDeletions = 0;                //!< CacheImplementation::mSearchContentDeletions when the summaries were built.
};

//using SearchStructure_sptr = boost::atomic_shared_ptr<SearchStructure>;
using SearchStructure_sptr = std::shared_ptr<SearchStructure>;  //!< Shared pointer to a SearchStructure snapshot.


// ====================================================================================
/*! \brief In-memory content server cache that stays in sync with a master backend.
 *
 *  Mirrors the full content registry (producers, generations, geometries, files and
 *  content records) in RAM.  A background thread polls a master ServiceInterface
 *  (typically RedisImplementation) for change events and applies incremental updates.
 *  All read queries are served entirely from the in-memory structures without touching
 *  the master, giving sub-millisecond latency. */
// ====================================================================================
class CacheImplementation : public ServiceInterface
{
  public:
                    CacheImplementation();
    ~CacheImplementation() override;
    CacheImplementation(const CacheImplementation&) = delete;
    CacheImplementation& operator=(const CacheImplementation&) = delete;

    virtual void    init(T::SessionId sessionId,T::SessionId dataServerSessionId,ServiceInterface *contentStorage);
    bool    isReady() override;
    virtual void    startEventProcessing();
    virtual void    setEventListMaxLength(uint maxLength);
    virtual void    setRequestForwardEnabled(bool enabled);
    virtual void    setContentSwap(bool enabled,uint fileCacheMaxFirstWaitTime,uint fileCacheMaxWaitTime);
    virtual void    setContentUpdateInterval(uint intervalInSec);
    virtual void    setEventGapWaitTime(uint waitTimeInSec);
    uint            getEventGapWaitTime() const { return mEventGapWaitTime; }
    void    shutdown() override;

    void    getCacheStats(Fmi::Cache::CacheStatistics& statistics) const override;
    void    getStateAttributes(std::shared_ptr<T::AttributeNode> parent) override;

    virtual void    eventProcessingThread();

  protected:

    int     _clear(T::SessionId sessionId) override;
    int     _reload(T::SessionId sessionId) override;
    int     _getContentChangeTime(T::SessionId sessionId,time_t& changeTime) override;

    int     _addProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo) override;
    int     _deleteProducerInfoById(T::SessionId sessionId,T::ProducerId producerId) override;
    int     _deleteProducerInfoByName(T::SessionId sessionId,const std::string& producerName) override;
    int     _deleteProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId) override;
    int     _getProducerInfoById(T::SessionId sessionId,T::ProducerId producerId,T::ProducerInfo& producerInfo) override;
    int     _getProducerInfoByName(T::SessionId sessionId,const std::string& producerName,T::ProducerInfo& producerInfo) override;
    int     _getProducerInfoList(T::SessionId sessionId,T::ProducerInfoList& producerInfoList) override;
    int     _getProducerInfoListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ProducerInfoList& producerInfoList) override;
    int     _getProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::ProducerInfoList& producerInfoList) override;
    int     _getProducerInfoCount(T::SessionId sessionId,uint& count) override;
    int     _getProducerNameAndGeometryList(T::SessionId sessionId,std::set<std::string>& list) override;
    int     _getProducerParameterList(T::SessionId sessionId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list) override;
    int     _getProducerParameterListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list) override;
    int     _setProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo) override;

    int     _addGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo) override;
    int     _deleteGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId) override;
    int     _deleteGenerationInfoByName(T::SessionId sessionId,const std::string& generationName) override;
    int     _deleteGenerationInfoListByIdList(T::SessionId sessionId,std::set<T::GenerationId>& generationIdList) override;
    int     _deleteGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId) override;
    int     _deleteGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName) override;
    int     _deleteGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId) override;
    int     _getGenerationIdGeometryIdAndForecastTimeList(T::SessionId sessionId,std::set<std::string>& list) override;
    int     _getGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GenerationInfo& generationInfo) override;
    int     _getGenerationInfoByName(T::SessionId sessionId,const std::string& generationName,T::GenerationInfo& generationInfo) override;
    int     _getGenerationInfoList(T::SessionId sessionId,T::GenerationInfoList& generationInfoList) override;
    int     _getGenerationInfoListByGeometryId(T::SessionId sessionId,T::GeometryId geometryId,T::GenerationInfoList& generationInfoList) override;
    int     _getGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationInfoList& generationInfoList) override;
    int     _getGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::GenerationInfoList& generationInfoList) override;
    int     _getGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GenerationInfoList& generationInfoList) override;
    int     _getLastGenerationInfoByProducerIdAndStatus(T::SessionId sessionId,T::ProducerId producerId,uchar generationStatus,T::GenerationInfo& generationInfo) override;
    int     _getLastGenerationInfoByProducerNameAndStatus(T::SessionId sessionId,const std::string& producerName,uchar generationStatus,T::GenerationInfo& generationInfo) override;
    int     _getGenerationInfoCount(T::SessionId sessionId,uint& count) override;
    int     _setGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo) override;
    int     _setGenerationInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,uchar status) override;
    int     _setGenerationInfoStatusByName(T::SessionId sessionId,const std::string& generationName,uchar status) override;

    int     _addGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo) override;
    int     _deleteGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId) override;
    int     _deleteGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId) override;
    int     _deleteGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId) override;
    int     _deleteGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId) override;
    int     _getGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::GeometryInfo& geometryInfo) override;
    int     _getGeometryInfoList(T::SessionId sessionId,T::GeometryInfoList& geometryInfoList) override;
    int     _getGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryInfoList& geometryInfoList) override;
    int     _getGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GeometryInfoList& geometryInfoList) override;
    int     _getGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GeometryInfoList& geometryInfoList) override;
    int     _getGeometryInfoCount(T::SessionId sessionId,uint& count) override;
    int     _setGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo) override;
    int     _setGeometryInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,uchar status) override;

    int     _addFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo) override;
    int     _addFileInfoWithContentList(T::SessionId sessionId,T::FileInfo& fileInfo,T::ContentInfoList& contentInfoList) override;
    int     _addFileInfoListWithContent(T::SessionId sessionId,uint requestFlags,std::vector<T::FileAndContent>& fileAndContentList) override;
    int     _deleteFileInfoById(T::SessionId sessionId,T::FileId fileId) override;
    int     _deleteFileInfoByName(T::SessionId sessionId,const std::string& filename) override;
    int     _deleteFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId) override;
    int     _deleteFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName) override;
    int     _deleteFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId) override;
    int     _deleteFileInfoListByGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ForecastType forecastType,T::ForecastNumber forecastNumber,time_t forecastTime) override;
    int     _deleteFileInfoListByForecastTimeList(T::SessionId sessionId,std::vector<T::ForecastTime>& forecastTimeList) override;
    int     _deleteFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName) override;
    int     _deleteFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId) override;
    int     _deleteFileInfoListByFileIdList(T::SessionId sessionId,std::set<T::FileId>& fileIdList) override;
    int     _getFileInfoById(T::SessionId sessionId,T::FileId fileId,T::FileInfo& fileInfo) override;
    int     _getFileInfoByName(T::SessionId sessionId,const std::string& filename,T::FileInfo& fileInfo) override;
    int     _getFileInfoList(T::SessionId sessionId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
    int     _getFileInfoListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::FileInfoList& fileInfoList) override;
    int     _getFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
    int     _getFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
    int     _getFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
    int     _getFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
    int     _getFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList) override;
    int     _getFileInfoCount(T::SessionId sessionId,uint& count) override;
    int     _getFileInfoCountByProducerId(T::SessionId sessionId,T::ProducerId producerId,uint& count) override;
    int     _getFileInfoCountByGenerationId(T::SessionId sessionId,T::GenerationId generationId,uint& count) override;
    int     _getFileInfoCountBySourceId(T::SessionId sessionId,T::SourceId sourceId,uint& count) override;
    int     _setFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo) override;

    int     _addEventInfo(T::SessionId sessionId,T::EventInfo& eventInfo) override;
    int     _getLastEventInfo(T::SessionId sessionId,uint requestingServerId,T::EventInfo& eventInfo) override;
    int     _getEventInfoList(T::SessionId sessionId,uint requestingServerId,T::EventId startEventId,int maxRecords,T::EventInfoList& eventInfoList) override;
    int     _getEventInfoCount(T::SessionId sessionId,uint& count) override;

    int     _addContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo) override;
    int     _setContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo) override;
    int     _addContentList(T::SessionId sessionId,T::ContentInfoList& contentInfoList) override;
    int     _deleteContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex) override;
    int     _deleteContentListByFileId(T::SessionId sessionId,T::FileId fileId) override;
    int     _deleteContentListByFileName(T::SessionId sessionId,const std::string& filename) override;
    int     _deleteContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId) override;
    int     _deleteContentListByProducerName(T::SessionId sessionId,const std::string& producerName) override;
    int     _deleteContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId) override;
    int     _deleteContentListByGenerationName(T::SessionId sessionId,const std::string& generationName) override;
    int     _deleteContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId) override;

    int     _getContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ContentInfo& contentInfo) override;
    int     _getContentList(T::SessionId sessionId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByFileId(T::SessionId sessionId,T::FileId fileId,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByFileName(T::SessionId sessionId,const std::string& filename,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,uint requestFlags,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByGenerationIdAndTimeRange(T::SessionId sessionId,T::GenerationId generationId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByGenerationNameAndTimeRange(T::SessionId sessionId,const std::string& generationName,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList) override;
    int     _getContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList) override;

    int     _getContentListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByParameterAndGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByParameterAndGenerationName(T::SessionId sessionId,const std::string& generationName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByParameterAndProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByParameterAndProducerName(T::SessionId sessionId,const std::string& producerName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList) override;
    int     _getContentListByParameterGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel level,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t forecastTime,T::ContentInfoList& contentInfoList) override;

    int     _getContentListOfInvalidIntegrity(T::SessionId sessionId,T::ContentInfoList& contentInfoList) override;

    int     _getContentGeometryIdListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<T::GeometryId>& geometryIdList) override;
    int     _getContentLevelListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList) override;
    int     _getContentLevelListByParameterGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::string parameterKey,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList) override;
    int     _getContentParamListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ContentInfoList& contentParamList) override;
    int     _getContentParamKeyListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList) override;
    int     _getContentParamKeyListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList) override;
    int     _getContentParamKeyListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList) override;
    int     _getContentTimeListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<std::string>& contentTimeList) override;
    int     _getContentTimeListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::set<std::string>& contentTimeList) override;
    int     _getContentTimeListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<std::string>& contentTimeList) override;
    int     _getContentTimeListByProducerId(T::SessionId sessionId,T::ProducerId producerId,std::set<std::string>& contentTimeList) override;
    int     _getContentTimeRangeByProducerAndGenerationId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationId generationId,time_t& startTime,time_t& endTime) override;
    int     _getContentTimeRangeByGenerationId(T::SessionId sessionId,T::GenerationId generationId,time_t& startTime,time_t& endTime) override;

    int     _getContentCount(T::SessionId sessionId,uint& count) override;
    int     _getHashByProducerId(T::SessionId sessionId,T::ProducerId producerId,UInt64 & hash) override;
    int     _getGeometrySummaries(T::SessionId sessionId,T::GeometrySummaryMap_sptr& summaries) override;

    int     _getLevelInfoList(T::SessionId sessionId,T::LevelInfoList& levelInfoList) override;

    int     _updateCachedFiles(T::SessionId sessionId,std::set<T::FileId>& fileIdList) override;

  

    /*! \brief Returns the active search structure. The returned reference keeps it alive even if
        a content update replaces it meanwhile. (The structures used to be raw pointers that an
        update deleted while long running requests could still use them.) */
    SearchStructure_sptr activeSearchStructure() const;
    bool                 hasInvalidIntegrity(SearchStructure& ss,T::ContentInfo& cInfo);
    void                 getCachedContentTimeList(SearchStructure& ss,T::GenerationInfo& generationInfo,std::set<std::string>& contentTimeList);
    void                 addCachedContent(T::ContentInfo *contentInfo);
    bool                 isFileInSearchStructure(T::FileId fileId);
    bool                 isContentInSearchStructure(T::FileId fileId,T::MessageIndex messageIndex);
    void                 addEventFileAndContents(const std::string& eventData);
    void                 addStoredFileAndContents(T::EventInfo& eventInfo);
    bool                 processEventInfoList(T::EventInfoList& eventInfoList,uint& ecnt);
    void                 removeUnknownGenerationTimes();
    void                 updateContentIfRequired();
    bool                 reloadAfterRestart(const T::EventInfo& eventInfo);
    bool                 processNextEvents(uint& len,uint& ecnt);
    bool                 sameStorageStart();
    void                 deleteMarkedRecords();
    bool                 isSearchStructureCurrent();
    bool                 isCachedFileWaitAllowed();
    bool                 isMissingFromLocalCache(T::FileInfo& fInfo);
    T::FileInfo*         getFileMissingFromLocalCache();
    void                 delayContentSwap(T::FileInfo& file);
    void                 reportExceededCachedFileWait();
    SearchStructure_sptr newSearchStructure();
    bool                 updateProducerHashes(SearchStructure& ss,uint contentListIndex);
    bool                 updateGenerationTimeRanges(SearchStructure& ss,const SearchStructure* previous);
    uint                 searchContentsDeleted(uint count);
    T::GeometrySummaryMap_sptr currentGeometrySummaries(const SearchStructure_sptr& ssp);
    bool                 swapSearchStructure(SearchStructure_sptr ssp);
    SearchStructure_sptr createSearchStructure();
    void                 setSearchStructureLocking(SearchStructure& ss,bool enabled);
    void                 deleteMarkedSearchRecords(SearchStructure& ss);
    void                 moveNewMetadata(SearchStructure& ss);
    void                 moveNewProducers(SearchStructure& ss);
    void                 moveNewGeometries(SearchStructure& ss);
    void                 moveNewGenerations(SearchStructure& ss);
    void                 deleteMarkedSearchContentAndFiles(SearchStructure& ss);
    void                 deleteMarkedSearchMetadata(SearchStructure& ss);
    void                 moveNewFilesAndContents(SearchStructure& ss);
    bool                 updateSearchStructure(SearchStructure_sptr ssp);

    virtual bool    isSessionValid(T::SessionId sessionId);

    virtual void    readContentList();
    virtual void    readFileList();
    virtual void    readProducerList();
    virtual void    readGenerationList();
    virtual void    readGeometryList();

    virtual void    event_clear(T::EventInfo& eventInfo);
    virtual void    event_updateLoopStart(T::EventInfo& eventInfo);
    virtual void    event_updateLoopEnd(T::EventInfo& eventInfo);
    virtual void    event_contentServerReload(T::EventInfo& eventInfo);

    virtual void    event_producerAdded(T::EventInfo& eventInfo);
    virtual void    event_producerDeleted(T::EventInfo& eventInfo);
    virtual void    event_producerUpdated(T::EventInfo& eventInfo);
    virtual void    event_producerListDeletedBySourceId(T::EventInfo& eventInfo);

    virtual void    event_generationAdded(T::EventInfo& eventInfo);
    virtual void    event_generationDeleted(T::EventInfo& eventInfo);
    virtual void    event_generationStatusChanged(T::EventInfo& eventInfo);
    virtual void    event_generationUpdated(T::EventInfo& eventInfo);
    virtual void    event_generationListDeletedByProducerId(T::EventInfo& eventInfo);
    virtual void    event_generationListDeletedBySourceId(T::EventInfo& eventInfo);

    virtual void    event_geometryAdded(T::EventInfo& eventInfo);
    virtual void    event_geometryDeleted(T::EventInfo& eventInfo);
    virtual void    event_geometryStatusChanged(T::EventInfo& eventInfo);
    virtual void    event_geometryUpdated(T::EventInfo& eventInfo);
    virtual void    event_geometryListDeletedByProducerId(T::EventInfo& eventInfo);
    virtual void    event_geometryListDeletedByGenerationId(T::EventInfo& eventInfo);
    virtual void    event_geometryListDeletedBySourceId(T::EventInfo& eventInfo);

    virtual void    event_fileAdded(T::EventInfo& eventInfo);
    virtual void    event_fileDeleted(T::EventInfo& eventInfo);
    virtual void    event_fileUpdated(T::EventInfo& eventInfo);
    virtual void    event_fileListDeletedByProducerId(T::EventInfo& eventInfo);
    virtual void    event_fileListDeletedByGenerationId(T::EventInfo& eventInfo);
    virtual void    event_fileListDeletedBySourceId(T::EventInfo& eventInfo);

    virtual void    event_contentListDeletedByFileId(T::EventInfo& eventInfo);
    virtual void    event_contentListDeletedByProducerId(T::EventInfo& eventInfo);
    virtual void    event_contentListDeletedByGenerationId(T::EventInfo& eventInfo);
    virtual void    event_contentListDeletedBySourceId(T::EventInfo& eventInfo);
    virtual void    event_contentAdded(T::EventInfo& eventInfo);
    virtual void    event_contentDeleted(T::EventInfo& eventInfo);
    virtual void    event_contentUpdated(T::EventInfo& eventInfo);

    virtual void    processEvent(T::EventInfo& eventInfo);
    virtual void    processEvents(bool eventThread);

    virtual void    reloadData();
    virtual void    saveData();

    virtual void    updateContent();

    bool                   mReloadActivated;              //!< True when a full reload from master has been triggered.
    bool                   mShutdownRequested;            //!< True after shutdown() has been called.
    bool                   mUpdateInProgress;             //!< True while a bulk content update is running.
    bool                   mRequestForwardEnabled;        //!< When true, write operations are forwarded to the master storage.
    T::SessionId           mSessionId;                    //!< Session identifier used for master queries.
    T::SessionId           mDataServerSessionId = 0;          //!< Session identifier passed to the data server.
    T::EventId             mLastProcessedEventId;         //!< Highest event id already applied to the cache.
    EventGapState          mEventGap;                     //!< The event ids missing from the storage, see checkEventGap.
    uint                   mEventGapWaitTime = 30;        //!< Seconds missing event ids are waited for before a reload.
    T::FileInfoList        mFileInfoList;                 //!< Cached file records.
    T::ProducerInfoList    mProducerInfoList;             //!< Cached producer records.
    T::GenerationInfoList  mGenerationInfoList;           //!< Cached generation records.
    T::GeometryInfoList    mGeometryInfoList;             //!< Cached geometry records.
    T::ContentInfoList     mContentInfoList;              //!< Cached content records.
    T::EventInfoList       mEventInfoList;                //!< Local copy of the event log.
    time_t                 mStartTime;                    //!< Unix timestamp of cache initialisation.
    pthread_t              mThread;                       //!< Handle of the background event-processing thread.
    ThreadLock             mEventProcessingLock;          //!< Prevents concurrent event-processing runs.
    ModificationLock       mModificationLock;             //!< Guards mutable list members during updates.
    ModificationLock       mSearchModificationLock;       //!< Guards the active search-structure pointer swap.
    ServiceInterface*      mContentStorage;               //!< Non-owning pointer to the master content backend.
    time_t                 mContentStorageStartTime;      //!< Start time of the master storage, used to detect restarts.
    time_t                 mContentChangeTime;            //!< Time of the most recent content change.
    bool                   mSaveEnabled;                  //!< True if periodic persistence to disk is enabled.
    std::string            mSaveDir;                      //!< Directory used for persistent snapshots.
    uint                   mFileDeleteCounter;            //!< Running count of file deletions since last reload.
    uint                   mContentDeleteCounter;         //!< Running count of content deletions since last reload.
    std::atomic<uint>      mSearchContentDeletions{0};    //!< Count of the contents marked deleted in the active search structure (without the content swap).
    std::mutex             mSummaryRebuildMutex;          //!< One request at a time builds the summaries again after deletions.
    uint                   mProducerDeleteCounter;        //!< Running count of producer deletions since last reload.
    uint                   mGenerationDeleteCounter;      //!< Running count of generation deletions since last reload.
    uint                   mGeometryDeleteCounter;        //!< Running count of geometry deletions since last reload.
    uint                   mProducerCount;                //!< Total number of cached producers.
    uint                   mGenerationCount;              //!< Total number of cached generations.
    uint                   mGeometryCount;                //!< Total number of cached geometries.
    uint                   mFileCount;                    //!< Total number of cached files.
    uint                   mContentCount;                 //!< Total number of cached content records.
    uint                   mActiveSearchStructure;        //!< Index (0 or 1) of the currently active SearchStructure.
    SearchStructure_sptr   mSearchStructurePtr[2];        //!< Double-buffered search structures. Readers hold a reference for the duration of a request.
    mutable std::shared_mutex mSearchStructurePtrLock;    //!< Guards mSearchStructurePtr and mActiveSearchStructure (held only while copying or replacing a pointer).
    std::size_t            mSsProducerHash;               //!< Hash of the producer list used to detect changes.
    std::size_t            mSsGenerationHash;             //!< Hash of the generation list used to detect changes.
    std::size_t            mSsGeometryHash;               //!< Hash of the geometry list used to detect changes.
    std::size_t            mSsFileHash;                   //!< Hash of the file list used to detect changes.
    std::size_t            mSsContentHash;                //!< Hash of the content list used to detect changes.
    std::size_t            mContentSourceHash;            //!< Hash of the master content source, used to detect full reloads.
    bool                   mContentUpdateRequired;        //!< True when a content refresh is pending.
    time_t                 mContentUpdateTime;            //!< Time of the last content update.
    uint                   mContentUpdateInterval;        //!< Minimum seconds between successive content updates.
    bool                   mContentSwapEnabled;           //!< True when double-buffered search-structure swapping is active.
    uint                   mContentSwapCounter;           //!< Counter used to throttle search-structure swaps.
    ContentTimeCache       mContentTimeCache;             //!< Per-generation cache of available forecast time strings.
    ModificationLock       mContentTimeCache_modificationLock;  //!< Guards mContentTimeCache during updates.
    std::set<uint>         mCachedFiles;                  //!< Set of file ids whose content is explicitly cached.
    uint                   mCachedFiles_waitTime;         //!< Current wait time before rechecking a cached file.
    uint                   mCachedFiles_totalWaitTime;    //!< Accumulated wait time for all cached files.
    uint                   mCachedFiles_maxWaitTime;      //!< Maximum allowed wait time between cached-file rechecks.
    uint                   mCachedFiles_maxFirstWaitTime; //!< Maximum wait time before the first recheck of a cached file.
};


}
}
