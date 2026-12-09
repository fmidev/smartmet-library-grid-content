#include "CacheImplementation.h"
#include <macgyver/Exception.h>
#include <macgyver/ThreadName.h>
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/common/AutoWriteLock.h>
#include <grid-files/common/AutoReadLock.h>
#include <grid-files/common/AutoThreadLock.h>
#include <grid-files/identification/GridDef.h>
#include <grid-files/common/ShowFunction.h>
#include <macgyver/Hash.h>
#include <boost/make_shared.hpp>
#include <boost/thread/thread.hpp>
#include <grid-files/common/AttributeNode.h>
#include <grid-files/common/Log.h>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>
#include "../definition/ContentInfo.h"
#include "../definition/FileInfo.h"
#include "../definition/GenerationInfo.h"
#include "../definition/GeometryInfo.h"
#include "../definition/LevelInfoList.h"
#include "../definition/ProducerInfo.h"
#include "../definition/ServiceInterface.h"
#include "../definition/ServiceResults.h"


#define FUNCTION_TRACE FUNCTION_TRACE_OFF

namespace SmartMet
{
namespace ContentServer
{


namespace
{
void* CacheImplementation_eventProcessingThread(void *arg)
{
  try
  {
    Fmi::set_thread_name("cs-cache-evt");
    auto *service = (CacheImplementation*)arg;
    service->eventProcessingThread();
    return nullptr;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.printError();
    // A failed worker thread ends the process. std::_Exit does not run the static
    // destructors that the other threads may still be using, unlike exit().
    std::_Exit(-1);
  }
}


// A generation event refers to a generation which could not be read from the content storage.
// The event is not retried, so the failure must at least be visible in the logs.

void reportMissingGeneration(const char *eventName,T::GenerationId generationId,int result)
{
  Fmi::Exception exception(BCP,"Cannot read the generation of a content event from the content storage!");
  exception.addParameter("Event",eventName);
  exception.addParameter("GenerationId",std::to_string(generationId));
  exception.addParameter("ServiceResult",getResultString(result));
  exception.printError();
}



/*! \brief Return the producer parameter line "producer;sourceKey;targetKeyType;targetKey;geometry;1;levelId;level;forecastType;forecastNumber;preload". */

std::string getProducerParameterLine(const std::string& producerName,const std::string& sourceParamKey,T::ParamKeyType targetParameterKeyType,const std::string& targetParamKey,const T::ContentInfo& contentInfo)
{
  T::ParamLevelId paramLevelId = contentInfo.mFmiParameterLevelId;
  char levelBuf[10];
  snprintf(levelBuf,sizeof(levelBuf),"%06d",contentInfo.mParameterLevel);
  return producerName + ";" +
         sourceParamKey + ";" +
         std::to_string(targetParameterKeyType) + ";" +
         targetParamKey + ";" +
         std::to_string(contentInfo.mGeometryId) + ";1;" +
         std::to_string(paramLevelId) + ";" +
         levelBuf + ";" +
         std::to_string(contentInfo.mForecastType) + ";" +
         std::to_string(contentInfo.mForecastNumber) + ";" +
         ((contentInfo.mFlags & T::ContentInfo::Flags::PreloadRequired) != 0 ? "1" : "0");
}
}  // namespace





/*! \brief Constructs the cache with default counters, lists, and update settings. */

CacheImplementation::CacheImplementation()
{
  FUNCTION_TRACE
  try
  {
    mThread = 0;  // joined in the destructor only if the thread was started
    mImplementationType = Implementation::Cache;
    mContentStorage = nullptr;
    mContentStorageStartTime = 0;
    mStartTime = 0;
    mSessionId = 0;
    mShutdownRequested = false;
    mUpdateInProgress = false;
    mRequestForwardEnabled = false;
    mLastProcessedEventId = 0;
    mProducerCount = 0xFFFFFFFF;
    mGenerationCount = 0xFFFFFFFF;
    mGeometryCount = 0xFFFFFFFF;
    mFileCount = 0xFFFFFFFF;
    mContentCount = 0xFFFFFFFF;
    mSaveEnabled = false;
    mSaveDir = "/tmp";
    mReloadActivated = false;
    mProducerDeleteCounter = 0;
    mGenerationDeleteCounter = 0;
    mGeometryDeleteCounter = 0;
    mFileDeleteCounter = 0;
    mContentDeleteCounter = 0;
    mActiveSearchStructure = 0;

    mFileInfoList.setComparisonMethod(T::FileInfo::ComparisonMethod::none);
    mContentInfoList.setComparisonMethod(T::ContentInfo::ComparisonMethod::file_message);
    mGenerationInfoList.setComparisonMethod(T::GenerationInfo::ComparisonMethod::generationId);

    mProducerInfoList.setLockingEnabled(true);
    mGenerationInfoList.setLockingEnabled(true);
    mFileInfoList.setLockingEnabled(true);
    mContentInfoList.setLockingEnabled(true);

    mContentUpdateTime = 0;
    mContentUpdateInterval = 180;
    mContentUpdateRequired = false;
    mContentSwapEnabled = true;
    mSearchStructurePtr[0] = nullptr;
    mSearchStructurePtr[1] = nullptr;
    mContentChangeTime = 0;
    mContentSwapCounter = 0;
    mContentSourceHash = 0;
    mSsProducerHash = 0;
    mSsGenerationHash = 0;
    mSsGeometryHash = 0;
    mSsFileHash = 0;
    mSsContentHash = 0;

    mCachedFiles_waitTime = 20;          // Wait time before the next local cache check
    mCachedFiles_totalWaitTime = 0;      // Total time that the search structure swapping is waited
    mCachedFiles_maxWaitTime = 0;        // The search structure swapping is forced after this wait (in seconds)
    mCachedFiles_maxFirstWaitTime = 0;   // The search structure swapping (the first time) is forced after this wait (in seconds)
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Destructor: stops the event thread and releases search structures. */

CacheImplementation::~CacheImplementation()
{
  FUNCTION_TRACE
  try
  {
    mShutdownRequested = true;
    if (mThread != 0)
    {
      pthread_join(mThread, nullptr);
      mThread = 0;
    }

  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}




/*! \brief Fills in cache statistics for monitoring (no-op placeholder). */

void CacheImplementation::getCacheStats(Fmi::Cache::CacheStatistics& /*statistics*/) const
{
  FUNCTION_TRACE
  try
  {
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Initialises the cache with session IDs and the upstream content storage backend. */

void CacheImplementation::init(T::SessionId sessionId,T::SessionId dataServerSessionId,ServiceInterface *contentStorage)
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::init();Start");
    mStartTime = time(nullptr);
    mSessionId = sessionId;
    mDataServerSessionId = dataServerSessionId;
    mContentStorage = contentStorage;

    if (mContentStorage != nullptr)
    {
      AutoWriteLock lock(&mModificationLock);

      T::EventInfo eventInfo;
      mUpdateInProgress = true;
      mContentStorage->getLastEventInfo(sessionId,0,eventInfo);

      mLastProcessedEventId = eventInfo.mEventId;
      mContentStorageStartTime = eventInfo.mServerTime;

      mProducerCount = 0xFFFFFFFF;
      mGenerationCount = 0xFFFFFFFF;
      mFileCount = 0xFFFFFFFF;
      mContentCount = 0xFFFFFFFF;

      readProducerList();
      readGenerationList();
      readGeometryList();
      readFileList();

      mFileInfoList.sort(T::FileInfo::ComparisonMethod::fileId);

      readContentList();

      mUpdateInProgress = false;
    }
    updateContent();

    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::init();End");
  }
  catch (...)
  {
    mUpdateInProgress = false;
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}







/*! \brief Returns the active search structure (see the header). */

SearchStructure_sptr CacheImplementation::activeSearchStructure() const
{
  std::shared_lock<std::shared_mutex> lock(mSearchStructurePtrLock);
  return mSearchStructurePtr[mActiveSearchStructure];
}





/*! \brief Returns true once the cache has finished loading data from the source. */

bool CacheImplementation::isReady()
{
  FUNCTION_TRACE
  try
  {
    if (mContentSwapEnabled)
    {
      return mContentSwapCounter > 0;
    }

    if (mStartTime > 0)
      return true;

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Enables or disables forwarding of modifying requests to the upstream storage. */

void CacheImplementation::setRequestForwardEnabled(bool enabled)
{
  FUNCTION_TRACE
  try
  {
    mRequestForwardEnabled = enabled;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Sets how often (in seconds) the cache polls the master source for updates. */

void CacheImplementation::setContentUpdateInterval(uint intervalInSec)
{
  FUNCTION_TRACE
  try
  {
    mContentUpdateInterval = intervalInSec;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Appends current cache state and counters to the given attribute tree node. */

void CacheImplementation::getStateAttributes(std::shared_ptr<T::AttributeNode> parent)
{
  FUNCTION_TRACE
  try
  {
    auto ssp = activeSearchStructure();
    if (!ssp)
      return;

    AutoReadLock readLock(&mSearchModificationLock);
    auto records = parent->addAttribute("Data Records");
    records->addAttribute("Producer",ssp->mProducerInfoList.getLength());
    records->addAttribute("Generation",ssp->mGenerationInfoList.getLength());
    records->addAttribute("Geometry",ssp->mGeometryInfoList.getLength());
    records->addAttribute("File",ssp->mFileInfoList.getLength());
    records->addAttribute("Content",ssp->mContentInfoList[0].getLength());

    auto events = parent->addAttribute("Events");
    events->addAttribute("Last event id",std::to_string(mLastProcessedEventId));

    auto swap = parent->addAttribute("Content Swap");
    if (!mContentSwapEnabled)
    {
      swap->addAttribute("Enabled","False");
    }
    else
    {
      swap->addAttribute("Enabled","True");
      long diff = time(nullptr) - mContentUpdateTime;
      swap->addAttribute("Last Swap (seconds ago)",diff);
      swap->addAttribute("Swap Interval (seconds)",mContentUpdateInterval);
    }

    ServiceInterface::getStateAttributes(parent);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Configures double-buffered search-structure swapping and its timeouts. */

void CacheImplementation::setContentSwap(bool enabled,uint fileCacheMaxFirstWaitTime,uint fileCacheMaxWaitTime)
{
  FUNCTION_TRACE
  try
  {
    mContentSwapEnabled = enabled;
    mCachedFiles_maxWaitTime = fileCacheMaxWaitTime;
    mCachedFiles_maxFirstWaitTime = fileCacheMaxFirstWaitTime;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Limits the maximum length of the in-memory event list. */

void CacheImplementation::setEventListMaxLength(uint maxLength)
{
  FUNCTION_TRACE
  try
  {
    mEventInfoList.setMaxLength(maxLength);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Sets how long (seconds) missing event ids are waited for before a reload (checkEventGap). */

void CacheImplementation::setEventGapWaitTime(uint waitTimeInSec)
{
  mEventGapWaitTime = waitTimeInSec;
}





/*! \brief Starts the background thread that consumes events from the master source. */

void CacheImplementation::startEventProcessing()
{
  FUNCTION_TRACE
  try
  {
    pthread_create(&mThread,nullptr,CacheImplementation_eventProcessingThread,this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Requests shutdown and forwards the shutdown to the upstream storage. */

void CacheImplementation::shutdown()
{
  FUNCTION_TRACE
  try
  {
    mShutdownRequested = true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns whether the supplied session id is valid for this cache. */

bool CacheImplementation::isSessionValid(T::SessionId /*sessionId*/)
{
  //FUNCTION_TRACE
  try
  {
    return !mShutdownRequested;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: clears the upstream content storage. */

int CacheImplementation::_clear(T::SessionId sessionId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->clear(sessionId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: triggers a reload of the cache contents from the master source. */

int CacheImplementation::_reload(T::SessionId sessionId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    mContentStorage->reload(sessionId);

    reloadData();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reloads all producer/generation/geometry/file/content lists from the source. */

void CacheImplementation::reloadData()
{
  FUNCTION_TRACE
  try
  {
    mReloadActivated = true;
    if (mContentStorage != nullptr)
    {
      AutoWriteLock lock(&mModificationLock);

      T::EventInfo eventInfo;
      mUpdateInProgress = true;
      mContentStorage->getLastEventInfo(0,0,eventInfo);

      mLastProcessedEventId = eventInfo.mEventId;
      mEventGap = EventGapState();

      // The data is now from this start of the storage: a reload asked by a client
      // (_reload) must not be followed by a second one for the restart of the storage.
      if (eventInfo.mServerTime > 0)
        mContentStorageStartTime = eventInfo.mServerTime;

      mProducerCount = 0xFFFFFFFF;
      mGenerationCount = 0xFFFFFFFF;
      mGeometryCount = 0xFFFFFFFF;
      mFileCount = 0xFFFFFFFF;
      mContentCount = 0xFFFFFFFF;

      readProducerList();
      readGenerationList();
      readGeometryList();
      readFileList();

      mFileInfoList.sort(T::FileInfo::ComparisonMethod::fileId);

      readContentList();

      if (!mContentSwapEnabled)
      {
        // Without the content swap the next update adds the lists just read into the search structure,
        // which must not keep the old records.

        auto ssp = activeSearchStructure();
        if (ssp)
        {
          AutoWriteLock writeLock(&mSearchModificationLock);

          for (int t=CONTENT_LIST_COUNT-1; t>= 0; t--)
            ssp->mContentInfoList[t].clear();

          ssp->mFileInfoListByName.clear();
          ssp->mFileInfoList.clear();
          ssp->mGeometryInfoList.clear();
          ssp->mGenerationInfoList.clear();
          ssp->mProducerInfoList.clear();
        }
      }

      mUpdateInProgress = false;
      mContentUpdateTime = 0;
    }
    mReloadActivated = false;
    updateContent();

    // The clients (a data server, query server, cache or merge) see a reload as a restart of
    // this cache: they must drop what they hold and read everything again, since the event ids
    // of the reloaded data may differ (another Redis after a switch). Set only now that the
    // new data is searchable.
    if (mContentStorage != nullptr)
      mStartTime = std::max(time(nullptr),mStartTime + 1);
  }
  catch (...)
  {
    mReloadActivated = false;
    mUpdateInProgress = false;
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the time of the most recent content change. */

int CacheImplementation::_getContentChangeTime(T::SessionId sessionId,time_t& changeTime)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    changeTime = mContentChangeTime;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: adds a producer record via the upstream storage. */

int CacheImplementation::_addProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->addProducerInfo(sessionId,producerInfo);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: updates an existing producer record via the upstream storage. */

int CacheImplementation::_setProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->setProducerInfo(sessionId,producerInfo);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes a producer by id via the upstream storage. */

int CacheImplementation::_deleteProducerInfoById(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteProducerInfoById(sessionId,producerId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes a producer by name via the upstream storage. */

int CacheImplementation::_deleteProducerInfoByName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

     int result = mContentStorage->deleteProducerInfoByName(sessionId,producerName);
     processEvents(false);
     return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the producer info matching the given id. */

int CacheImplementation::_getProducerInfoById(T::SessionId sessionId,T::ProducerId producerId,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getProducerInfoById(sessionId,producerId,producerInfo);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mProducerInfoList.getProducerInfoById(producerId,producerInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      if (!ssp->mProducerInfoList.getProducerInfoById(producerId,producerInfo))
        return Result::DATA_NOT_FOUND;
    }
    else
    {
      if (!ssp->mProducerInfoList.getProducerInfoById(producerId,producerInfo))
        return Result::DATA_NOT_FOUND;
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all producers belonging to the given source id. */

int CacheImplementation::_deleteProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteProducerInfoListBySourceId(sessionId,sourceId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the producer info matching the given name. */

int CacheImplementation::_getProducerInfoByName(T::SessionId sessionId,const std::string& producerName,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getProducerInfoByName(sessionId,producerName,producerInfo);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mProducerInfoList.getProducerInfoByName(producerName,producerInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      if (!ssp->mProducerInfoList.getProducerInfoByName(producerName,producerInfo))
        return Result::DATA_NOT_FOUND;
    }
    else
    {
      if (!ssp->mProducerInfoList.getProducerInfoByName(producerName,producerInfo))
        return Result::DATA_NOT_FOUND;
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the full list of cached producer records. */

int CacheImplementation::_getProducerInfoList(T::SessionId sessionId,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getProducerInfoList(sessionId,producerInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      producerInfoList = mProducerInfoList;
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    producerInfoList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      producerInfoList = ssp->mProducerInfoList;
    }
    else
    {
      producerInfoList = ssp->mProducerInfoList;
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns producers that publish the given parameter key. */

int CacheImplementation::_getProducerInfoListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getProducerInfoListByParameter(sessionId,parameterKeyType,parameterKey,producerInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    producerInfoList.clear();

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    T::ContentInfoList contentInfoList;

    time_t startTime = 0;
    time_t endTime = 0xFFFFFFFF;

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    T::FmiParamId fmiId = 0;

    switch (parameterKeyType)
    {
      case T::ParamKeyTypeValue::FMI_ID:
        fmiId = toUInt32(parameterKey);
        break;

      case T::ParamKeyTypeValue::FMI_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByFmiName(parameterKey);
        break;

      case T::ParamKeyTypeValue::GRIB_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseName(parameterKey);
        break;

      case T::ParamKeyTypeValue::NETCDF_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNetCdfName(parameterKey);
        break;

      case T::ParamKeyTypeValue::BUILD_IN:
        break;

      default:
        return Result::UNKNOWN_PARAMETER_KEY_TYPE;
    }

    if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"FMI-",4) == 0)
      fmiId = toUInt32(parameterKey.c_str()+4);
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey.c_str()+3));
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey.c_str()+5));
    else if (fmiId == 0)
      return Result::UNKNOWN_PARAMETER_NAME;

    ssp->mContentInfoList[1].getContentInfoListByFmiParameterId(fmiId,-1,-1000000000,1000000000,-2,-2,-2,startTime,endTime,0,contentInfoList);

    std::set<T::ProducerId> producerIdList;
    uint len = contentInfoList.getLength();
    T::ProducerId prevProducerId = 0;
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
      if (info != nullptr &&  prevProducerId != info->mProducerId  &&  producerIdList.find(info->mProducerId) == producerIdList.end())
      {
        prevProducerId = info->mProducerId;
        producerIdList.insert(info->mProducerId);

        T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoById(info->mProducerId);
        if (producerInfo != nullptr)
          producerInfoList.addProducerInfo(producerInfo->duplicate());
      }
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Cache override: returns producers belonging to the given source id. */

int CacheImplementation::_getProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getProducerInfoListBySourceId(sessionId,sourceId,producerInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    producerInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mProducerInfoList.getProducerInfoListBySourceId(sourceId,producerInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mProducerInfoList.getProducerInfoListBySourceId(sourceId,producerInfoList);
    }
    else
    {
      ssp->mProducerInfoList.getProducerInfoListBySourceId(sourceId,producerInfoList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the number of cached producer records. */

int CacheImplementation::_getProducerInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getProducerInfoCount(sessionId,count);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mProducerInfoList.getLength();
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      count = ssp->mProducerInfoList.getLength();
    }
    else
    {
      count = ssp->mProducerInfoList.getLength();
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists producer-name/geometry combinations found in the cache. */

int CacheImplementation::_getProducerNameAndGeometryList(T::SessionId sessionId,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getProducerNameAndGeometryList(sessionId,list);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    list.clear();

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    uint pLen = ssp->mProducerInfoList.getLength();
    for (uint p=0; p<pLen; p++)
    {
      T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByIndex(p);
      if (producerInfo != nullptr)
      {
        std::set<T::GeometryId> geometryIdList;

        uint len = ssp->mContentInfoList[0].getLength();
        for (uint t=0; t<len; t++)
        {
          T::ContentInfo *contentInfo = ssp->mContentInfoList[0].getContentInfoByIndex(t);
          if (contentInfo != nullptr && producerInfo->mProducerId == contentInfo->mProducerId  &&  geometryIdList.find(contentInfo->mGeometryId) == geometryIdList.end())
          {
            list.insert(producerInfo->mName + ";" + std::to_string(contentInfo->mGeometryId));
            geometryIdList.insert(contentInfo->mGeometryId);
          }
        }
      }
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct producer parameters across all generations. */

int CacheImplementation::_getProducerParameterList(T::SessionId sessionId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getProducerParameterList(sessionId,sourceParameterKeyType,targetParameterKeyType,list);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    list.clear();

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    T::ProducerInfoList producerList = ssp->mProducerInfoList;
    std::map<T::ProducerId,T::ProducerInfo*> producers;
    uint plen = producerList.getLength();
    for (uint t=0; t<plen; t++)
    {
      T::ProducerInfo *prod = producerList.getProducerInfoByIndex(t);
      if (prod != nullptr)
        producers.insert(std::pair<T::ProducerId,T::ProducerInfo*>(prod->mProducerId,prod));
    }

    std::set<std::size_t> tmpList;

    uint len = ssp->mContentInfoList[0].getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *contentInfo = ssp->mContentInfoList[0].getContentInfoByIndex(t);
      if (contentInfo == nullptr)
        continue;

      std::string sourceParamKey = getParameterKeyByType(*contentInfo,sourceParameterKeyType,true);
      std::string targetParamKey = getParameterKeyByType(*contentInfo,targetParameterKeyType,true);

      if (sourceParamKey.empty()  ||  targetParamKey.empty())
        continue;

      std::size_t seed = 0;
      Fmi::hash_merge(seed,contentInfo->mProducerId);
      Fmi::hash_merge(seed,sourceParamKey);
      Fmi::hash_merge(seed,targetParameterKeyType);
      Fmi::hash_merge(seed,targetParamKey);
      Fmi::hash_merge(seed,contentInfo->mGeometryId);
      Fmi::hash_merge(seed,contentInfo->mFmiParameterLevelId);
      Fmi::hash_merge(seed,contentInfo->mParameterLevel);
      Fmi::hash_merge(seed,contentInfo->mForecastType);
      Fmi::hash_merge(seed,contentInfo->mForecastNumber);

      if (tmpList.find(seed) != tmpList.end())
        continue;

      tmpList.insert(seed);

      auto it = producers.find(contentInfo->mProducerId);
      if (it != producers.end())
        list.insert(getProducerParameterLine(it->second->mName,sourceParamKey,targetParameterKeyType,targetParamKey,*contentInfo));
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct parameters published by the given producer. */

int CacheImplementation::_getProducerParameterListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getProducerParameterListByProducerId(sessionId,producerId,sourceParameterKeyType,targetParameterKeyType,list);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    list.clear();

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    std::set<std::size_t> tmpList;

    uint len = ssp->mContentInfoList[0].getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *contentInfo = ssp->mContentInfoList[0].getContentInfoByIndex(t);
      if (contentInfo != nullptr && contentInfo->mProducerId == producerId)
      {
        std::string sourceParamKey;
        std::string targetParamKey;
        T::ParamLevelId paramLevelId = contentInfo->mFmiParameterLevelId;
        sourceParamKey = getParameterKeyByType(*contentInfo,sourceParameterKeyType,true);


        targetParamKey = getParameterKeyByType(*contentInfo,targetParameterKeyType,true);

        if (!sourceParamKey.empty()  &&  !targetParamKey.empty())
        {
          std::size_t seed = 0;
          Fmi::hash_merge(seed,contentInfo->mProducerId);
          Fmi::hash_merge(seed,sourceParamKey);
          Fmi::hash_merge(seed,targetParameterKeyType);
          Fmi::hash_merge(seed,targetParamKey);
          Fmi::hash_merge(seed,contentInfo->mGeometryId);
          Fmi::hash_merge(seed,paramLevelId);
          Fmi::hash_merge(seed,contentInfo->mParameterLevel);
          Fmi::hash_merge(seed,contentInfo->mForecastType);
          Fmi::hash_merge(seed,contentInfo->mForecastNumber);


          if (tmpList.find(seed) == tmpList.end())
          {
            tmpList.insert(seed);

            char levelBuf[10];
            snprintf(levelBuf,sizeof(levelBuf),"%06d",contentInfo->mParameterLevel);
            std::string tmp =
                  producerInfo->mName + ";" +
                  sourceParamKey + ";" +
                  std::to_string(targetParameterKeyType) + ";" +
                  targetParamKey + ";" +
                  std::to_string(contentInfo->mGeometryId) + ";1;" +
                  std::to_string(paramLevelId) + ";" +
                  levelBuf + ";" +
                  std::to_string(contentInfo->mForecastType) + ";" +
                  std::to_string(contentInfo->mForecastNumber) + ";" +
                  ((contentInfo->mFlags & T::ContentInfo::Flags::PreloadRequired) != 0 ? "1" : "0");
            list.insert(tmp);
          }
        }
      }
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: adds a generation record via the upstream storage. */

int CacheImplementation::_addGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->addGenerationInfo(sessionId,generationInfo);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: updates an existing generation record via the upstream storage. */

int CacheImplementation::_setGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->setGenerationInfo(sessionId,generationInfo);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes a generation by id via the upstream storage. */

int CacheImplementation::_deleteGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteGenerationInfoById(sessionId,generationId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes a generation by name via the upstream storage. */

int CacheImplementation::_deleteGenerationInfoByName(T::SessionId sessionId,const std::string& generationName)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteGenerationInfoByName(sessionId,generationName);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes a batch of generations identified by id list. */

int CacheImplementation::_deleteGenerationInfoListByIdList(T::SessionId sessionId,std::set<T::GenerationId>& generationIdList)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteGenerationInfoListByIdList(sessionId,generationIdList);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all generations belonging to the given producer id. */

int CacheImplementation::_deleteGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteGenerationInfoListByProducerId(sessionId,producerId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all generations belonging to the given producer name. */

int CacheImplementation::_deleteGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteGenerationInfoListByProducerName(sessionId,producerName);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all generations belonging to the given source id. */

int CacheImplementation::_deleteGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteGenerationInfoListBySourceId(sessionId,sourceId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists generation/geometry/forecast-time tuples available in the cache. */

int CacheImplementation::_getGenerationIdGeometryIdAndForecastTimeList(T::SessionId sessionId,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGenerationIdGeometryIdAndForecastTimeList(sessionId,list);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    list.clear();

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    uint len = ssp->mContentInfoList[0].getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = ssp->mContentInfoList[0].getContentInfoByIndex(t);
      if (info != nullptr)
      {
        char st[1000];
        snprintf(st,sizeof(st),"%u;%lu;%d;%d;%d;%s;%ld;%ld;",info->mSourceId,info->mGenerationId,info->mGeometryId,info->mForecastType,info->mForecastNumber,info->getForecastTime(),info->mModificationTime,info->mDeletionTime);
        std::string str = st;
        if (list.find(str) == list.end())
          list.insert(str);
      }
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns generations that include the given geometry id. */

int CacheImplementation::_getGenerationInfoListByGeometryId(T::SessionId sessionId,T::GeometryId geometryId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGenerationInfoListByGeometryId(sessionId,geometryId,generationInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    generationInfoList.clear();

    std::set<T::GenerationId> idList;

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    ssp->mContentInfoList[0].getGenerationIdListByGeometryId(geometryId,idList);

    for (unsigned long it : idList)
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(it);
      if (generationInfo != nullptr)
        generationInfoList.addGenerationInfo(generationInfo->duplicate());
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the generation info matching the given id. */

int CacheImplementation::_getGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGenerationInfoById(sessionId,generationId,generationInfo);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mGenerationInfoList.getGenerationInfoById(generationId,generationInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      if (!ssp->mGenerationInfoList.getGenerationInfoById(generationId,generationInfo))
        return Result::DATA_NOT_FOUND;
    }
    else
    {
      if (!ssp->mGenerationInfoList.getGenerationInfoById(generationId,generationInfo))
        return Result::DATA_NOT_FOUND;
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the generation info matching the given name. */

int CacheImplementation::_getGenerationInfoByName(T::SessionId sessionId,const std::string& generationName,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGenerationInfoByName(sessionId,generationName,generationInfo);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mGenerationInfoList.getGenerationInfoByName(generationName,generationInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      if (!ssp->mGenerationInfoList.getGenerationInfoByName(generationName,generationInfo))
        return Result::DATA_NOT_FOUND;
    }
    else
    {
      if (!ssp->mGenerationInfoList.getGenerationInfoByName(generationName,generationInfo))
        return Result::DATA_NOT_FOUND;
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the full list of cached generations. */

int CacheImplementation::_getGenerationInfoList(T::SessionId sessionId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGenerationInfoList(sessionId,generationInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    generationInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      generationInfoList = mGenerationInfoList;
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;


    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      generationInfoList = ssp->mGenerationInfoList;
    }
    else
    {
      generationInfoList = ssp->mGenerationInfoList;
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns generations belonging to the given producer id. */

int CacheImplementation::_getGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGenerationInfoListByProducerId(sessionId,producerId,generationInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    generationInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mGenerationInfoList.getGenerationInfoListByProducerId(producerId,generationInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mGenerationInfoList.getGenerationInfoListByProducerId(producerId,generationInfoList);
    }
    else
    {
      ssp->mGenerationInfoList.getGenerationInfoListByProducerId(producerId,generationInfoList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns generations belonging to the given producer name. */

int CacheImplementation::_getGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

   if (mUpdateInProgress)
      return mContentStorage->getGenerationInfoListByProducerName(sessionId,producerName,generationInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    generationInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByName(producerName);
      if (producerInfo == nullptr)
        return Result::UNKNOWN_PRODUCER_NAME;

      mGenerationInfoList.getGenerationInfoListByProducerId(producerInfo->mProducerId,generationInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);

      T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByName(producerName);
      if (producerInfo == nullptr)
        return Result::UNKNOWN_PRODUCER_NAME;

      ssp->mGenerationInfoList.getGenerationInfoListByProducerId(producerInfo->mProducerId,generationInfoList);
    }
    else
    {
      T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByName(producerName);
      if (producerInfo == nullptr)
        return Result::UNKNOWN_PRODUCER_NAME;

      ssp->mGenerationInfoList.getGenerationInfoListByProducerId(producerInfo->mProducerId,generationInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns generations belonging to the given source id. */

int CacheImplementation::_getGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGenerationInfoListBySourceId(sessionId,sourceId,generationInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    generationInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mGenerationInfoList.getGenerationInfoListBySourceId(sourceId,generationInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mGenerationInfoList.getGenerationInfoListBySourceId(sourceId,generationInfoList);
    }
    else
    {
      ssp->mGenerationInfoList.getGenerationInfoListBySourceId(sourceId,generationInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the newest generation of a producer matching the given status. */

int CacheImplementation::_getLastGenerationInfoByProducerIdAndStatus(T::SessionId sessionId,T::ProducerId producerId,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getLastGenerationInfoByProducerIdAndStatus(sessionId,producerId,generationStatus,generationInfo);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    AutoReadLock readLock(&mSearchModificationLock);
/*
    T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;
*/
    if (!ssp->mGenerationInfoList.getLastGenerationInfoByProducerIdAndStatus(producerId,generationStatus,generationInfo))
      return Result::DATA_NOT_FOUND;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the newest generation of a named producer matching the given status. */

int CacheImplementation::_getLastGenerationInfoByProducerNameAndStatus(T::SessionId sessionId,const std::string& producerName,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getLastGenerationInfoByProducerNameAndStatus(sessionId,producerName,generationStatus,generationInfo);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    AutoReadLock readLock(&mSearchModificationLock);

    T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    if (!ssp->mGenerationInfoList.getLastGenerationInfoByProducerIdAndStatus(producerInfo->mProducerId,generationStatus,generationInfo))
      return Result::DATA_NOT_FOUND;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the number of cached generation records. */

int CacheImplementation::_getGenerationInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGenerationInfoCount(sessionId,count);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mGenerationInfoList.getLength();
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      count = ssp->mGenerationInfoList.getLength();
    }
    else
    {
      count = ssp->mGenerationInfoList.getLength();
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: sets the status of a generation identified by id. */

int CacheImplementation::_setGenerationInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,uchar status)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->setGenerationInfoStatusById(sessionId,generationId,status);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: sets the status of a generation identified by name. */

int CacheImplementation::_setGenerationInfoStatusByName(T::SessionId sessionId,const std::string& generationName,uchar status)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->setGenerationInfoStatusByName(sessionId,generationName,status);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: adds a geometry record via the upstream storage. */

int CacheImplementation::_addGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->addGeometryInfo(sessionId,geometryInfo);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Cache override: deletes a geometry record by generation/geometry/level ids. */

int CacheImplementation::_deleteGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteGeometryInfoById(sessionId,generationId,geometryId,levelId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all geometry records of the given generation. */

int CacheImplementation::_deleteGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteGeometryInfoListByGenerationId(sessionId,generationId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all geometry records of the given producer. */

int CacheImplementation::_deleteGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteGeometryInfoListByProducerId(sessionId,producerId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all geometry records of the given source id. */

int CacheImplementation::_deleteGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteGeometryInfoListBySourceId(sessionId,sourceId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the geometry info identified by generation/geometry/level. */

int CacheImplementation::_getGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::GeometryInfo& geometryInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGeometryInfoById(sessionId,generationId,geometryId,levelId,geometryInfo);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mGeometryInfoList.getGeometryInfoById(generationId,geometryId,levelId,geometryInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      if (!ssp->mGeometryInfoList.getGeometryInfoById(generationId,geometryId,levelId,geometryInfo))
        return Result::DATA_NOT_FOUND;
    }
    else
    {
      if (!ssp->mGeometryInfoList.getGeometryInfoById(generationId,geometryId,levelId,geometryInfo))
        return Result::DATA_NOT_FOUND;
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Cache override: returns the full list of cached geometry records. */

int CacheImplementation::_getGeometryInfoList(T::SessionId sessionId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGeometryInfoList(sessionId,geometryInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      geometryInfoList = mGeometryInfoList;
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      geometryInfoList = ssp->mGeometryInfoList;
    }
    else
    {
      geometryInfoList = ssp->mGeometryInfoList;
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns geometry records belonging to the given generation. */

int CacheImplementation::_getGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGeometryInfoListByGenerationId(sessionId,generationId,geometryInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mGeometryInfoList.getGeometryInfoListByGenerationId(generationId,geometryInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mGeometryInfoList.getGeometryInfoListByGenerationId(generationId,geometryInfoList);
    }
    else
    {
      ssp->mGeometryInfoList.getGeometryInfoListByGenerationId(generationId,geometryInfoList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Cache override: returns geometry records belonging to the given producer. */

int CacheImplementation::_getGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGeometryInfoListByProducerId(sessionId,producerId,geometryInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mGeometryInfoList.getGeometryInfoListByProducerId(producerId,geometryInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mGeometryInfoList.getGeometryInfoListByProducerId(producerId,geometryInfoList);
    }
    else
    {
      ssp->mGeometryInfoList.getGeometryInfoListByProducerId(producerId,geometryInfoList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns geometry records belonging to the given source id. */

int CacheImplementation::_getGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGeometryInfoListBySourceId(sessionId,sourceId,geometryInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mGeometryInfoList.getGeometryInfoListBySourceId(sourceId,geometryInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mGeometryInfoList.getGeometryInfoListBySourceId(sourceId,geometryInfoList);
    }
    else
    {
      ssp->mGeometryInfoList.getGeometryInfoListBySourceId(sourceId,geometryInfoList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the number of cached geometry records. */

int CacheImplementation::_getGeometryInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getGeometryInfoCount(sessionId,count);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mGeometryInfoList.getLength();
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      count = ssp->mGeometryInfoList.getLength();
    }
    else
    {
      count = ssp->mGeometryInfoList.getLength();
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: updates an existing geometry record via the upstream storage. */

int CacheImplementation::_setGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->setGeometryInfo(sessionId,geometryInfo);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: sets the status of a geometry identified by generation/geometry/level. */

int CacheImplementation::_setGeometryInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,uchar status)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->setGeometryInfoStatusById(sessionId,generationId,geometryId,levelId,status);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: adds a file record via the upstream storage. */

int CacheImplementation::_addFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->addFileInfo(sessionId,fileInfo);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: updates an existing file record via the upstream storage. */

int CacheImplementation::_setFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->setFileInfo(sessionId,fileInfo);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: adds a file together with its content records. */

int CacheImplementation::_addFileInfoWithContentList(T::SessionId sessionId,T::FileInfo& fileInfo,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    return mContentStorage->addFileInfoWithContentList(sessionId,fileInfo,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: adds a batch of files together with their content records. */

int CacheImplementation::_addFileInfoListWithContent(T::SessionId sessionId,uint requestFlags,std::vector<T::FileAndContent>& fileAndContentList)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    return mContentStorage->addFileInfoListWithContent(sessionId,requestFlags,fileAndContentList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes a file record by id via the upstream storage. */

int CacheImplementation::_deleteFileInfoById(T::SessionId sessionId,T::FileId fileId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteFileInfoById(sessionId,fileId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes a file record by filename via the upstream storage. */

int CacheImplementation::_deleteFileInfoByName(T::SessionId sessionId,const std::string& filename)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteFileInfoByName(sessionId,filename);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all files belonging to the given producer id. */

int CacheImplementation::_deleteFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteFileInfoListByProducerId(sessionId,producerId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all files belonging to the given producer name. */

int CacheImplementation::_deleteFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteFileInfoListByProducerName(sessionId,producerName);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all files belonging to the given generation id. */

int CacheImplementation::_deleteFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteFileInfoListByGenerationId(sessionId,generationId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes files matching the given generation, geometry and forecast time. */

int CacheImplementation::_deleteFileInfoListByGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ForecastType forecastType,T::ForecastNumber forecastNumber,time_t forecastTime)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteFileInfoListByGenerationIdAndForecastTime(sessionId,generationId,geometryId,forecastType,forecastNumber,forecastTime);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes files identified by a list of forecast times. */

int CacheImplementation::_deleteFileInfoListByForecastTimeList(T::SessionId sessionId,std::vector<T::ForecastTime>& forecastTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteFileInfoListByForecastTimeList(sessionId,forecastTimeList);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all files belonging to the given generation name. */

int CacheImplementation::_deleteFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteFileInfoListByGenerationName(sessionId,generationName);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all files belonging to the given source id. */

int CacheImplementation::_deleteFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteFileInfoListBySourceId(sessionId,sourceId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes a batch of files identified by file-id list. */

int CacheImplementation::_deleteFileInfoListByFileIdList(T::SessionId sessionId,std::set<T::FileId>& fileIdList)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteFileInfoListByFileIdList(sessionId,fileIdList);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the file info matching the given file id. */

int CacheImplementation::_getFileInfoById(T::SessionId sessionId,T::FileId fileId,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoById(sessionId,fileId,fileInfo);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mFileInfoList.getFileInfoById(fileId,fileInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      if (!ssp->mFileInfoList.getFileInfoById(fileId,fileInfo))
        return Result::DATA_NOT_FOUND;
    }
    else
    {
      if (!ssp->mFileInfoList.getFileInfoById(fileId,fileInfo))
        return Result::DATA_NOT_FOUND;
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the file info matching the given filename. */

int CacheImplementation::_getFileInfoByName(T::SessionId sessionId,const std::string& filename,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoByName(sessionId,filename,fileInfo);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mFileInfoList.getFileInfoByName(filename,fileInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      if (!ssp->mFileInfoListByName.getFileInfoByName(filename,fileInfo))
        return Result::DATA_NOT_FOUND;
    }
    else
    {
      if (!ssp->mFileInfoListByName.getFileInfoByName(filename,fileInfo))
        return Result::DATA_NOT_FOUND;
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a paged list of cached file records. */

int CacheImplementation::_getFileInfoList(T::SessionId sessionId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoList(sessionId,startFileId,maxRecords,fileInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    fileInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mFileInfoList.getFileInfoList(startFileId,maxRecords,fileInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mFileInfoList.getFileInfoList(startFileId,maxRecords,fileInfoList);
    }
    else
    {
      ssp->mFileInfoList.getFileInfoList(startFileId,maxRecords,fileInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns file records matching the given file-id list. */

int CacheImplementation::_getFileInfoListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    fileInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      for (unsigned long & it : fileIdList)
      {
        T::FileInfo *info = mFileInfoList.getFileInfoById(it);
        if (info != nullptr)
          fileInfoList.addFileInfo(info->duplicate());
      }
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    AutoReadLock readLock(&mSearchModificationLock);

    for (unsigned long & it : fileIdList)
    {
      T::FileInfo *info = ssp->mFileInfoList.getFileInfoById(it);
      if (info != nullptr)
        fileInfoList.addFileInfo(info->duplicate());
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Cache override: returns a paged list of files belonging to the given producer id. */

int CacheImplementation::_getFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoListByProducerId(sessionId,producerId,startFileId,maxRecords,fileInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mFileInfoList.getFileInfoListByProducerId(producerId,startFileId,maxRecords,fileInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    AutoReadLock readLock(&mSearchModificationLock);
/*
    T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;
*/
    fileInfoList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mFileInfoList.getFileInfoListByProducerId(producerId,startFileId,maxRecords,fileInfoList);
    }
    else
    {
      ssp->mFileInfoList.getFileInfoListByProducerId(producerId,startFileId,maxRecords,fileInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a paged list of files belonging to the given producer name. */

int CacheImplementation::_getFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoListByProducerName(sessionId,producerName,startFileId,maxRecords,fileInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByName(producerName);
      if (producerInfo == nullptr)
        return Result::UNKNOWN_PRODUCER_NAME;

      mFileInfoList.getFileInfoListByProducerId(producerInfo->mProducerId,startFileId,maxRecords,fileInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    fileInfoList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByName(producerName);
      if (producerInfo == nullptr)
        return Result::UNKNOWN_PRODUCER_NAME;

      ssp->mFileInfoList.getFileInfoListByProducerId(producerInfo->mProducerId,startFileId,maxRecords,fileInfoList);
    }
    else
    {
      T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByName(producerName);
      if (producerInfo == nullptr)
        return Result::UNKNOWN_PRODUCER_NAME;

      ssp->mFileInfoList.getFileInfoListByProducerId(producerInfo->mProducerId,startFileId,maxRecords,fileInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a paged list of files belonging to the given generation id. */

int CacheImplementation::_getFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoListByGenerationId(sessionId,generationId,startFileId,maxRecords,fileInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    fileInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mFileInfoList.getFileInfoListByGenerationId(generationId,startFileId,maxRecords,fileInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mFileInfoList.getFileInfoListByGenerationId(generationId,startFileId,maxRecords,fileInfoList);
    }
    else
    {
      ssp->mFileInfoList.getFileInfoListByGenerationId(generationId,startFileId,maxRecords,fileInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a paged list of files belonging to the given generation name. */

int CacheImplementation::_getFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoListByGenerationName(sessionId,generationName,startFileId,maxRecords,fileInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    fileInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoByName(generationName);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_NAME;

      mFileInfoList.getFileInfoListByGenerationId(generationInfo->mGenerationId,startFileId,maxRecords,fileInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoByName(generationName);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_NAME;

      ssp->mFileInfoList.getFileInfoListByGenerationId(generationInfo->mGenerationId,startFileId,maxRecords,fileInfoList);
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoByName(generationName);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_NAME;

      ssp->mFileInfoList.getFileInfoListByGenerationId(generationInfo->mGenerationId,startFileId,maxRecords,fileInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a paged list of files belonging to the given source id. */

int CacheImplementation::_getFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoListBySourceId(sessionId,sourceId,startFileId,maxRecords,fileInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    fileInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mFileInfoList.getFileInfoListBySourceId(sourceId,startFileId,maxRecords,fileInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mFileInfoList.getFileInfoListBySourceId(sourceId,startFileId,maxRecords,fileInfoList);
    }
    else
    {
      ssp->mFileInfoList.getFileInfoListBySourceId(sourceId,startFileId,maxRecords,fileInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the number of cached file records. */

int CacheImplementation::_getFileInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoCount(sessionId,count);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mFileInfoList.getLength();
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      count = ssp->mFileInfoList.getLength();
    }
    else
    {
      count = ssp->mFileInfoList.getLength();
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the file count for the given producer id. */

int CacheImplementation::_getFileInfoCountByProducerId(T::SessionId sessionId,T::ProducerId producerId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoCountByProducerId(sessionId,producerId,count);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mFileInfoList.getFileInfoCountByProducerId(producerId);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      count = ssp->mFileInfoList.getFileInfoCountByProducerId(producerId);
    }
    else
    {
      count = ssp->mFileInfoList.getFileInfoCountByProducerId(producerId);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Cache override: returns the file count for the given generation id. */

int CacheImplementation::_getFileInfoCountByGenerationId(T::SessionId sessionId,T::GenerationId generationId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoCountByGenerationId(sessionId,generationId,count);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mFileInfoList.getFileInfoCountByGenerationId(generationId);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      count = ssp->mFileInfoList.getFileInfoCountByGenerationId(generationId);
    }
    else
    {
      count = ssp->mFileInfoList.getFileInfoCountByGenerationId(generationId);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the file count for the given source id. */

int CacheImplementation::_getFileInfoCountBySourceId(T::SessionId sessionId,T::SourceId sourceId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getFileInfoCountBySourceId(sessionId,sourceId,count);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mFileInfoList.getFileInfoCountBySourceId(sourceId);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      count = ssp->mFileInfoList.getFileInfoCountBySourceId(sourceId);
    }
    else
    {
      count = ssp->mFileInfoList.getFileInfoCountBySourceId(sourceId);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: adds an event record via the upstream storage. */

int CacheImplementation::_addEventInfo(T::SessionId sessionId,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->addEventInfo(sessionId,eventInfo);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the most recent event for the given requesting server. */

int CacheImplementation::_getLastEventInfo(T::SessionId sessionId,uint requestingServerId,T::EventInfo& eventInfo)
{
  //FUNCTION_TRACE
  try
  {
    // The start time is the one of this cache, not the one in the events of the storage, which
    // can be the start time of the process that wrote the event (Redis). It changes only when
    // this cache starts or reloads its data (reloadData).
    eventInfo.mServerTime = mStartTime;

    if (mReloadActivated)
      return Result::DATA_NOT_FOUND;

    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
    {
      int result = mContentStorage->getLastEventInfo(sessionId,requestingServerId,eventInfo);
      eventInfo.mServerTime = mStartTime;
      return result;
    }

    AutoReadLock lock(&mModificationLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    T::EventInfo *lastEvent = mEventInfoList.getLastEvent();
    if (lastEvent == nullptr)
      return Result::DATA_NOT_FOUND;

    eventInfo = *lastEvent;
    eventInfo.mServerTime = mStartTime;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a paged list of events starting from the given event id. */

int CacheImplementation::_getEventInfoList(T::SessionId sessionId,uint requestingServerId,T::EventId startEventId,int maxRecords,T::EventInfoList& eventInfoList)
{
  //FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    // The events carry the start time of this cache, as in _getLastEventInfo

    if (mUpdateInProgress)
    {
      int result = mContentStorage->getEventInfoList(sessionId,requestingServerId,startEventId,maxRecords,eventInfoList);
      for (T::EventInfo *it = eventInfoList.getFirstEvent(); it != nullptr; it = it->nextItem)
        it->mServerTime = mStartTime;
      return result;
    }

    AutoReadLock lock(&mModificationLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    eventInfoList.clear();

    mEventInfoList.getEventInfoList(startEventId,maxRecords,eventInfoList);
    for (T::EventInfo *it = eventInfoList.getFirstEvent(); it != nullptr; it = it->nextItem)
      it->mServerTime = mStartTime;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the total number of stored events. */

int CacheImplementation::_getEventInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getEventInfoCount(sessionId,count);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    count = mEventInfoList.getLength();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: adds a content record via the upstream storage. */

int CacheImplementation::_addContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->addContentInfo(sessionId,contentInfo);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: updates an existing content record via the upstream storage. */

int CacheImplementation::_setContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->setContentInfo(sessionId,contentInfo);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: adds a batch of content records via the upstream storage. */

int CacheImplementation::_addContentList(T::SessionId sessionId,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->addContentList(sessionId,contentInfoList);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes a content record identified by file id and message index. */

int CacheImplementation::_deleteContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteContentInfo(sessionId,fileId,messageIndex);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all content records belonging to the given file id. */

int CacheImplementation::_deleteContentListByFileId(T::SessionId sessionId,T::FileId fileId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteContentListByFileId(sessionId,fileId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all content records belonging to the given filename. */

int CacheImplementation::_deleteContentListByFileName(T::SessionId sessionId,const std::string& filename)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteContentListByFileName(sessionId,filename);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all content records belonging to the given producer id. */

int CacheImplementation::_deleteContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteContentListByProducerId(sessionId,producerId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all content records belonging to the given producer name. */

int CacheImplementation::_deleteContentListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteContentListByProducerName(sessionId,producerName);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all content records belonging to the given generation id. */

int CacheImplementation::_deleteContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteContentListByGenerationId(sessionId,generationId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all content records belonging to the given generation name. */

int CacheImplementation::_deleteContentListByGenerationName(T::SessionId sessionId,const std::string& generationName)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteContentListByGenerationName(sessionId,generationName);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: deletes all content records belonging to the given source id. */

int CacheImplementation::_deleteContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    int result = mContentStorage->deleteContentListBySourceId(sessionId,sourceId);
    processEvents(false);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the content record matching the file id and message index. */

int CacheImplementation::_getContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentInfo(sessionId,fileId,messageIndex,contentInfo);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      T::ContentInfo *cInfo = mContentInfoList.getContentInfoByFileIdAndMessageIndex(fileId,messageIndex);
      if (cInfo != nullptr)
      {
        contentInfo = *cInfo;
        return Result::OK;
      }
      return Result::DATA_NOT_FOUND;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::ContentInfo *cInfo = ssp->mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(fileId,messageIndex);
      if (cInfo != nullptr)
      {
        contentInfo = *cInfo;
        return Result::OK;
      }
    }
    else
    {
      T::ContentInfo *cInfo = ssp->mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(fileId,messageIndex);
      if (cInfo != nullptr)
      {
        contentInfo = *cInfo;
        return Result::OK;
      }
    }

    return Result::DATA_NOT_FOUND;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a paged list of cached content records. */

int CacheImplementation::_getContentList(T::SessionId sessionId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentList(sessionId,startFileId,startMessageIndex,maxRecords,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mContentInfoList.getContentInfoList(startFileId,startMessageIndex,maxRecords,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;


    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mContentInfoList[0].getContentInfoList(startFileId,startMessageIndex,maxRecords,contentInfoList);
    }
    else
    {
      ssp->mContentInfoList[0].getContentInfoList(startFileId,startMessageIndex,maxRecords,contentInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns content records belonging to the given file id. */

int CacheImplementation::_getContentListByFileId(T::SessionId sessionId,T::FileId fileId,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByFileId(sessionId,fileId,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mContentInfoList.getContentInfoListByFileId(fileId,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mContentInfoList[0].getContentInfoListByFileId(fileId,contentInfoList);
    }
    else
    {
      ssp->mContentInfoList[0].getContentInfoListByFileId(fileId,contentInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns content records belonging to the given file-id list. */

int CacheImplementation::_getContentListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByFileIdList(sessionId,fileIdList,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      for (unsigned long & it : fileIdList)
      {
        T::ContentInfoList contentList;
        mContentInfoList.getContentInfoListByFileId(it,contentList);
        contentInfoList.addContentInfoList(contentList);
      }
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    for (unsigned long & it : fileIdList)
    {
      T::ContentInfoList contentList;
      ssp->mContentInfoList[0].getContentInfoListByFileId(it,contentList);
      contentInfoList.addContentInfoList(contentList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns content records belonging to the given filename. */

int CacheImplementation::_getContentListByFileName(T::SessionId sessionId,const std::string& filename,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByFileName(sessionId,filename,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      T::FileInfo *fileInfo = mFileInfoList.getFileInfoByName(filename);
      if (fileInfo == nullptr)
        return Result::UNKNOWN_FILE_NAME;

      mContentInfoList.getContentInfoListByFileId(fileInfo->mFileId,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);

      T::FileInfo *fileInfo = ssp->mFileInfoListByName.getFileInfoByName(filename);
      if (fileInfo == nullptr)
        return Result::UNKNOWN_FILE_NAME;

      ssp->mContentInfoList[0].getContentInfoListByFileId(fileInfo->mFileId,contentInfoList);
    }
    else
    {
      T::FileInfo *fileInfo = ssp->mFileInfoListByName.getFileInfoByName(filename);
      if (fileInfo == nullptr)
        return Result::UNKNOWN_FILE_NAME;

      ssp->mContentInfoList[0].getContentInfoListByFileId(fileInfo->mFileId,contentInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a paged list of content records for the given producer id. */

int CacheImplementation::_getContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByProducerId(sessionId,producerId,startFileId,startMessageIndex,maxRecords,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mContentInfoList.getContentInfoListByProducerId(producerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;
/*
    T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;
*/

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mContentInfoList[0].getContentInfoListByProducerId(producerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    }
    else
    {
      ssp->mContentInfoList[0].getContentInfoListByProducerId(producerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a paged list of content records for the given producer name. */

int CacheImplementation::_getContentListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByProducerName(sessionId,producerName,startFileId,startMessageIndex,maxRecords,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByName(producerName);
      if (producerInfo == nullptr)
        return Result::UNKNOWN_PRODUCER_NAME;

      mContentInfoList.getContentInfoListByProducerId(producerInfo->mProducerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByName(producerName);
      if (producerInfo == nullptr)
        return Result::UNKNOWN_PRODUCER_NAME;

      ssp->mContentInfoList[0].getContentInfoListByProducerId(producerInfo->mProducerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    }
    else
    {
      T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByName(producerName);
      if (producerInfo == nullptr)
        return Result::UNKNOWN_PRODUCER_NAME;

      ssp->mContentInfoList[0].getContentInfoListByProducerId(producerInfo->mProducerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Cache override: returns a paged list of content records for the given generation id. */

int CacheImplementation::_getContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByGenerationId(sessionId,generationId,startFileId,startMessageIndex,maxRecords,requestFlags,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      mContentInfoList.getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startFileId,startMessageIndex,maxRecords,contentInfoList);

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      if (requestFlags < CONTENT_LIST_COUNT)
        ssp->mContentInfoList[requestFlags].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
      else
        ssp->mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      if (requestFlags < CONTENT_LIST_COUNT)
        ssp->mContentInfoList[requestFlags].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
      else
        ssp->mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a paged list of content records for the given generation name. */

int CacheImplementation::_getContentListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByGenerationName(sessionId,generationName,startFileId,startMessageIndex,maxRecords,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoByName(generationName);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_NAME;

      mContentInfoList.getContentInfoListByGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoByName(generationName);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_NAME;

      ssp->mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoByName(generationName);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_NAME;

      ssp->mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns content records for a generation within a forecast time range. */

int CacheImplementation::_getContentListByGenerationIdAndTimeRange(T::SessionId sessionId,T::GenerationId generationId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByGenerationIdAndTimeRange(sessionId,generationId,startTime,endTime,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      mContentInfoList.getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startTime,endTime,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startTime,endTime,contentInfoList);
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startTime,endTime,contentInfoList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns content records for a generation name within a forecast time range. */

int CacheImplementation::_getContentListByGenerationNameAndTimeRange(T::SessionId sessionId,const std::string& generationName,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByGenerationNameAndTimeRange(sessionId,generationName,startTime,endTime,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoByName(generationName);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_NAME;

      mContentInfoList.getContentInfoListByGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,startTime,endTime,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoByName(generationName);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_NAME;

      ssp->mContentInfoList[1].getContentInfoListByGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,startTime,endTime,contentInfoList);
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoByName(generationName);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_NAME;

      ssp->mContentInfoList[1].getContentInfoListByGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,startTime,endTime,contentInfoList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a paged list of content records for the given source id. */

int CacheImplementation::_getContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListBySourceId(sessionId,sourceId,startFileId,startMessageIndex,maxRecords,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mContentInfoList.getContentInfoListBySourceId(sourceId,startFileId,startMessageIndex,maxRecords,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mContentInfoList[0].getContentInfoListBySourceId(sourceId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    }
    else
    {
      ssp->mContentInfoList[0].getContentInfoListBySourceId(sourceId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: searches content records by parameter, level range and forecast time range. */

int CacheImplementation::_getContentListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {

    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByParameter(sessionId,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentInfoList.clear();

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    T::FmiParamId fmiId = 0;

    switch (parameterKeyType)
    {
      case T::ParamKeyTypeValue::FMI_ID:
        fmiId = toUInt32(parameterKey);
        break;

      case T::ParamKeyTypeValue::FMI_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByFmiName(parameterKey);
        break;

      case T::ParamKeyTypeValue::GRIB_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseName(parameterKey);
        break;

      case T::ParamKeyTypeValue::NETCDF_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNetCdfName(parameterKey);
        break;

      case T::ParamKeyTypeValue::BUILD_IN:
        break;

      default:
        return Result::UNKNOWN_PARAMETER_KEY_TYPE;
    }

    if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"FMI-",4) == 0)
      fmiId = toUInt32(parameterKey.c_str()+4);
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey.c_str()+3));
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey.c_str()+5));
    else if (fmiId == 0)
      return Result::UNKNOWN_PARAMETER_NAME;

    ssp->mContentInfoList[1].getContentInfoListByFmiParameterId(fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: searches content records by parameter restricted to a generation id. */

int CacheImplementation::_getContentListByParameterAndGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByParameterAndGenerationId(sessionId,generationId,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;


    contentInfoList.clear();

    T::FmiParamId fmiId = 0;

    switch (parameterKeyType)
    {
      case T::ParamKeyTypeValue::FMI_ID:
        fmiId = toUInt32(parameterKey);
        break;

      case T::ParamKeyTypeValue::FMI_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByFmiName(parameterKey);
        break;

      case T::ParamKeyTypeValue::GRIB_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseName(parameterKey);
        break;

      case T::ParamKeyTypeValue::NETCDF_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNetCdfName(parameterKey);
        break;

      case T::ParamKeyTypeValue::BUILD_IN:
        break;

      default:
        return Result::UNKNOWN_PARAMETER_KEY_TYPE;
    }

    if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"FMI-",4) == 0)
      fmiId = toUInt32(parameterKey.c_str()+4);
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey.c_str()+3));
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey.c_str()+5));
    else if (fmiId == 0)
      return Result::UNKNOWN_PARAMETER_NAME;

    ssp->mContentInfoList[1].getContentInfoListByFmiParameterIdAndGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: searches content records by parameter restricted to a generation name. */

int CacheImplementation::_getContentListByParameterAndGenerationName(T::SessionId sessionId,const std::string& generationName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByParameterAndGenerationName(sessionId,generationName,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoByName(generationName);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_NAME;

    contentInfoList.clear();

    T::FmiParamId fmiId = 0;

    switch (parameterKeyType)
    {
      case T::ParamKeyTypeValue::FMI_ID:
        fmiId = toUInt32(parameterKey);
        break;

      case T::ParamKeyTypeValue::FMI_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByFmiName(parameterKey);
        break;

      case T::ParamKeyTypeValue::GRIB_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseName(parameterKey);
        break;

      case T::ParamKeyTypeValue::NETCDF_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNetCdfName(parameterKey);
        break;

      case T::ParamKeyTypeValue::BUILD_IN:
        break;

      default:
        return Result::UNKNOWN_PARAMETER_KEY_TYPE;
    }

    if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"FMI-",4) == 0)
      fmiId = toUInt32(parameterKey.c_str()+4);
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey.c_str()+3));
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey.c_str()+5));
    else if (fmiId == 0)
      return Result::UNKNOWN_PARAMETER_NAME;

    ssp->mContentInfoList[1].getContentInfoListByFmiParameterIdAndGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Cache override: searches content records by parameter restricted to a producer id. */

int CacheImplementation::_getContentListByParameterAndProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByParameterAndProducerId(sessionId,producerId,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfoList generationList;
    ssp->mGenerationInfoList.getGenerationInfoListByProducerId(producerId,generationList);

    contentInfoList.clear();

    T::FmiParamId fmiId = 0;

    switch (parameterKeyType)
    {
      case T::ParamKeyTypeValue::FMI_ID:
        fmiId = toUInt32(parameterKey);
        break;

      case T::ParamKeyTypeValue::FMI_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByFmiName(parameterKey);
        break;

      case T::ParamKeyTypeValue::GRIB_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseName(parameterKey);
        break;

      case T::ParamKeyTypeValue::NETCDF_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNetCdfName(parameterKey);
        break;

      case T::ParamKeyTypeValue::BUILD_IN:
        break;

      default:
        return Result::UNKNOWN_PARAMETER_KEY_TYPE;
    }

    if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"FMI-",4) == 0)
      fmiId = toUInt32(parameterKey.c_str()+4);
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey.c_str()+3));
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey.c_str()+5));
    else if (fmiId == 0)
      return Result::UNKNOWN_PARAMETER_NAME;

    ssp->mContentInfoList[1].getContentInfoListByFmiParameterIdAndProducerId(producerInfo->mProducerId,fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Cache override: searches content records by parameter restricted to a producer name. */

int CacheImplementation::_getContentListByParameterAndProducerName(T::SessionId sessionId,const std::string& producerName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByParameterAndProducerName(sessionId,producerName,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_NAME;

    contentInfoList.clear();

    T::FmiParamId fmiId = 0;

    switch (parameterKeyType)
    {
      case T::ParamKeyTypeValue::FMI_ID:
        fmiId = toUInt32(parameterKey);
        break;

      case T::ParamKeyTypeValue::FMI_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByFmiName(parameterKey);
        break;

      case T::ParamKeyTypeValue::GRIB_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseName(parameterKey);
        break;

      case T::ParamKeyTypeValue::NETCDF_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNetCdfName(parameterKey);
        break;

      case T::ParamKeyTypeValue::BUILD_IN:
        break;

      default:
        return Result::UNKNOWN_PARAMETER_KEY_TYPE;
    }

    if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"FMI-",4) == 0)
      fmiId = toUInt32(parameterKey.c_str()+4);
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey.c_str()+3));
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey.c_str()+5));
    else if (fmiId == 0)
      return Result::UNKNOWN_PARAMETER_NAME;

    ssp->mContentInfoList[1].getContentInfoListByFmiParameterIdAndProducerId(producerInfo->mProducerId,fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns content records matching parameter, generation and exact forecast time. */

int CacheImplementation::_getContentListByParameterGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel level,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t forecastTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentListByParameterGenerationIdAndForecastTime(sessionId,generationId,parameterKeyType,parameterKey,parameterLevelId,level,forecastType,forecastNumber,geometryId,forecastTime,contentInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    contentInfoList.clear();

    time_t startTime = 0;
    time_t endTime = 0xFFFFFFFF;

    T::ParamLevel minLevel = level;
    T::ParamLevel maxLevel = level;
    uint requestFlags = 0;
    T::ContentInfoList contentList;

    T::FmiParamId fmiId = 0;

    switch (parameterKeyType)
    {
      case T::ParamKeyTypeValue::FMI_ID:
        fmiId = toUInt32(parameterKey);
        break;

      case T::ParamKeyTypeValue::FMI_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByFmiName(parameterKey);
        break;

      case T::ParamKeyTypeValue::GRIB_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_ID:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey));
        break;

      case T::ParamKeyTypeValue::NEWBASE_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNewbaseName(parameterKey);
        break;

      case T::ParamKeyTypeValue::NETCDF_NAME:
        fmiId = Identification::gridDef.getFmiParameterIdByNetCdfName(parameterKey);
        break;

      case T::ParamKeyTypeValue::BUILD_IN:
        break;

      default:
        return Result::UNKNOWN_PARAMETER_KEY_TYPE;
    }

    if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"FMI-",4) == 0)
      fmiId = toUInt32(parameterKey.c_str()+4);
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByNewbaseId(toUInt32(parameterKey.c_str()+3));
    else if (fmiId == 0  &&  strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      fmiId = Identification::gridDef.getFmiParameterIdByGribId(toUInt32(parameterKey.c_str()+5));
    else if (fmiId == 0)
      return Result::UNKNOWN_PARAMETER_NAME;

    T::ContentInfo *cInfo = ssp->mContentInfoList[1].getContentInfoByFmiParameterIdAndGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,fmiId,parameterLevelId,level,forecastType,forecastNumber,geometryId,forecastTime);
    if (cInfo != nullptr)
    {
      contentInfoList.addContentInfo(cInfo->duplicate());
      return Result::OK;
    }
    ssp->mContentInfoList[1].getContentInfoListByFmiParameterIdAndGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentList);
    contentInfoList = contentList;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return true (and log the error) if the file, generation or producer of the content is missing. */

bool CacheImplementation::hasInvalidIntegrity(SearchStructure& ss,T::ContentInfo& cInfo)
{
  FUNCTION_TRACE
  try
  {
    T::FileInfo *fileInfo = ss.mFileInfoList.getFileInfoById(cInfo.mFileId);
    if (fileInfo == nullptr)
    {
      PRINT_DATA(mDebugLog,"**** INTEGRITY ERROR : File missing (%lu)! *****\n",cInfo.mFileId);
      return true;
    }

    T::GenerationInfo *generationInfo = ss.mGenerationInfoList.getGenerationInfoById(cInfo.mGenerationId);
    if (generationInfo == nullptr)
    {
      PRINT_DATA(mDebugLog,"**** INTEGRITY ERROR : Generation missing (%lu)! *****\n",cInfo.mGenerationId);
      return true;
    }

    T::ProducerInfo *producerInfo = ss.mProducerInfoList.getProducerInfoById(cInfo.mProducerId);
    if (producerInfo == nullptr)
    {
      PRINT_DATA(mDebugLog,"**** INTEGRITY ERROR : Producer missing (%u)! *****\n",cInfo.mProducerId);
      return true;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns content records whose producer/generation/geometry links are inconsistent. */

int CacheImplementation::_getContentListOfInvalidIntegrity(T::SessionId sessionId,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    uint cLen = ssp->mContentInfoList[0].getLength();
    for (uint c=0; c<cLen; c++)
    {
      T::ContentInfo *cInfo = ssp->mContentInfoList[0].getContentInfoByIndex(c);
      if (cInfo != nullptr  &&  hasInvalidIntegrity(*ssp,*cInfo))
        contentInfoList.addContentInfo(cInfo->duplicate());
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct geometry ids referenced by the given generation. */

int CacheImplementation::_getContentGeometryIdListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<T::GeometryId>& geometryIdList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentGeometryIdListByGenerationId(sessionId,generationId,geometryIdList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    geometryIdList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentGeometryIdListByGenerationId(generationInfo->mProducerId,generationId,geometryIdList);
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentGeometryIdListByGenerationId(generationInfo->mProducerId,generationId,geometryIdList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct parameter content entries for the given generation. */

int CacheImplementation::_getContentParamListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ContentInfoList& contentParamList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentParamListByGenerationId(sessionId,generationId,contentParamList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    contentParamList.clear();

    T::ContentInfoList contentInfoList;
    ssp->mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,0,0,1000000,contentInfoList);
    contentInfoList.sort(T::ContentInfo::ComparisonMethod::fmiName_fmiLevelId_level_starttime_file_message);
    uint len = contentInfoList.getLength();
    T::ContentInfo *prev = nullptr;
    T::ContentInfo *currentInfo = nullptr;
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);

      if (info != nullptr  &&  (prev == nullptr ||
          info->getFmiParameterName() != prev->getFmiParameterName() ||
          info->mFmiParameterLevelId != prev->mFmiParameterLevelId ||
          info->mParameterLevel != prev->mParameterLevel ||
          info->mForecastType != prev->mForecastType ||
          info->mForecastNumber != prev->mForecastNumber))
      {
        currentInfo = info->duplicate();
        currentInfo->mMessageIndex = 1;
        contentParamList.addContentInfo(currentInfo);
      }
      else
      {
        currentInfo->mMessageIndex++;
      }
      prev = info;
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct parameter keys for the given generation. */

int CacheImplementation::_getContentParamKeyListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentParamKeyListByGenerationId(sessionId,generationId,parameterKeyType,paramKeyList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    paramKeyList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentParamKeyListByGenerationId(generationInfo->mProducerId,generationId,parameterKeyType,paramKeyList);
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentParamKeyListByGenerationId(generationInfo->mProducerId,generationId,parameterKeyType,paramKeyList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct parameter keys for the given generation and geometry. */

int CacheImplementation::_getContentParamKeyListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentParamKeyListByGenerationAndGeometryId(sessionId,generationId,geometryId,parameterKeyType,paramKeyList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    paramKeyList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentParamKeyListByGenerationAndGeometryId(generationInfo->mProducerId,generationId,geometryId,parameterKeyType,paramKeyList);
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentParamKeyListByGenerationAndGeometryId(generationInfo->mProducerId,generationId,geometryId,parameterKeyType,paramKeyList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct parameter keys for the given generation, geometry and level id. */

int CacheImplementation::_getContentParamKeyListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentParamKeyListByGenerationGeometryAndLevelId(sessionId,generationId,geometryId,levelId,parameterKeyType,paramKeyList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    paramKeyList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentParamKeyListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,parameterKeyType,paramKeyList);
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentParamKeyListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,parameterKeyType,paramKeyList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct levels for the given generation, geometry and level id. */

int CacheImplementation::_getContentLevelListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentLevelListByGenerationGeometryAndLevelId(sessionId,generationId,geometryId,levelId,contentLevelList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentLevelList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentLevelListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,contentLevelList);
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentLevelListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,contentLevelList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct levels for the given parameter, generation, geometry and level id. */

int CacheImplementation::_getContentLevelListByParameterGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::string parameterKey,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentLevelListByParameterGenerationGeometryAndLevelId(sessionId,generationId,geometryId,parameterKey,levelId,contentLevelList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentLevelList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentLevelListByParameterGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,parameterKey,levelId,contentLevelList);
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getContentLevelListByParameterGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,parameterKey,levelId,contentLevelList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Get the forecast times of the generation from the content time cache, or from the contents (caching them when the generation is ready). */

void CacheImplementation::getCachedContentTimeList(SearchStructure& ss,T::GenerationInfo& generationInfo,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock cacheLock(&mContentTimeCache_modificationLock);
    auto it = mContentTimeCache.find(generationInfo.mGenerationId);
    if (it == mContentTimeCache.end())
    {
      ss.mContentInfoList[1].getForecastTimeListByGenerationId(generationInfo.mProducerId,generationInfo.mGenerationId,contentTimeList);

      if (generationInfo.mStatus == T::GenerationInfo::Status::Ready)
      {
        mContentTimeCache_modificationLock.writeLockWhenInsideReadLock();
        if (mContentTimeCache.size() > 100000)
          mContentTimeCache.clear();

        mContentTimeCache.insert(std::pair<T::GenerationId,std::set<std::string>>(generationInfo.mGenerationId,contentTimeList));
        mContentTimeCache_modificationLock.writeUnlock();
      }
    }
    else
    {
      contentTimeList = it->second;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct forecast times for the given generation. */

int CacheImplementation::_getContentTimeListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentTimeListByGenerationId(sessionId,generationId,contentTimeList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentTimeList.clear();

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);
    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    getCachedContentTimeList(*ssp,*generationInfo,contentTimeList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the forecast time range covered by the given producer and generation. */

int CacheImplementation::_getContentTimeRangeByProducerAndGenerationId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationId generationId,time_t& startTime,time_t& endTime)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentTimeRangeByProducerAndGenerationId(sessionId,producerId,generationId,startTime,endTime);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      if (generationInfo->mContentStartTime == 0)
      {
        ssp->mContentInfoList[1].getForecastTimeRangeByGenerationId(producerId,generationId,startTime,endTime,generationInfo->mContentHash);
        generationInfo->mContentStartTime = startTime;
        generationInfo->mContentEndTime = endTime;
      }
      else
      {
        startTime = generationInfo->mContentStartTime;
        endTime = generationInfo->mContentEndTime;
      }
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      if (generationInfo->mContentStartTime == 0)
      {
        ssp->mContentInfoList[1].getForecastTimeRangeByGenerationId(producerId,generationId,startTime,endTime,generationInfo->mContentHash);
        generationInfo->mContentStartTime = startTime;
        generationInfo->mContentEndTime = endTime;
      }
      else
      {
        startTime = generationInfo->mContentStartTime;
        endTime = generationInfo->mContentEndTime;
      }
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the forecast time range covered by the given generation. */

int CacheImplementation::_getContentTimeRangeByGenerationId(T::SessionId sessionId,T::GenerationId generationId,time_t& startTime,time_t& endTime)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentTimeRangeByGenerationId(sessionId,generationId,startTime,endTime);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      if (generationInfo->mContentStartTime == 0)
      {
        ssp->mContentInfoList[1].getForecastTimeRangeByGenerationId(generationInfo->mProducerId,generationId,startTime,endTime,generationInfo->mContentHash);
        generationInfo->mContentStartTime = startTime;
        generationInfo->mContentEndTime = endTime;
      }
      else
      {
        startTime = generationInfo->mContentStartTime;
        endTime = generationInfo->mContentEndTime;
      }
    }
    else
    {
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      if (generationInfo->mContentStartTime == 0)
      {
        ssp->mContentInfoList[1].getForecastTimeRangeByGenerationId(generationInfo->mProducerId,generationId,startTime,endTime,generationInfo->mContentHash);
        generationInfo->mContentStartTime = startTime;
        generationInfo->mContentEndTime = endTime;
      }
      else
      {
        startTime = generationInfo->mContentStartTime;
        endTime = generationInfo->mContentEndTime;
      }
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct forecast times for the given generation and geometry. */

int CacheImplementation::_getContentTimeListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentTimeListByGenerationAndGeometryId(sessionId,generationId,geometryId,contentTimeList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentTimeList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getForecastTimeListByGenerationAndGeometry(generationInfo->mProducerId,generationId,geometryId,contentTimeList);
    }
    else
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getForecastTimeListByGenerationAndGeometry(generationInfo->mProducerId,generationId,geometryId,contentTimeList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct forecast times for the given generation, geometry and level id. */

int CacheImplementation::_getContentTimeListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentTimeListByGenerationGeometryAndLevelId(sessionId,generationId,geometryId,levelId,contentTimeList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentTimeList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getForecastTimeListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,contentTimeList);
    }
    else
    {
      AutoReadLock readLock(&mSearchModificationLock);
      T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
      if (generationInfo == nullptr)
        return Result::UNKNOWN_GENERATION_ID;

      ssp->mContentInfoList[1].getForecastTimeListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,contentTimeList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: lists distinct forecast times for the given producer. */

int CacheImplementation::_getContentTimeListByProducerId(T::SessionId sessionId,T::ProducerId producerId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentTimeListByProducerId(sessionId,producerId,contentTimeList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentTimeList.clear();

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mContentInfoList[1].getForecastTimeListByProducerId(producerId,contentTimeList);
    }
    else
    {
      ssp->mContentInfoList[1].getForecastTimeListByProducerId(producerId,contentTimeList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the number of cached content records. */

int CacheImplementation::_getContentCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getContentCount(sessionId,count);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mContentInfoList.getLength();
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      count = ssp->mContentInfoList[0].getLength();
    }
    else
    {
      count = ssp->mContentInfoList[0].getLength();
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the content summaries of the generation geometries of the active search
           structure. They are built when the search structure is updated, and stay the same (also during
           a reload) until the next update; without the content swap they are built again after contents
           have been marked deleted in the active structure. */

int CacheImplementation::_getGeometrySummaries(T::SessionId sessionId,T::GeometrySummaryMap_sptr& summaries)
{
  FUNCTION_TRACE
  try
  {
    summaries.reset();

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (mContentSwapEnabled)
      summaries = ssp->mGeometrySummaries;
    else
      summaries = currentGeometrySummaries(ssp);

    if (!summaries)
      return Result::DATA_NOT_FOUND;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns a hash representing the cached content state of the given producer. */

int CacheImplementation::_getHashByProducerId(T::SessionId sessionId,T::ProducerId producerId,UInt64 & hash)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getHashByProducerId(sessionId,producerId,hash);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      std::size_t generationHash = mGenerationInfoList.getHashByProducerId(producerId);
      std::size_t geometryHash = mGeometryInfoList.getHashByProducerId(producerId);
      std::size_t fileHash = mFileInfoList.getHashByProducerId(producerId);
      std::size_t contentHash = mContentInfoList.getHashByProducerId(producerId);

      std::size_t h = 0;
      Fmi::hash_merge(h,generationHash);
      Fmi::hash_merge(h,geometryHash);
      Fmi::hash_merge(h,fileHash);
      Fmi::hash_merge(h,contentHash);

      hash = h;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ModificationLock *mlock = &mSearchModificationLock;
    if (mContentSwapEnabled)
      mlock = nullptr;

    AutoReadLock readLock(mlock);

    std::size_t generationHash = ssp->mGenerationInfoList.getHashByProducerId(producerId);
    std::size_t geometryHash = ssp->mGeometryInfoList.getHashByProducerId(producerId);
    std::size_t fileHash = ssp->mFileInfoList.getHashByProducerId(producerId);
    std::size_t contentHash = ssp->mContentInfoList[0].getHashByProducerId(producerId);

    std::size_t h = 0;
    Fmi::hash_merge(h,generationHash);
    Fmi::hash_merge(h,geometryHash);
    Fmi::hash_merge(h,fileHash);
    Fmi::hash_merge(h,contentHash);

    hash = h;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: returns the list of distinct level types found in the cache. */

int CacheImplementation::_getLevelInfoList(T::SessionId sessionId,T::LevelInfoList& levelInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (mUpdateInProgress &&  !mRequestForwardEnabled)
      return Result::OK;

    if (mUpdateInProgress)
      return mContentStorage->getLevelInfoList(sessionId,levelInfoList);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    levelInfoList.clear();

    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mContentInfoList.getLevelInfoList(levelInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!mContentSwapEnabled)
    {
      AutoReadLock readLock(&mSearchModificationLock);
      ssp->mContentInfoList[0].getLevelInfoList(levelInfoList);
    }
    else
    {
      ssp->mContentInfoList[0].getLevelInfoList(levelInfoList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Cache override: refreshes the set of cached file ids from the upstream storage. */

int CacheImplementation::_updateCachedFiles(T::SessionId sessionId,std::set<T::FileId>& fileIdList)
{
  FUNCTION_TRACE
  try
  {
    if (mContentSwapEnabled &&  sessionId == mDataServerSessionId)
    {
      AutoWriteLock lock(&mModificationLock);

      // Question: Is is faster to just replace the whole set:
      //
      //   mCachedFiles = fileIdList;

      for (auto it = mCachedFiles.begin(); it != mCachedFiles.end(); )
      {
        if (fileIdList.find(*it) == fileIdList.end())
          it = mCachedFiles.erase(it);
        else
          ++it;
      }

      for (unsigned long it : fileIdList)
      {
        mCachedFiles.insert(it);
      }
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads the producer list from the master source into the cache. */

void CacheImplementation::readProducerList()
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::readProducerList();Start");

    if (mContentStorage == nullptr)
      return;

    if (mShutdownRequested)
      return;

    mProducerInfoList.clear();

    int result = mContentStorage->getProducerInfoList(mSessionId,mProducerInfoList);
    if (result != 0)
    {
      Fmi::Exception exception(BCP,"Cannot read the producer list from the content storage!");
      exception.addParameter("ServiceResult",getResultString(result));
      throw exception;
    }
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::readProducerList();End");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Loads the generation list from the master source into the cache. */

void CacheImplementation::readGenerationList()
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::readGenerationList();Start");

    if (mContentStorage == nullptr)
      return;

    if (mShutdownRequested)
      return;

    mGenerationInfoList.clear();

    int result = mContentStorage->getGenerationInfoList(mSessionId,mGenerationInfoList);
    if (result != 0)
    {
      Fmi::Exception exception(BCP,"Cannot read the generation list from the content storage!");
      exception.addParameter("ServiceResult",getResultString(result));
      throw exception;
    }

    mGenerationInfoList.setComparisonMethod(T::GenerationInfo::ComparisonMethod::generationId);
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::readGenerationList();End");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Loads the geometry list from the master source into the cache. */

void CacheImplementation::readGeometryList()
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::readGeometryList();Start");

    if (mContentStorage == nullptr)
      return;

    if (mShutdownRequested)
      return;

    mGeometryInfoList.clear();

    int result = mContentStorage->getGeometryInfoList(mSessionId,mGeometryInfoList);
    if (result != 0)
    {
      Fmi::Exception exception(BCP,"Cannot read the geometry list from the content storage!");
      exception.addParameter("ServiceResult",getResultString(result));
      throw exception;
    }

    mGeometryInfoList.setComparisonMethod(T::GeometryInfo::ComparisonMethod::generationId);
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::readGeometryList();End");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Loads the file list from the master source into the cache. */

void CacheImplementation::readFileList()
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::readFileList();Start");

    if (mContentStorage == nullptr)
      return;

    if (mShutdownRequested)
      return;

    mFileInfoList.clear();
    mFileInfoList.setComparisonMethod(T::FileInfo::ComparisonMethod::none);


    T::FileId startFileId = 0;
    uint len = 50000;
    while (len > 0)
    {
      if (mShutdownRequested)
        return;

      // Lets the Reactor interrupt a long initial load when the server shuts down during init
      boost::this_thread::interruption_point();

      T::FileInfoList fileInfoList;

      int result = mContentStorage->getFileInfoList(mSessionId,startFileId,50000,fileInfoList);
      if (result != 0)
      {
        Fmi::Exception exception(BCP,"Cannot read the file list from the content storage!");
        exception.addParameter("ServiceResult",getResultString(result));
        throw exception;
      }

      len = fileInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        if (mShutdownRequested)
          return;

        T::FileInfo *fileInfo = fileInfoList.getFileInfoByIndex(t);
        if (fileInfo != nullptr)
        {
          if (fileInfo->mFileId >= startFileId)
            startFileId = fileInfo->mFileId + 1;

          mFileInfoList.addFileInfo(fileInfo->duplicate());
        }
      }
    }
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::readFileList();End");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Loads the content list from the master source into the cache. */

void CacheImplementation::readContentList()
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::readContentList();Start");
    if (mContentStorage == nullptr)
      return;

    if (mShutdownRequested)
      return;

    mContentInfoList.clear();

    T::FileId startFileId = 0;
    T::MessageIndex startMessageIndex = 0;
    uint len = 50000;
    while (len > 0)
    {
      if (mShutdownRequested)
        return;

      // Lets the Reactor interrupt a long initial load when the server shuts down during init
      boost::this_thread::interruption_point();

      T::ContentInfoList contentInfoList;

      int result = mContentStorage->getContentList(mSessionId,startFileId,startMessageIndex,50000,contentInfoList);

      if (result != 0)
      {
        Fmi::Exception exception(BCP,"Cannot read the content list from the content storage!");
        exception.addParameter("ServiceResult",getResultString(result));
        throw exception;
      }

      len = contentInfoList.getLength();

      for (uint t=0; t<len; t++)
      {
        if (mShutdownRequested)
          return;

        T::ContentInfo *contentInfo = contentInfoList.getContentInfoByIndex(t);
        if (contentInfo != nullptr)
        {
          startFileId = contentInfo->mFileId;
          startMessageIndex = contentInfo->mMessageIndex + 1;

          T::ContentInfo *newContentInfo = contentInfo->duplicate();
          if (mContentInfoList.addContentInfo(newContentInfo) != newContentInfo)
            delete newContentInfo;
        }
      }
    }
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::readContentList();End");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Handles a CLEAR event by emptying all cached lists. */

void CacheImplementation::event_clear(T::EventInfo& /*eventInfo*/)
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::event_clear();Start");

    AutoWriteLock lock(&mModificationLock);

    {
      AutoWriteLock cacheLock(&mContentTimeCache_modificationLock);
      mContentTimeCache.clear();
    }

    mEventInfoList.clear();
    mFileInfoList.clear();
    mProducerInfoList.clear();
    mGenerationInfoList.clear();
    mGeometryInfoList.clear();
    mContentInfoList.clear();

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoWriteLock writeLock(&mSearchModificationLock);

        for (int t=CONTENT_LIST_COUNT-1; t>= 0; t--)
          ssp->mContentInfoList[t].clear();

        ssp->mFileInfoListByName.clear();
        ssp->mFileInfoList.clear();
        ssp->mGenerationInfoList.clear();
        ssp->mGeometryInfoList.clear();
        ssp->mProducerInfoList.clear();
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a CONTENT_SERVER_RELOAD event by triggering a full reload. */

void CacheImplementation::event_contentServerReload(T::EventInfo& /*eventInfo*/)
{
  FUNCTION_TRACE
  try
  {
  }
  catch (...)
  {
    mUpdateInProgress = false;
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles the start of an upstream update loop. */

void CacheImplementation::event_updateLoopStart(T::EventInfo& /*eventInfo*/)
{
  FUNCTION_TRACE
  try
  {
    mContentSourceHash = mFileInfoList.getHash()
        + mProducerInfoList.getHash()
        + mGenerationInfoList.getHash()
        + mGeometryInfoList.getHash()
        + mContentInfoList.getHash();

    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::event_updateLoopStart();Hash %zu",mContentSourceHash);
  }
  catch (...)
  {
    mUpdateInProgress = false;
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles the end of an upstream update loop and may trigger a search-structure swap. */

void CacheImplementation::event_updateLoopEnd(T::EventInfo& /*eventInfo*/)
{
  FUNCTION_TRACE
  try
  {
    std::size_t hash = mFileInfoList.getHash()
        + mProducerInfoList.getHash()
        + mGenerationInfoList.getHash()
        + mGeometryInfoList.getHash()
        + mContentInfoList.getHash();

    if (hash != mContentSourceHash)
    {
      PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::event_updateLoopEnd();### Hash changed %zu ###",hash);
      mContentUpdateRequired = true;
    }
    else
    {
      PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::event_updateLoopEnd();Hash not changed %zu",hash);
    }

    mContentSourceHash = hash;
  }
  catch (...)
  {
    mUpdateInProgress = false;
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a PRODUCER_ADDED event by inserting the new producer into the cache. */

void CacheImplementation::event_producerAdded(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *info = mProducerInfoList.getProducerInfoById(eventInfo.mId1);
    if (info != nullptr)
      return; // Already in the cache

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        T::ProducerInfo *info = ssp->mProducerInfoList.getProducerInfoById(eventInfo.mId1);
        if (info != nullptr)
          return; // Already in the cache
      }
    }

    T::ProducerInfo producerInfo;
    if (mContentStorage->getProducerInfoById(mSessionId,eventInfo.mId1,producerInfo) == Result::OK)
    {
      mProducerInfoList.addProducerInfo(producerInfo.duplicate());
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a PRODUCER_DELETED event by marking the producer as deleted in the cache. */

void CacheImplementation::event_producerDeleted(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    mContentDeleteCounter += mContentInfoList.markDeletedByProducerId(eventInfo.mId1);
    mFileDeleteCounter += mFileInfoList.markDeletedByProducerId(eventInfo.mId1);
    mGeometryDeleteCounter += mGeometryInfoList.markDeletedByProducerId(eventInfo.mId1);
    mGenerationDeleteCounter += mGenerationInfoList.markDeletedByProducerId(eventInfo.mId1);
    mProducerDeleteCounter += mProducerInfoList.markDeletedById(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByProducerId(eventInfo.mId1));
        mFileDeleteCounter += ssp->mFileInfoList.markDeletedByProducerId(eventInfo.mId1);
        mGeometryDeleteCounter += ssp->mGeometryInfoList.markDeletedByProducerId(eventInfo.mId1);
        mGenerationDeleteCounter += ssp->mGenerationInfoList.markDeletedByProducerId(eventInfo.mId1);
        mProducerDeleteCounter += ssp->mProducerInfoList.markDeletedById(eventInfo.mId1);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a PRODUCER_UPDATED event by refreshing the cached producer record. */

void CacheImplementation::event_producerUpdated(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    T::ProducerInfo producerInfo;
    if (mContentStorage->getProducerInfoById(mSessionId,eventInfo.mId1,producerInfo) != Result::OK)
      return;

    {
      AutoWriteLock lock(&mModificationLock);
      T::ProducerInfo *info = mProducerInfoList.getProducerInfoById(eventInfo.mId1);
      if (info)
      {
        *info = producerInfo;
        return;
      }
    }

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        T::ProducerInfo *info = ssp->mProducerInfoList.getProducerInfoById(eventInfo.mId1);
        if (info)
        {
          *info = producerInfo;
          return;
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles bulk deletion of producers belonging to a source id. */

void CacheImplementation::event_producerListDeletedBySourceId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    mContentDeleteCounter += mContentInfoList.markDeletedBySourceId(eventInfo.mId1);
    mFileDeleteCounter += mFileInfoList.markDeletedBySourceId(eventInfo.mId1);
    mGeometryDeleteCounter += mGeometryInfoList.markDeletedBySourceId(eventInfo.mId1);
    mGenerationDeleteCounter += mGenerationInfoList.markDeletedBySourceId(eventInfo.mId1);
    mProducerDeleteCounter += mProducerInfoList.markDeletedBySourceId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedBySourceId(eventInfo.mId1));
        mFileDeleteCounter += ssp->mFileInfoList.markDeletedBySourceId(eventInfo.mId1);
        mGeometryDeleteCounter += ssp->mGeometryInfoList.markDeletedBySourceId(eventInfo.mId1);
        mGenerationDeleteCounter += ssp->mGenerationInfoList.markDeletedBySourceId(eventInfo.mId1);
        mProducerDeleteCounter += ssp->mProducerInfoList.markDeletedBySourceId(eventInfo.mId1);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a GENERATION_ADDED event by inserting the new generation into the cache. */

void CacheImplementation::event_generationAdded(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoById(eventInfo.mId1);
    if (info != nullptr)
      return; // Already in the cache

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        T::GenerationInfo *info = ssp->mGenerationInfoList.getGenerationInfoById(eventInfo.mId1);
        if (info != nullptr)
          return; // Already in the cache
      }
    }

    T::GenerationInfo generationInfo;
    int result = mContentStorage->getGenerationInfoById(mSessionId,eventInfo.mId1,generationInfo);
    if (result != Result::OK)
    {
      // Later update and status events for the generation will add it to the cache
      reportMissingGeneration("GENERATION_ADDED",eventInfo.mId1,result);
      return;
    }

    mGenerationInfoList.addGenerationInfo(generationInfo.duplicate());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a GENERATION_DELETED event by marking the generation as deleted in the cache. */

void CacheImplementation::event_generationDeleted(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    {
      AutoWriteLock cacheLock(&mContentTimeCache_modificationLock);
      if (mContentTimeCache.find(eventInfo.mId1) != mContentTimeCache.end())
        mContentTimeCache.erase(eventInfo.mId1);
    }

    mContentDeleteCounter += mContentInfoList.markDeletedByGenerationId(eventInfo.mId1);
    mFileDeleteCounter += mFileInfoList.markDeletedByGenerationId(eventInfo.mId1);
    mGeometryDeleteCounter += mGeometryInfoList.markDeletedByGenerationId(eventInfo.mId1);
    mGenerationDeleteCounter += mGenerationInfoList.deleteGenerationInfoById(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByGenerationId(eventInfo.mId1));
        mFileDeleteCounter += ssp->mFileInfoList.markDeletedByGenerationId(eventInfo.mId1);
        mGeometryDeleteCounter += ssp->mGeometryInfoList.markDeletedByGenerationId(eventInfo.mId1);
        mGenerationDeleteCounter += ssp->mGenerationInfoList.markDeletedById(eventInfo.mId1);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a GENERATION_UPDATED event by refreshing the cached generation record. */

void CacheImplementation::event_generationUpdated(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    T::GenerationInfo generationInfo;
    int result = mContentStorage->getGenerationInfoById(mSessionId,eventInfo.mId1,generationInfo);
    if (result != Result::OK)
    {
      reportMissingGeneration("GENERATION_UPDATED",eventInfo.mId1,result);
      return;
    }

    {
      AutoWriteLock lock(&mModificationLock);
      T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoById(eventInfo.mId1);
      if (info)
        *info = generationInfo;
      else
      {
        // The GENERATION_ADDED event failed to read the generation, repair the cache now
        mGenerationInfoList.addGenerationInfo(generationInfo.duplicate());
      }
    }

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        T::GenerationInfo *info = ssp->mGenerationInfoList.getGenerationInfoById(eventInfo.mId1);
        if (info)
          *info = generationInfo;
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a GENERATION_STATUS_CHANGED event by updating the cached status. */

void CacheImplementation::event_generationStatusChanged(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    {
      AutoWriteLock lock(&mModificationLock);
      T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoById(eventInfo.mId1);
      if (info != nullptr)
        info->mStatus = eventInfo.mId2;
      else
      {
        // The GENERATION_ADDED event failed to read the generation, repair the cache now.
        // A generation normally becomes ready only after it has been added, so this
        // event is usually the first chance to recover.

        T::GenerationInfo generationInfo;
        int result = mContentStorage->getGenerationInfoById(mSessionId,eventInfo.mId1,generationInfo);
        if (result == Result::OK)
        {
          generationInfo.mStatus = eventInfo.mId2;
          mGenerationInfoList.addGenerationInfo(generationInfo.duplicate());
        }
        else
          reportMissingGeneration("GENERATION_STATUS_CHANGED",eventInfo.mId1,result);
      }
    }

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        T::GenerationInfo *ginfo = ssp->mGenerationInfoList.getGenerationInfoById(eventInfo.mId1);
        if (ginfo != nullptr)
        {
          ginfo->mStatus = eventInfo.mId2;
          ssp->mContentInfoList[1].getForecastTimeRangeByGenerationId(ginfo->mProducerId,ginfo->mGenerationId,ginfo->mContentStartTime,ginfo->mContentEndTime,ginfo->mContentHash);
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles bulk deletion of generations belonging to a producer id. */

void CacheImplementation::event_generationListDeletedByProducerId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    mContentDeleteCounter += mContentInfoList.deleteContentInfoByProducerId(eventInfo.mId1);
    mFileDeleteCounter += mFileInfoList.deleteFileInfoByProducerId(eventInfo.mId1);
    mGeometryDeleteCounter += mGeometryInfoList.deleteGeometryInfoListByProducerId(eventInfo.mId1);
    mGenerationDeleteCounter += mGenerationInfoList.deleteGenerationInfoListByProducerId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByProducerId(eventInfo.mId1));
        mFileDeleteCounter += ssp->mFileInfoList.markDeletedByProducerId(eventInfo.mId1);
        mGeometryDeleteCounter += ssp->mGeometryInfoList.markDeletedByProducerId(eventInfo.mId1);
        mGenerationDeleteCounter += ssp->mGenerationInfoList.markDeletedByProducerId(eventInfo.mId1);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles bulk deletion of generations belonging to a source id. */

void CacheImplementation::event_generationListDeletedBySourceId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    mContentDeleteCounter += mContentInfoList.markDeletedBySourceId(eventInfo.mId1);
    mFileDeleteCounter += mFileInfoList.markDeletedBySourceId(eventInfo.mId1);
    mGeometryDeleteCounter += mGeometryInfoList.markDeletedBySourceId(eventInfo.mId1);
    mGenerationDeleteCounter += mGenerationInfoList.markDeletedBySourceId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedBySourceId(eventInfo.mId1));
        mFileDeleteCounter += ssp->mFileInfoList.markDeletedBySourceId(eventInfo.mId1);
        mGeometryDeleteCounter += ssp->mGeometryInfoList.markDeletedBySourceId(eventInfo.mId1);
        mGenerationDeleteCounter += ssp->mGenerationInfoList.markDeletedBySourceId(eventInfo.mId1);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a GEOMETRY_ADDED event by inserting the new geometry into the cache. */

void CacheImplementation::event_geometryAdded(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(eventInfo.mId1,eventInfo.mId2,eventInfo.mId3);
    if (info != nullptr)
      return; // Already in the cache

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        T::GeometryInfo *info = ssp->mGeometryInfoList.getGeometryInfoById(eventInfo.mId1,eventInfo.mId2,eventInfo.mId3);
        if (info != nullptr)
          return; // Already in the cache
      }
    }

    T::GeometryInfo geometryInfo;
    if (mContentStorage->getGeometryInfoById(mSessionId,eventInfo.mId1,eventInfo.mId2,eventInfo.mId3,geometryInfo) == Result::OK)
    {
      mGeometryInfoList.addGeometryInfo(geometryInfo.duplicate());
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Handles a GEOMETRY_DELETED event by marking the geometry as deleted in the cache. */

void CacheImplementation::event_geometryDeleted(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    mContentDeleteCounter += mContentInfoList.markDeletedByGenerationAndGeometryId(eventInfo.mId1,eventInfo.mId2);
    // mFileDeleteCounter += mFileInfoList.markDeletedByGenerationAndGeometryId(eventInfo.mId1,eventInfo.mId2);
    mGeometryDeleteCounter += mGeometryInfoList.deleteGeometryInfoById(eventInfo.mId1,eventInfo.mId2,eventInfo.mId3);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByGenerationAndGeometryId(eventInfo.mId1,eventInfo.mId2));
        //mFileDeleteCounter += ssp->mFileInfoList.markDeletedByGenerationAndGeometryId(eventInfo.mId1,eventInfo.mId2);
        mGeometryDeleteCounter += ssp->mGeometryInfoList.markDeletedById(eventInfo.mId1,eventInfo.mId2,eventInfo.mId3);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Handles a GEOMETRY_STATUS_CHANGED event by updating the cached geometry status. */

void CacheImplementation::event_geometryStatusChanged(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    {
      AutoWriteLock lock(&mModificationLock);
      T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(eventInfo.mId1,eventInfo.mId2,eventInfo.mId3);
      if (info)
      {
        info->mStatus = eventInfo.mFlags;
        return;
      }
    }

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        T::GeometryInfo *info = ssp->mGeometryInfoList.getGeometryInfoById(eventInfo.mId1,eventInfo.mId2,eventInfo.mId3);
        if (info != nullptr)
          info->mStatus = eventInfo.mFlags;
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Handles a GEOMETRY_UPDATED event by refreshing the cached geometry record. */

void CacheImplementation::event_geometryUpdated(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    T::GeometryInfo geometryInfo;
    if (mContentStorage->getGeometryInfoById(mSessionId,eventInfo.mId1,eventInfo.mId2,eventInfo.mId3,geometryInfo) != Result::OK)
      return;

    {
      AutoWriteLock lock(&mModificationLock);
      T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(eventInfo.mId1,eventInfo.mId2,eventInfo.mId3);
      if (info)
      {
        *info = geometryInfo;
        return;
      }
    }

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        T::GeometryInfo *info = ssp->mGeometryInfoList.getGeometryInfoById(eventInfo.mId1,eventInfo.mId2,eventInfo.mId3);
        if (info)
          *info = geometryInfo;
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Handles bulk deletion of geometries belonging to a producer id. */

void CacheImplementation::event_geometryListDeletedByProducerId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    //mContentDeleteCounter += mContentInfoList.deleteContentInfoByProducerId(eventInfo.mId1);
    //mFileDeleteCounter += mFileInfoList.deleteFileInfoByProducerId(eventInfo.mId1);
    mGeometryDeleteCounter += mGeometryInfoList.deleteGeometryInfoListByProducerId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        //mContentDeleteCounter += ssp->mContentInfoList[0].markDeletedByProducerId(eventInfo.mId1);
        //mFileDeleteCounter += ssp->mFileInfoList.markDeletedByProducerId(eventInfo.mId1);
        mGeometryDeleteCounter += ssp->mGeometryInfoList.markDeletedByProducerId(eventInfo.mId1);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles bulk deletion of geometries belonging to a generation id. */

void CacheImplementation::event_geometryListDeletedByGenerationId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    //mContentDeleteCounter += mContentInfoList.deleteContentInfoByProducerId(eventInfo.mId1);
    //mFileDeleteCounter += mFileInfoList.deleteFileInfoByProducerId(eventInfo.mId1);
    mGeometryDeleteCounter += mGeometryInfoList.deleteGeometryInfoListByGenerationId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        //mContentDeleteCounter += ssp->mContentInfoList[0].markDeletedByProducerId(eventInfo.mId1);
        //mFileDeleteCounter += ssp->mFileInfoList.markDeletedByProducerId(eventInfo.mId1);
        mGeometryDeleteCounter += ssp->mGeometryInfoList.markDeletedByGenerationId(eventInfo.mId1);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Handles bulk deletion of geometries belonging to a source id. */

void CacheImplementation::event_geometryListDeletedBySourceId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    //mContentDeleteCounter += mContentInfoList.deleteContentInfoByProducerId(eventInfo.mId1);
    //mFileDeleteCounter += mFileInfoList.deleteFileInfoByProducerId(eventInfo.mId1);
    mGeometryDeleteCounter += mGeometryInfoList.deleteGeometryInfoListBySourceId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        //mContentDeleteCounter += ssp->mContentInfoList[0].markDeletedByProducerId(eventInfo.mId1);
        //mFileDeleteCounter += ssp->mFileInfoList.markDeletedByProducerId(eventInfo.mId1);
        mGeometryDeleteCounter += ssp->mGeometryInfoList.markDeletedBySourceId(eventInfo.mId1);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Adds a content record to the primary content list. If the list has a record of the
    same message that is marked deleted (old content of a file that was registered again), the
    record is reused for the new content. Previously the new content was dropped, so a file that
    was rewritten in place lost its messages from the cache. Takes the ownership of contentInfo.
*/

namespace
{
void addOrReplaceContent(T::ContentInfoList& list,T::ContentInfo *contentInfo,uint& deleteCounter)
{
  T::ContentInfo *existing = list.addContentInfo(contentInfo);
  if (existing == contentInfo)
    return;

  if (existing != nullptr  &&  (existing->mFlags & T::ContentInfo::Flags::DeletedContent) != 0)
  {
    *existing = *contentInfo;
    existing->mFlags &= ~T::ContentInfo::Flags::DeletedContent;
    if (deleteCounter > 0)
      deleteCounter--;
  }
  delete contentInfo;
}
}  // namespace





/*! \brief Add the content into the content list, and its forecast time into the cached forecast times of its generation. */

void CacheImplementation::addCachedContent(T::ContentInfo *contentInfo)
{
  try
  {
    AutoWriteLock cacheLock(&mContentTimeCache_modificationLock);
    auto it = mContentTimeCache.find(contentInfo->mGenerationId);
    if (it != mContentTimeCache.end())
    {
      //if (it->second.find(contentInfo->mForecastTime) == it->second.end())
        it->second.insert(contentInfo->getForecastTime());
    }

    addOrReplaceContent(mContentInfoList,contentInfo,mContentDeleteCounter);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns true if the content swap is not in use and the search structure already has the file
           (the files and contents are moved there from the primary lists). */

bool CacheImplementation::isFileInSearchStructure(T::FileId fileId)
{
  try
  {
    if (mContentSwapEnabled)
      return false;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return false;

    AutoReadLock readLock(&mSearchModificationLock);
    return ssp->mFileInfoList.getFileInfoById(fileId) != nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns true if the content swap is not in use and the search structure already has the content. */

bool CacheImplementation::isContentInSearchStructure(T::FileId fileId,T::MessageIndex messageIndex)
{
  try
  {
    if (mContentSwapEnabled)
      return false;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return false;

    AutoReadLock readLock(&mSearchModificationLock);
    return ssp->mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(fileId,messageIndex) != nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Add the file (first line) and the contents (other lines) of the FILE_ADDED event data that are not yet in the lists. */

void CacheImplementation::addEventFileAndContents(const std::string& eventData)
{
  try
  {
    std::string bufStr(eventData);
    char *s = bufStr.data();

    while (s != nullptr)
    {
      char *p = strstr(s,"\n");
      if (p == nullptr)
        break;

      *p = '\0';
      if (s == bufStr.data())
      {
        auto *fileInfo = new T::FileInfo();
        fileInfo->setCsv(s);

        if (mFileInfoList.getFileInfoById(fileInfo->mFileId) == nullptr  &&  !isFileInSearchStructure(fileInfo->mFileId))
        {
          mFileInfoList.addFileInfo(fileInfo);
        }
        else
        {
          delete fileInfo;
        }
      }
      else
      {
        auto *contentInfo = new T::ContentInfo();
        contentInfo->setCsv(s);
        if (mContentInfoList.getContentInfoByFileIdAndMessageIndex(contentInfo->mFileId,contentInfo->mMessageIndex) == nullptr  &&
            !isContentInSearchStructure(contentInfo->mFileId,contentInfo->mMessageIndex))
        {
          addCachedContent(contentInfo);
        }
        else
        {
          delete contentInfo;
        }
      }
      s = p + 1;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Add the file of the FILE_ADDED event and its contents (if the event says it has some) from the content storage. */

void CacheImplementation::addStoredFileAndContents(T::EventInfo& eventInfo)
{
  try
  {
    T::FileInfo fileInfo;
    if (mContentStorage->getFileInfoById(mSessionId,eventInfo.mId1,fileInfo) != Result::OK)
      return;

    // As in the event data path, a file that is already in the list is not added twice
    if (mFileInfoList.getFileInfoById(fileInfo.mFileId) == nullptr  &&  !isFileInSearchStructure(fileInfo.mFileId))
      mFileInfoList.addFileInfo(fileInfo.duplicate());

    if (eventInfo.mId3 == 0)
      return;

    T::ContentInfoList contentInfoList;
    if (mContentStorage->getContentListByFileId(mSessionId,fileInfo.mFileId,contentInfoList) != Result::OK)
      return;

    uint len = contentInfoList.getLength();
    for (uint c=0; c<len; c++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(c);

      // The lookup does not return deleted contents. A content marked deleted (old content of a file that was
      // registered again) is replaced by the new content in addOrReplaceContent.
      if (info != nullptr  &&  mContentInfoList.getContentInfoByFileIdAndMessageIndex(info->mFileId,info->mMessageIndex) == nullptr  &&
          !isContentInSearchStructure(info->mFileId,info->mMessageIndex))
        addCachedContent(info->duplicate());
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a FILE_ADDED event by inserting the new file (and its content) into the cache. */

void CacheImplementation::event_fileAdded(T::EventInfo& eventInfo)
{
  //FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    uint len = eventInfo.mEventData.length();

    if (len > 0)
      addEventFileAndContents(eventInfo.mEventData);
    else
      addStoredFileAndContents(eventInfo);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a FILE_DELETED event by marking the file and its content as deleted. */

void CacheImplementation::event_fileDeleted(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    mContentDeleteCounter += mContentInfoList.markDeletedByFileId(eventInfo.mId1);
    mFileDeleteCounter += mFileInfoList.markDeletedById(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mFileDeleteCounter += ssp->mFileInfoList.markDeletedById(eventInfo.mId1);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByFileId(eventInfo.mId1));
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a FILE_UPDATED event by refreshing the cached file record. */

void CacheImplementation::event_fileUpdated(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    T::FileInfo fileInfo;
    if (mContentStorage->getFileInfoById(mSessionId,eventInfo.mId1,fileInfo) == Result::OK)
    {
      T::FileInfo *info = mFileInfoList.getFileInfoById(eventInfo.mId1);
      if (info != nullptr)
      {
        mContentDeleteCounter += mContentInfoList.markDeletedByFileId(info->mFileId);
        *info = fileInfo;
      }
      else
      {
        if (!mContentSwapEnabled)
        {
          // The file and its old contents can already be in the search structure, where they are replaced
          // by the new ones in the next update

          auto ssp = activeSearchStructure();
          if (ssp)
          {
            AutoReadLock readLock(&mSearchModificationLock);
            mFileDeleteCounter += ssp->mFileInfoList.markDeletedById(eventInfo.mId1);
            mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByFileId(eventInfo.mId1));
          }
        }

        T::FileInfo *fInfo = fileInfo.duplicate();
        mFileInfoList.addFileInfo(fInfo);
      }

      T::ContentInfoList contentInfoList;
      if (mContentStorage->getContentListByFileId(mSessionId,fileInfo.mFileId,contentInfoList) == Result::OK)
      {
        uint len = contentInfoList.getLength();
        for (uint c=0; c<len; c++)
        {
          T::ContentInfo *info = contentInfoList.getContentInfoByIndex(c);

          // The old contents of the file were marked deleted above. The lookup does not return deleted contents,
          // and addOrReplaceContent replaces a deleted content by the new content.
          if (info != nullptr  &&  mContentInfoList.getContentInfoByFileIdAndMessageIndex(info->mFileId,info->mMessageIndex) == nullptr)
            addOrReplaceContent(mContentInfoList,info->duplicate(),mContentDeleteCounter);
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles bulk deletion of files belonging to a producer id. */

void CacheImplementation::event_fileListDeletedByProducerId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    mContentDeleteCounter += mContentInfoList.markDeletedByProducerId(eventInfo.mId1);
    mFileDeleteCounter += mFileInfoList.markDeletedByProducerId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByProducerId(eventInfo.mId1));
        mFileDeleteCounter += ssp->mFileInfoList.markDeletedByProducerId(eventInfo.mId1);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles bulk deletion of files belonging to a generation id. */

void CacheImplementation::event_fileListDeletedByGenerationId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    mContentDeleteCounter += mContentInfoList.markDeletedByGenerationId(eventInfo.mId1);
    mFileDeleteCounter += mFileInfoList.markDeletedByGenerationId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByGenerationId(eventInfo.mId1));
        mFileDeleteCounter += ssp->mFileInfoList.markDeletedByGenerationId(eventInfo.mId1);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Handles bulk deletion of files belonging to a source id. */

void CacheImplementation::event_fileListDeletedBySourceId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    mContentDeleteCounter += mContentInfoList.markDeletedBySourceId(eventInfo.mId1);
    mFileDeleteCounter += mFileInfoList.markDeletedBySourceId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedBySourceId(eventInfo.mId1));
        mFileDeleteCounter += ssp->mFileInfoList.markDeletedBySourceId(eventInfo.mId1);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles bulk deletion of content records belonging to a file id. */

void CacheImplementation::event_contentListDeletedByFileId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    mContentDeleteCounter += mContentInfoList.markDeletedByFileId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByFileId(eventInfo.mId1));
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles bulk deletion of content records belonging to a producer id. */

void CacheImplementation::event_contentListDeletedByProducerId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    mContentDeleteCounter += mContentInfoList.markDeletedByProducerId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByProducerId(eventInfo.mId1));
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles bulk deletion of content records belonging to a source id. */

void CacheImplementation::event_contentListDeletedBySourceId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    mContentDeleteCounter += mContentInfoList.markDeletedBySourceId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedBySourceId(eventInfo.mId1));
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles bulk deletion of content records belonging to a generation id. */

void CacheImplementation::event_contentListDeletedByGenerationId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    mContentDeleteCounter += mContentInfoList.markDeletedByGenerationId(eventInfo.mId1);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByGenerationId(eventInfo.mId1));
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a CONTENT_ADDED event by inserting the new content record into the cache. */

void CacheImplementation::event_contentAdded(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    {
      AutoReadLock lock(&mModificationLock);
      T::ContentInfo *oInfo = mContentInfoList.getContentInfoByFileIdAndMessageIndex(eventInfo.mId1,eventInfo.mId2);
      if (oInfo != nullptr  &&  (oInfo->mFlags & T::ContentInfo::Flags::DeletedContent) == 0)
      {
        return;  // The content info is already in the cache.
      }

      if (!mContentSwapEnabled)
      {
        auto ssp = activeSearchStructure();
        if (ssp)
        {
          AutoReadLock readLock(&mSearchModificationLock);
          T::ContentInfo *cInfo = ssp->mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(eventInfo.mId1,eventInfo.mId2);
          if (cInfo != nullptr)
            return;  // The content info is already in the cache.
        }
      }
    }

    T::ContentInfo contentInfo;
    if (eventInfo.mEventData > " ")
      contentInfo.setCsv(eventInfo.mEventData);
    else
    {
      if (mContentStorage->getContentInfo(mSessionId,eventInfo.mId1,eventInfo.mId2,contentInfo) != Result::OK)
        return;
    }

    if (mContentInfoList.getContentInfoByFileIdAndMessageIndex(contentInfo.mFileId,contentInfo.mMessageIndex) == nullptr)
    {
      AutoWriteLock cacheLock(&mContentTimeCache_modificationLock);
      auto it = mContentTimeCache.find(contentInfo.mGenerationId);
      if (it != mContentTimeCache.end())
      {
        //if (it->second.find(contentInfo.mForecastTime) == it->second.end())
          it->second.insert(contentInfo.getForecastTime());
      }

      AutoWriteLock lock(&mModificationLock);
      T::ContentInfo *cInfo = contentInfo.duplicate();
      if (mContentInfoList.addContentInfo(cInfo) == cInfo)
      {
        // Addition ok
      }
      else
      {
        // Addition failed. The content probably exists
        delete cInfo;
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a CONTENT_UPDATED event by refreshing the cached content record. */

void CacheImplementation::event_contentUpdated(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    {
      AutoWriteLock lock(&mModificationLock);

      mContentInfoList.deleteContentInfoByFileIdAndMessageIndex(eventInfo.mId1,eventInfo.mId2);

      if (!mContentSwapEnabled)
      {
        auto ssp = activeSearchStructure();
        if (ssp)
        {
          AutoReadLock readLock(&mSearchModificationLock);
          mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByFileIdAndMessageIndex(eventInfo.mId1,eventInfo.mId2));
        }
      }
    }

    event_contentAdded(eventInfo);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Handles a CONTENT_DELETED event by marking the content record as deleted. */

void CacheImplementation::event_contentDeleted(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    mContentDeleteCounter += mContentInfoList.markDeletedByFileIdAndMessageIndex(eventInfo.mId1,eventInfo.mId2);

    if (!mContentSwapEnabled)
    {
      auto ssp = activeSearchStructure();
      if (ssp)
      {
        AutoReadLock readLock(&mSearchModificationLock);
        mContentDeleteCounter += searchContentsDeleted(ssp->mContentInfoList[0].markDeletedByFileIdAndMessageIndex(eventInfo.mId1,eventInfo.mId2));
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Dispatches a single event to the matching event_* handler. */

void CacheImplementation::processEvent(T::EventInfo& eventInfo)
{
  //FUNCTION_TRACE
  try
  {
    if (mShutdownRequested)
      return;

    switch (eventInfo.mType)
    {
      case EventType::UNKNOWN:
        break;

      case EventType::CLEAR:
        event_clear(eventInfo);
        break;

      case EventType::UPDATE_LOOP_START:
        event_updateLoopStart(eventInfo);
        break;

      case EventType::UPDATE_LOOP_END:
        event_updateLoopEnd(eventInfo);
        break;

      case EventType::CONTENT_SERVER_RELOAD:
        event_contentServerReload(eventInfo);
        break;

      case EventType::PRODUCER_ADDED:
        event_producerAdded(eventInfo);
        break;

      case EventType::PRODUCER_DELETED:
        event_producerDeleted(eventInfo);
        break;

      case EventType::PRODUCER_UPDATED:
        event_producerUpdated(eventInfo);
        break;

      case EventType::PRODUCER_LIST_DELETED_BY_SOURCE_ID:
        event_producerListDeletedBySourceId(eventInfo);
        break;

      case EventType::GENERATION_ADDED:
        event_generationAdded(eventInfo);
        break;

      case EventType::GENERATION_DELETED:
        event_generationDeleted(eventInfo);
        break;

      case EventType::GENERATION_UPDATED:
        event_generationUpdated(eventInfo);
        break;

      case EventType::GENERATION_STATUS_CHANGED:
        event_generationStatusChanged(eventInfo);
        break;

      case EventType::GENERATION_LIST_DELETED_BY_PRODUCER_ID:
        event_generationListDeletedByProducerId(eventInfo);
        break;

      case EventType::GENERATION_LIST_DELETED_BY_SOURCE_ID:
        event_generationListDeletedBySourceId(eventInfo);
        break;

      case EventType::GEOMETRY_ADDED:
        event_geometryAdded(eventInfo);
        break;

      case EventType::GEOMETRY_DELETED:
        event_geometryDeleted(eventInfo);
        break;

      case EventType::GEOMETRY_UPDATED:
        event_geometryUpdated(eventInfo);
        break;

      case EventType::GEOMETRY_STATUS_CHANGED:
        event_geometryStatusChanged(eventInfo);
        break;

      case EventType::GEOMETRY_LIST_DELETED_BY_PRODUCER_ID:
        event_geometryListDeletedByProducerId(eventInfo);
        break;

      case EventType::GEOMETRY_LIST_DELETED_BY_GENERATION_ID:
        event_geometryListDeletedByGenerationId(eventInfo);
        break;

      case EventType::GEOMETRY_LIST_DELETED_BY_SOURCE_ID:
        event_geometryListDeletedBySourceId(eventInfo);
        break;

      case EventType::FILE_ADDED:
        event_fileAdded(eventInfo);
        break;

      case EventType::FILE_DELETED:
        event_fileDeleted(eventInfo);
        break;

      case EventType::FILE_UPDATED:
        event_fileUpdated(eventInfo);
        break;

      case EventType::FILE_LIST_DELETED_BY_PRODUCER_ID:
        event_fileListDeletedByProducerId(eventInfo);
        break;

      case EventType::FILE_LIST_DELETED_BY_GENERATION_ID:
        event_fileListDeletedByGenerationId(eventInfo);
        break;

      case EventType::FILE_LIST_DELETED_BY_SOURCE_ID:
        event_fileListDeletedBySourceId(eventInfo);
        break;

      case EventType::CONTENT_LIST_DELETED_BY_FILE_ID:
        event_contentListDeletedByFileId(eventInfo);
        break;

      case EventType::CONTENT_LIST_DELETED_BY_PRODUCER_ID:
        event_contentListDeletedByProducerId(eventInfo);
        break;

      case EventType::CONTENT_LIST_DELETED_BY_GENERATION_ID:
        event_contentListDeletedByGenerationId(eventInfo);
        break;

      case EventType::CONTENT_LIST_DELETED_BY_SOURCE_ID:
        event_contentListDeletedBySourceId(eventInfo);
        break;

      case EventType::CONTENT_ADDED:
        event_contentAdded(eventInfo);
        break;

      case EventType::CONTENT_DELETED:
        event_contentDeleted(eventInfo);
        break;

      case EventType::CONTENT_UPDATED:
        event_contentUpdated(eventInfo);
        break;
      default:
        break;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Process the events of the list (logging failures) and append them to the event list. Returns false if a shutdown was requested. */

bool CacheImplementation::processEventInfoList(T::EventInfoList& eventInfoList,uint& ecnt)
{
  try
  {
    T::EventInfo *it = eventInfoList.getFirstEvent();
    while (it != nullptr)
    {
      if (it->mType == EventType::STORAGE_CLEAR)
      {
        // A merge cleared the records of one of its sources. The records do not tell their
        // source (the storage id is not transferred over CORBA/HTTP), so everything is reloaded.

        PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::processEvents();Storage clear, reload required");
        mEventInfoList.clear();
        reloadData();
        mContentUpdateRequired = true;
        return true;
      }

      try
      {
        processEvent(*it);
        ecnt++;
      }
      catch (...)
      {
        Fmi::Exception exception(BCP,"Operation failed!",nullptr);
        exception.printError();
      }


      T::EventInfo *event = it->duplicate();
      //event->mServerTime = mContentStorageStartTime;
      mEventInfoList.addEventInfo(event);
      mLastProcessedEventId = it->mEventId;

      it = it->nextItem;

      if (mShutdownRequested)
        return false;
    }
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Remove the cached forecast times of the generations that are not in the active search structure. */

void CacheImplementation::removeUnknownGenerationTimes()
{
  try
  {
    auto ssp = activeSearchStructure();
    if (!ssp)
      return;

    AutoReadLock lock(&mContentTimeCache_modificationLock);

    for (auto it = mContentTimeCache.begin();  it != mContentTimeCache.end(); )
    {
      if (ssp->mGenerationInfoList.getGenerationInfoById(it->first) == nullptr)
      {
        if (mShutdownRequested)
          return;

        mContentTimeCache_modificationLock.writeLockWhenInsideReadLock();
        it = mContentTimeCache.erase(it);
        mContentTimeCache_modificationLock.writeUnlock();
      }
      else
      {
        ++it;
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Update the content when the update interval has changed or an update was requested, but not more often than every 30 seconds. */

void CacheImplementation::updateContentIfRequired()
{
  try
  {
    time_t t1 = time(nullptr) / mContentUpdateInterval;
    time_t t2 = mContentUpdateTime / mContentUpdateInterval;

    if ((t1 != t2 || mContentUpdateRequired)  &&  (time(nullptr)-mContentUpdateTime) > 30)
    {
      mContentUpdateRequired = false;
      mContentUpdateTime = 0;
      updateContent();
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reload the data if the content storage has restarted after the last known start (according to the last event). Returns true after a reload. */

bool CacheImplementation::reloadAfterRestart(const T::EventInfo& eventInfo)
{
  try
  {
    if (mContentStorageStartTime > 0 &&  mContentStorageStartTime < eventInfo.mServerTime)
    {
      PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::processEvents();Content server restart detected, reload required");
      mEventInfoList.clear();
      reloadData();
      mContentUpdateRequired = true;
      mContentStorageStartTime = eventInfo.mServerTime;
      return true;
    }
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns true if the start time of the content storage is still the one of the loaded data. */

bool CacheImplementation::sameStorageStart()
{
  try
  {
    T::EventInfo eventInfo;
    int result = mContentStorage->getLastEventInfo(mSessionId,0,eventInfo);
    if (result != Result::OK  &&  result != Result::DATA_NOT_FOUND)
      return false;

    return (mContentStorageStartTime == 0  ||  eventInfo.mServerTime <= mContentStorageStartTime);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetch and process the events after the last processed event. Sets len to the number of fetched events.
           Returns false if the events cannot be fetched or a shutdown was requested. */

bool CacheImplementation::processNextEvents(uint& len,uint& ecnt)
{
  try
  {
    // The last processed event is fetched too: it shows whether the storage still retains the
    // events after it (see checkEventGap)

    T::EventInfoList eventInfoList;
    int result = mContentStorage->getEventInfoList(mSessionId,0,std::max(mLastProcessedEventId,static_cast<T::EventId>(1)),10000,eventInfoList);
    if (result != 0)
    {
      return false;
    }

    // The storage may have restarted or switched to another Redis while the events were fetched
    // (another thread's failed request closed the connection, and the fetch reconnected to the
    // other Redis). The events of the new storage must not be applied to the data of the old
    // one: the batch is applied only if the start time is still the one the data is from. The
    // next round reloads.
    if (!sameStorageStart())
    {
      len = 0;
      return false;
    }

    if (checkEventGap(eventInfoList,mLastProcessedEventId,mEventGap,mEventGapWaitTime,time(nullptr)) == EventGapAction::Reload)
    {
      PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::processEvents();Events %lu.. missing, reload required",mEventGap.mMissingEventId);
      mEventGap = EventGapState();
      mEventInfoList.clear();
      reloadData();
      mContentUpdateRequired = true;
      len = 0;
      return true;
    }

    // Zero after a gap: the missing events are waited for
    len = eventInfoList.getLength();

    return processEventInfoList(eventInfoList,ecnt);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Pulls new events from the upstream source and applies them to the cache. */

void CacheImplementation::processEvents(bool eventThread)
{
  // FUNCTION_TRACE
  try
  {
    if (mContentStorage == nullptr)
      return;

    if (!eventThread  &&  mReloadActivated)
    {
      // If this method is called from a service method (not from the event thread)
      // then we should exit, because otherwise the call is blocked until the reload
      // is finished.

      return;
    }

    updateContentIfRequired();

    AutoThreadLock eventLock(&mEventProcessingLock);

    uint ecnt = 0;
    uint len = 1000;
    while (len > 0)
    {
      if (mShutdownRequested)
        return;

      len = 0;
      T::EventInfo eventInfo;
      int result = mContentStorage->getLastEventInfo(mSessionId,0,eventInfo);
      if ((result == Result::DATA_NOT_FOUND || result == Result::OK)  &&  eventThread  &&  reloadAfterRestart(eventInfo))
        return;

      if (result != Result::OK)
        return;

      if (eventThread  &&  mContentStorageStartTime == 0)
        mContentStorageStartTime = eventInfo.mServerTime;

      if (eventInfo.mEventId <= mLastProcessedEventId)
        continue;

      if (!processNextEvents(len,ecnt))
        return;
    }

    if (ecnt > 0)
    {
      PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::processEvents();%u",ecnt);

      removeUnknownGenerationTimes();
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Background-thread main loop that periodically processes events and updates content. */

void CacheImplementation::eventProcessingThread()
{
  FUNCTION_TRACE
  try
  {
    while (!mShutdownRequested)
    {
      try
      {
        processEvents(true);
      }
      catch (...)
      {
        Fmi::Exception exception(BCP,"Operation failed!",nullptr);
        exception.printError();
      }

      if (!mShutdownRequested)
      {
        saveData();
        boost::this_thread::sleep(boost::posix_time::seconds(1));
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Serialises the current cache contents to disk for diagnostics. */

void CacheImplementation::saveData()
{
  //FUNCTION_TRACE
  try
  {
    if (mSaveEnabled)
    {
      AutoReadLock lock(&mModificationLock);

      if (mProducerCount != mProducerInfoList.getLength())
        mProducerInfoList.writeToFile(mSaveDir + "/producer.csv");

      if (mGenerationCount != mGenerationInfoList.getLength())
      {
        std::string filename = mSaveDir + "/generations.csv";
        mGenerationInfoList.writeToFile(filename);
      }

      if (mGeometryCount != mGeometryInfoList.getLength())
      {
        std::string filename = mSaveDir + "/geometries.csv";
        mGeometryInfoList.writeToFile(filename);
      }

      if (mFileCount != mFileInfoList.getLength())
        mFileInfoList.writeToFile(mSaveDir + "/files.csv");

      if (mContentCount != mContentInfoList.getLength())
        mContentInfoList.writeToFile(mSaveDir + "/content.csv");

      mProducerCount = mProducerInfoList.getLength();
      mGenerationCount = mGenerationInfoList.getLength();
      mFileCount = mFileInfoList.getLength();
      mContentCount = mContentInfoList.getLength();
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Delete the records that are marked to be deleted from the primary lists (in the swap mode). */

void CacheImplementation::deleteMarkedRecords()
{
  try
  {
    // Removing information that is marked to be deleted. In swap mode the delete
    // events only mark records on these primary lists; the marked records are
    // skipped when the new search structure is built below, so without this
    // compaction they would stay allocated for the lifetime of the process.

    if ((mContentDeleteCounter == 0 && mFileDeleteCounter == 0 && mGenerationDeleteCounter == 0 &&
         mGeometryDeleteCounter == 0 && mProducerDeleteCounter == 0)  ||  mShutdownRequested)
      return;

    AutoWriteLock writeLock(&mModificationLock);

    if (mContentDeleteCounter > 0)
    {
      PRINT_DATA(mDebugLog, "  -- Delete content records (%u)\n",mContentDeleteCounter);
      mContentInfoList.deleteMarkedContent();
      mContentDeleteCounter = 0;
    }

    if (mFileDeleteCounter > 0)
    {
      PRINT_DATA(mDebugLog, "  -- Delete file records (%u)\n",mFileDeleteCounter);
      mFileInfoList.deleteMarkedFiles();
      mFileDeleteCounter = 0;
    }

    if (mGenerationDeleteCounter > 0)
    {
      PRINT_DATA(mDebugLog, "  -- Delete generation records (%u)\n",mGenerationDeleteCounter);
      mGenerationInfoList.deleteMarkedGenerations();
      mGenerationDeleteCounter = 0;
    }

    if (mGeometryDeleteCounter > 0)
    {
      PRINT_DATA(mDebugLog, "  -- Delete geometry records (%u)\n",mGeometryDeleteCounter);
      mGeometryInfoList.deleteMarkedGeometries();
      mGeometryDeleteCounter = 0;
    }

    if (mProducerDeleteCounter > 0)
    {
      PRINT_DATA(mDebugLog, "  -- Delete producer records (%u)\n",mProducerDeleteCounter);
      mProducerInfoList.deleteMarkedProducers();
      mProducerDeleteCounter = 0;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return true if no files are waited for the local cache and the hashes of the current lists match the hashes of the
           active search structure. The hashes are logged. */

bool CacheImplementation::isSearchStructureCurrent()
{
  try
  {
    std::size_t producerHash = mProducerInfoList.getHash();
    std::size_t generationHash = mGenerationInfoList.getHash();
    std::size_t geometryHash = mGeometryInfoList.getHash();
    std::size_t fileHash = mFileInfoList.getHash();
    std::size_t contentHash = mContentInfoList.getHash();

    if (mDebugLog &&  mDebugLog->isEnabled())
    {
      PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::updateContent();Comparing hash values");


      PRINT_DATA(mDebugLog,"  ** Producers    %zu  %zu\n",mSsProducerHash,producerHash);
      PRINT_DATA(mDebugLog,"  ** Generations  %zu  %zu\n",mSsGenerationHash,generationHash);
      PRINT_DATA(mDebugLog,"  ** Geometries   %zu  %zu\n",mSsGeometryHash,geometryHash);
      PRINT_DATA(mDebugLog,"  ** Files        %zu  %zu\n",mSsFileHash,fileHash);
      PRINT_DATA(mDebugLog,"  ** Content      %zu  %zu\n",mSsContentHash,contentHash);
    }

    return mCachedFiles_totalWaitTime == 0 &&
           mSsProducerHash == producerHash &&
           mSsGenerationHash == generationHash &&
           mSsGeometryHash == geometryHash &&
           mSsFileHash == fileHash &&
           mSsContentHash == contentHash;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return true if the search structure swap may still wait for the locally cached files (the maximum wait time of the first or of the later swaps is not reached). */

bool CacheImplementation::isCachedFileWaitAllowed()
{
  return (mContentSwapCounter == 0 && mCachedFiles_maxFirstWaitTime > 0 && mCachedFiles_totalWaitTime < mCachedFiles_maxFirstWaitTime) ||
         (mContentSwapCounter > 0 && mCachedFiles_maxWaitTime > 0 && mCachedFiles_totalWaitTime < mCachedFiles_maxWaitTime);
}





/*! \brief Return true if the file should be in the local cache but is not: it is marked for caching, it is not
           deleted soon, its generation is ready and the original file exists. */

bool CacheImplementation::isMissingFromLocalCache(T::FileInfo& fInfo)
{
  try
  {
    // We are caching locally only marked files.

    if ((fInfo.mFlags & T::FileInfo::Flags::LocalCacheRecommended) == 0  ||  (fInfo.mFlags & T::FileInfo::Flags::DeletedFile) != 0  ||
        fInfo.mServerType != T::FileInfo::ServerType::Filesys)
      return false;

    // Cannot find the file from the cached file list?

    if (mCachedFiles.find(fInfo.mFileId) != mCachedFiles.end())
      return false;

    // The file deletion time is not very close, so it should be in the cache

    if (fInfo.mDeletionTime != 0  &&  (time(nullptr) + 180) >= fInfo.mDeletionTime)
      return false;

    // The file generation status is ready, so it should be in the cache

    T::GenerationInfo *gInfo = mGenerationInfoList.getGenerationInfoById(fInfo.mGenerationId);
    if (gInfo == nullptr  ||  gInfo->mStatus != T::GenerationInfo::Status::Ready)
      return false;

    // The original file exists,so it should be in the cache. If not, we should Wait the swapping.

    auto fsize = getFileSize(fInfo.mName.c_str());
    return fsize > 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the first file that should be in the local cache but is not, or null if there is none. */

T::FileInfo* CacheImplementation::getFileMissingFromLocalCache()
{
  try
  {
    uint fileCount = mFileInfoList.getLength();
    for (uint t=0; t<fileCount; t++)
    {
      T::FileInfo *fInfo = mFileInfoList.getFileInfoByIndex(t);
      if (fInfo  &&  isMissingFromLocalCache(*fInfo))
        return fInfo;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Log the reason and postpone the search structure swap until the file may be in the local cache. */

void CacheImplementation::delayContentSwap(T::FileInfo& file)
{
  try
  {
    T::FileInfo *fInfo = &file;
    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::updateContent();Delaying the search structure swap about %u seconds",mCachedFiles_waitTime);
    PRINT_DATA(mDebugLog, "  ** Reason      : Required file is not ready in the local cache.\n");
    PRINT_DATA(mDebugLog, "  ** FileId      : %lu\n",fInfo->mFileId);
    PRINT_DATA(mDebugLog, "  ** FileName    : %s\n",fInfo->mName.c_str());
    PRINT_DATA(mDebugLog, "  ** Wait time   : %u\n",mCachedFiles_totalWaitTime);
    if (mContentSwapCounter == 0)
    {
      PRINT_DATA(mDebugLog, "  ** MaxWaitTime : %u\n",mCachedFiles_maxFirstWaitTime);
    }
    else
    {
      PRINT_DATA(mDebugLog, "  ** MaxWaitTime : %u\n",mCachedFiles_maxWaitTime);
    }

    mContentUpdateTime = time(nullptr) - mContentUpdateInterval + mCachedFiles_waitTime;
    mCachedFiles_totalWaitTime += mCachedFiles_waitTime;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Report if the maximum wait time for the locally cached files was exceeded. */

void CacheImplementation::reportExceededCachedFileWait()
{
  try
  {
    if ((mContentSwapCounter == 0 && mCachedFiles_maxFirstWaitTime > 0 &&  mCachedFiles_totalWaitTime > mCachedFiles_maxFirstWaitTime) ||
        (mContentSwapCounter > 0 && mCachedFiles_maxWaitTime > 0 && mCachedFiles_totalWaitTime > mCachedFiles_maxWaitTime))
    {
      Fmi::Exception exception(BCP,"Ignoring local file cache requirement, because max wait time was exceeded!");
      exception.addParameter("contentSwapCounter",std::to_string(mContentSwapCounter));
      exception.addParameter("totalWaitTime (in seconds)",std::to_string(mCachedFiles_totalWaitTime));
      exception.addParameter("maxFirstWaitTime (in seconds)",std::to_string(mCachedFiles_maxFirstWaitTime));
      exception.addParameter("maxWaitTime (in seconds)",std::to_string(mCachedFiles_maxWaitTime));
      exception.printError();
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return a new search structure with sorted copies of the current lists. */

SearchStructure_sptr CacheImplementation::newSearchStructure()
{
  try
  {
    auto nptr = std::make_shared<SearchStructure>();

    nptr->mProducerInfoList = mProducerInfoList;
    nptr->mGenerationInfoList = mGenerationInfoList;
    nptr->mGeometryInfoList = mGeometryInfoList;
    nptr->mFileInfoList = mFileInfoList;
    nptr->mFileInfoListByName.setReleaseObjects(false);
    nptr->mFileInfoListByName = nptr->mFileInfoList;
    nptr->mContentInfoList[0] = mContentInfoList;

    nptr->mFileInfoList.sort(T::FileInfo::ComparisonMethod::fileId);
    nptr->mFileInfoListByName.sort(T::FileInfo::ComparisonMethod::fileName);

    for (int t=1; t<CONTENT_LIST_COUNT; t++)
    {
      nptr->mContentInfoList[t].setReleaseObjects(false);
      nptr->mContentInfoList[t] = nptr->mContentInfoList[0];
    }

    nptr->mContentInfoList[0].sort(T::ContentInfo::ComparisonMethod::file_message);
    nptr->mContentInfoList[1].sort(T::ContentInfo::ComparisonMethod::fmiId_producer_generation_level_time);

    return nptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Update the producer hashes of the search structure (using its content list of the given index). Returns false if a shutdown was requested. */

bool CacheImplementation::updateProducerHashes(SearchStructure& ss,uint contentListIndex)
{
  try
  {
    uint pLen = ss.mProducerInfoList.getLength();


    for (uint p=0; p<pLen; p++)
    {
      if (mShutdownRequested)
        return false;

      T::ProducerInfo *producerInfo = ss.mProducerInfoList.getProducerInfoByIndex(p);
      if (producerInfo != nullptr)
      {
        std::size_t generationHash = ss.mGenerationInfoList.getHashByProducerId(producerInfo->mProducerId);
        std::size_t geometryHash = ss.mGeometryInfoList.getHashByProducerId(producerInfo->mProducerId);
        std::size_t fileHash = ss.mFileInfoList.getHashByProducerId(producerInfo->mProducerId);
        std::size_t contentHash = ss.mContentInfoList[contentListIndex].getHashByProducerId(producerInfo->mProducerId);

        std::size_t h = 0;
        Fmi::hash_merge(h,generationHash);
        Fmi::hash_merge(h,geometryHash);
        Fmi::hash_merge(h,fileHash);
        Fmi::hash_merge(h,contentHash);

        producerInfo->mHash = h;
      }
    }

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Update the content time ranges and hashes of the generations of the search structure and the
           content summaries of their geometries (sharing the unchanged ones with the previous search
           structure). Returns false if a shutdown was requested. */

bool CacheImplementation::updateGenerationTimeRanges(SearchStructure& ss,const SearchStructure* previous)
{
  try
  {
    const T::GeometrySummaryMap* previousSummaries = nullptr;
    if (previous != nullptr)
      previousSummaries = previous->mGeometrySummaries.get();

    // Without the content swap the structure is updated under the write lock, which the deletions wait for
    const uint deletions = mSearchContentDeletions;

    auto summaries = T::updateGenerationContentInfo(ss.mContentInfoList[1],ss.mGenerationInfoList,previousSummaries,&mShutdownRequested);
    if (!summaries)
      return false;

    ss.mGeometrySummaries = summaries;
    ss.mSummaryDeletions = deletions;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Count the contents marked deleted in the active search structure (without the content swap). Returns the count. */

uint CacheImplementation::searchContentsDeleted(uint count)
{
  if (count > 0)
    mSearchContentDeletions += count;
  return count;
}





/*! \brief Return the summaries of the active search structure without the content swap. The events mark the
           deleted contents in the active structure, and the other requests leave them out at once: the summaries
           are built again (sharing the unchanged ones) if contents have been marked deleted after they were built. */

T::GeometrySummaryMap_sptr CacheImplementation::currentGeometrySummaries(const SearchStructure_sptr& ssp)
{
  try
  {
    {
      AutoReadLock readLock(&mSearchModificationLock);
      if (!ssp->mGeometrySummaries  ||  ssp->mSummaryDeletions == mSearchContentDeletions)
        return ssp->mGeometrySummaries;
    }

    // One request builds them, the others wait for it
    std::lock_guard<std::mutex> rebuildLock(mSummaryRebuildMutex);

    T::GeometrySummaryMap_sptr current;
    T::GeometrySummaryMap_sptr summaries;
    uint deletions = 0;
    {
      AutoReadLock readLock(&mSearchModificationLock);
      current = ssp->mGeometrySummaries;
      deletions = mSearchContentDeletions;
      if (!current  ||  ssp->mSummaryDeletions == deletions)
        return current;

      // Deletions marked during the build are counted after the value taken: the next request builds again
      summaries = T::updateGeometrySummaries(ssp->mContentInfoList[1],current.get(),&mShutdownRequested);
      if (!summaries)
        return current;
    }

    AutoWriteLock writeLock(&mSearchModificationLock);

    // An update of the search structure may have built them in the meantime
    if (ssp->mGeometrySummaries == current)
    {
      ssp->mGeometrySummaries = summaries;
      ssp->mSummaryDeletions = deletions;
    }
    return ssp->mGeometrySummaries;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Replace the active search structure with a new one built from the current lists if they have changed and the
           required files are in the local cache. Returns false if the swap was not done. */

bool CacheImplementation::swapSearchStructure(SearchStructure_sptr ssp)
{
  try
  {
    deleteMarkedRecords();

    // If the swapping is enabled then we create totally new search structure
    // and replace the the old one.

    if (ssp  &&  isSearchStructureCurrent())
    {
      // Nothing has changed. No swapping needed.

      PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::updateContent();No search structure swapping required");

      mContentUpdateTime = time(nullptr);
      return false;
    }

    AutoReadLock lock(&mModificationLock);

    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::updateContent();Search structure swapping started");

    if (isCachedFileWaitAllowed())
    {
      // We can swap the search structure only if the locally cached files are ready.

      T::FileInfo *fInfo = getFileMissingFromLocalCache();
      if (fInfo != nullptr)
      {
        delayContentSwap(*fInfo);
        return false;
      }
    }

    reportExceededCachedFileWait();

    mCachedFiles_totalWaitTime = 0;

    // The new structure is filled first and published at the end. Readers still using the
    // replaced structure keep it alive through their references.
    auto nptr = newSearchStructure();

    if (!updateProducerHashes(*nptr,1)  ||  !updateGenerationTimeRanges(*nptr,ssp.get()))
      return false;

    mSsProducerHash = nptr->mProducerInfoList.getHash();
    mSsGenerationHash = nptr->mGenerationInfoList.getHash();
    mSsGeometryHash = nptr->mGeometryInfoList.getHash();
    mSsFileHash = nptr->mFileInfoList.getHash();
    mSsContentHash = nptr->mContentInfoList[0].getHash();

    PRINT_EVENT_LINE(mDebugLog,"CacheImplementation::updateContent();Search structure swapping ended");

    {
      std::unique_lock<std::shared_mutex> lock(mSearchStructurePtrLock);
      const uint inactive = (mActiveSearchStructure == 0 ? 1 : 0);
      mSearchStructurePtr[inactive] = nptr;
      mActiveSearchStructure = inactive;
    }

    mContentChangeTime = time(nullptr);
    mContentSwapCounter++;

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Create the search structure of the non-swap mode and make it the active one. */

SearchStructure_sptr CacheImplementation::createSearchStructure()
{
  try
  {
    PRINT_DATA(mDebugLog, "  -- Create search structure\n");
    auto ssp = std::make_shared<SearchStructure>();


    ssp->mFileInfoListByName.setReleaseObjects(false);

    ssp->mContentInfoList[0].setReleaseObjects(true);
    for (int t=1; t<CONTENT_LIST_COUNT; t++)
      ssp->mContentInfoList[t].setReleaseObjects(false);

    ssp->mGeometryInfoList.setComparisonMethod(T::GeometryInfo::ComparisonMethod::generationId);
    ssp->mGenerationInfoList.setComparisonMethod(T::GenerationInfo::ComparisonMethod::generationId);
    ssp->mFileInfoList.setComparisonMethod(T::FileInfo::ComparisonMethod::fileId);
    ssp->mFileInfoListByName.setComparisonMethod(T::FileInfo::ComparisonMethod::fileName);
    ssp->mContentInfoList[0].setComparisonMethod(T::ContentInfo::ComparisonMethod::file_message);
    ssp->mContentInfoList[1].setComparisonMethod(T::ContentInfo::ComparisonMethod::fmiId_producer_generation_level_time);


    std::unique_lock<std::shared_mutex> lock(mSearchStructurePtrLock);
    mSearchStructurePtr[0] = ssp;
    mActiveSearchStructure = 0;

    return ssp;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Enable or disable the locking of the lists of the search structure. */

void CacheImplementation::setSearchStructureLocking(SearchStructure& ss,bool enabled)
{
  try
  {
    ss.mProducerInfoList.setLockingEnabled(enabled);
    ss.mGenerationInfoList.setLockingEnabled(enabled);
    ss.mGeometryInfoList.setLockingEnabled(enabled);
    ss.mFileInfoList.setLockingEnabled(enabled);
    ss.mFileInfoListByName.setLockingEnabled(enabled);

    for (auto& t : ss.mContentInfoList)
      t.setLockingEnabled(enabled);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Delete the records that are marked to be deleted from the primary lists and from the search structure (in the non-swap mode). */

void CacheImplementation::deleteMarkedSearchRecords(SearchStructure& ss)
{
  try
  {
    deleteMarkedSearchContentAndFiles(ss);
    deleteMarkedSearchMetadata(ss);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Delete the marked contents and files from the primary lists and from the search structure. */

void CacheImplementation::deleteMarkedSearchContentAndFiles(SearchStructure& ss)
{
  try
  {
    if (mContentDeleteCounter > 0  &&  !mShutdownRequested)
    {
      PRINT_DATA(mDebugLog, "  -- Delete content records (%u)\n",mContentDeleteCounter);
      mContentInfoList.deleteMarkedContent();
      for (int t=CONTENT_LIST_COUNT-1; t>= 0; t--)
        ss.mContentInfoList[t].deleteMarkedContent();

      mContentDeleteCounter = 0;
      PRINT_DATA(mDebugLog, "     => Content %u\n",ss.mContentInfoList[0].getLength());
    }

    if (mFileDeleteCounter > 0  &&  !mShutdownRequested)
    {
      PRINT_DATA(mDebugLog, "  -- Delete file records (%u)\n",mFileDeleteCounter);
      mFileInfoList.deleteMarkedFiles();
      ss.mFileInfoListByName.deleteMarkedFiles();
      ss.mFileInfoList.deleteMarkedFiles();
      mFileDeleteCounter = 0;
      PRINT_DATA(mDebugLog, "     => Files %u\n",ss.mFileInfoList.getLength());
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Delete the marked generations, geometries and producers from the primary lists and from the search structure. */

void CacheImplementation::deleteMarkedSearchMetadata(SearchStructure& ss)
{
  try
  {
    if (mGenerationDeleteCounter > 0  &&  !mShutdownRequested)
    {
      PRINT_DATA(mDebugLog, "  -- Delete generation records (%u)\n",mGenerationDeleteCounter);
      mGenerationInfoList.deleteMarkedGenerations();
      ss.mGenerationInfoList.deleteMarkedGenerations();
      mGenerationDeleteCounter = 0;
      PRINT_DATA(mDebugLog, "     => Generations %u\n",ss.mGenerationInfoList.getLength());
    }

    if (mGeometryDeleteCounter > 0  &&  !mShutdownRequested)
    {
      PRINT_DATA(mDebugLog, "  -- Delete geometry records (%u)\n",mGeometryDeleteCounter);
      mGeometryInfoList.deleteMarkedGeometries();
      ss.mGeometryInfoList.deleteMarkedGeometries();
      mGeometryDeleteCounter = 0;
      PRINT_DATA(mDebugLog, "     => Geometries %u\n",ss.mGeometryInfoList.getLength());
    }

    if (mProducerDeleteCounter > 0  &&  !mShutdownRequested)
    {
      PRINT_DATA(mDebugLog, "  -- Delete producer records (%u)\n",mProducerDeleteCounter);
      mProducerInfoList.deleteMarkedProducers();
      ss.mProducerInfoList.deleteMarkedProducers();
      mProducerDeleteCounter = 0;
      PRINT_DATA(mDebugLog, "     => Producers %u\n",ss.mProducerInfoList.getLength());
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}










/*! \brief Move the new producers, geometries and generations into the search structure (in the non-swap mode). */

void CacheImplementation::moveNewMetadata(SearchStructure& ss)
{
  try
  {
    moveNewProducers(ss);
    moveNewGeometries(ss);
    moveNewGenerations(ss);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Move the new producers into the search structure. */

void CacheImplementation::moveNewProducers(SearchStructure& ss)
{
  try
  {
    if (mProducerInfoList.getLength() > 0  &&  !mShutdownRequested)
    {
      // Adding producer information into the search structure

      PRINT_DATA(mDebugLog, "  -- Add producers %u\n",mProducerInfoList.getLength());
      uint len = mProducerInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ProducerInfo *info = mProducerInfoList.getProducerInfoByIndex(t);
        if (info != nullptr)
          ss.mProducerInfoList.addProducerInfo(info->duplicate());
      }
      mProducerInfoList.clear();
      PRINT_DATA(mDebugLog, "     => Producers %u\n",ss.mProducerInfoList.getLength());
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Move the new geometries into the search structure. */

void CacheImplementation::moveNewGeometries(SearchStructure& ss)
{
  try
  {
    if (mGeometryInfoList.getLength() > 0  &&  !mShutdownRequested)
    {
      // Adding geometry information into the search structure

      PRINT_DATA(mDebugLog, "  -- Add geometries %u\n",mGeometryInfoList.getLength());
      uint len = mGeometryInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoByIndex(t);
        if (info != nullptr)
          ss.mGeometryInfoList.addGeometryInfo(info->duplicate());
      }
      mGeometryInfoList.clear();
      PRINT_DATA(mDebugLog, "     => Geometries %u\n",ss.mGeometryInfoList.getLength());
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Move the new generations into the search structure. */

void CacheImplementation::moveNewGenerations(SearchStructure& ss)
{
  try
  {
    if (mGenerationInfoList.getLength() > 0  &&  !mShutdownRequested)
    {
      // Adding generation information into the search structure

      PRINT_DATA(mDebugLog, "  -- Add generations %u\n",mGenerationInfoList.getLength());
      uint len = mGenerationInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoByIndex(t);
        if (info != nullptr)
          ss.mGenerationInfoList.addGenerationInfo(info->duplicate());
      }
      mGenerationInfoList.clear();
      PRINT_DATA(mDebugLog, "     => Generations %u\n",ss.mGenerationInfoList.getLength());
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}










/*! \brief Move the new files and contents into the search structure (in the non-swap mode). */

void CacheImplementation::moveNewFilesAndContents(SearchStructure& ss)
{
  try
  {
    if (mFileInfoList.getLength() > 0  &&  !mShutdownRequested)
    {
      // Adding file information (= moving FileInfo -objects from mFileInfoList into the search structure)

      PRINT_DATA(mDebugLog, "  -- Add files %u\n",mFileInfoList.getLength());
      mFileInfoList.setReleaseObjects(false);
      ss.mFileInfoList.setReleaseObjects(false);
      ss.mFileInfoList.addFileInfoList(mFileInfoList);
      ss.mFileInfoListByName.addFileInfoList(mFileInfoList);
      ss.mFileInfoList.setReleaseObjects(true);
      mFileInfoList.clear();
      mFileInfoList.setReleaseObjects(true);
      mFileInfoList.setComparisonMethod(T::FileInfo::ComparisonMethod::fileId);
      PRINT_DATA(mDebugLog, "     => Files %u\n",ss.mFileInfoList.getLength());
    }


    if (mContentInfoList.getLength() > 0  &&  !mShutdownRequested)
    {
      PRINT_DATA(mDebugLog, "  -- Add content %u\n",mContentInfoList.getLength());
      // Adding content information (= moving ContentInfo -objects from mContentInfoList into the search structure)

      mContentInfoList.setReleaseObjects(false);
      ss.mContentInfoList[0].setReleaseObjects(false);
      for (auto& t : ss.mContentInfoList)
      {
        t.addContentInfoList(mContentInfoList);
      }
      ss.mContentInfoList[0].setReleaseObjects(true);
      mContentInfoList.clear();
      mContentInfoList.setReleaseObjects(true);
      mContentInfoList.setComparisonMethod(T::ContentInfo::ComparisonMethod::file_message);
      PRINT_DATA(mDebugLog, "     => Content %u\n",ss.mContentInfoList[0].getLength());
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Add the new information into the search structure (in the non-swap mode). Returns false if a shutdown was requested. */

bool CacheImplementation::updateSearchStructure(SearchStructure_sptr ssp)
{
  try
  {
    // If the swapping is not enabled then we just add the new information into the search structure.

    PRINT_DATA(mDebugLog, "#### Search structure update start #######\n");
    if (!ssp)
      ssp = createSearchStructure();

    AutoWriteLock lock(&mModificationLock);
    AutoWriteLock writeLock(&mSearchModificationLock);

    // Enabled locking

    setSearchStructureLocking(*ssp,true);

    // Removing information that is marked to be deleted

    deleteMarkedSearchRecords(*ssp);
    moveNewMetadata(*ssp);
    moveNewFilesAndContents(*ssp);

    if (!updateProducerHashes(*ssp,0))
      return false;


    // ### Updating generation time ranges and geometry summaries (the structure is updated in place,
    // its previous summaries are the ones to share)


    PRINT_DATA(mDebugLog, "  -- Updating generation time ranges\n");
    if (!updateGenerationTimeRanges(*ssp,ssp.get()))
      return false;


    // Disabled locking

    setSearchStructureLocking(*ssp,false);

    mContentChangeTime = time(nullptr);

    PRINT_DATA(mDebugLog, "#### Search structure update end #######\n");

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Refreshes cached content from the master source and may swap search structures. */

void CacheImplementation::updateContent()
{
  //FUNCTION_TRACE
  try
  {
    if (mShutdownRequested)
      return;

    if (mReloadActivated)
      return;

    time_t t1 = time(nullptr) / mContentUpdateInterval;
    time_t t2 = mContentUpdateTime / mContentUpdateInterval;

    if (t1 == t2)
      return;

    auto ssp = activeSearchStructure();
    if (mContentSwapEnabled)
    {
      if (!swapSearchStructure(ssp))
        return;
    }
    else
    if (!updateSearchStructure(ssp))
    {
      return;
    }

    mContentUpdateTime = time(nullptr);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


}
}
