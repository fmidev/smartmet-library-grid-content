#include "MergeImplementation.h"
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
#include <sstream>
#include <utility>
#include "../cache/CacheImplementation.h"
#include "../definition/ContentInfo.h"
#include "../definition/ContentInfoList.h"
#include "../definition/ContentListStorage.h"
#include "../definition/FileInfo.h"
#include "../definition/FileInfoList.h"
#include "../definition/FileListStorage.h"
#include "../definition/GenerationInfo.h"
#include "../definition/GeometryInfo.h"
#include "../definition/LevelInfoList.h"
#include "../definition/ProducerInfo.h"
#include "../definition/ServiceInterface.h"
#include "../definition/ServiceResults.h"
#include <fmt/format.h>
#include <string>


#define FUNCTION_TRACE FUNCTION_TRACE_OFF

namespace SmartMet
{
namespace ContentServer
{


/*! \brief Merge backend: thread entry point that invokes eventProcessingThread on the implementation. */

namespace
{
void* MergeImplementation_eventProcessingThread(void *arg)
{
  try
  {
    Fmi::set_thread_name("cs-merge-evt");
    auto *service = (MergeImplementation*)arg;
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



/*! \brief Merge backend: combine the storage index with an id to form a globally unique 32-bit id. */


/*! \brief Merge backend: combine the storage index with a producer id to form a global producer id. */

inline T::ProducerId getNewProducerId(uint contentStorageIndex,T::ProducerId oldId)
{
  T::ProducerId id = (contentStorageIndex << 24) + (oldId & 0x00FFFFFF);
  return id;
}


/*! \brief Merge backend: combine the storage index with a generation id to form a global generation id. */

inline T::GenerationId getNewGenerationId(uint contentStorageIndex,T::GenerationId oldId)
{
  T::GenerationId id = ((UInt64)contentStorageIndex << 32) + (oldId & 0xFFFFFFFF);
  return id;
}


/*! \brief Merge backend: combine the storage index with a file id to form a global file id. */

inline T::FileId getNewFileId(uint contentStorageIndex,T::FileId oldId)
{
  T::FileId id = ((UInt64)contentStorageIndex << 32) + (oldId & 0xFFFFFFFF);
  return id;
}



/*! \brief Merge backend: combine the storage index with a source id to form a global source id. */

inline T::SourceId getNewSourceId(uint contentStorageIndex,T::SourceId oldId)
{
  T::SourceId id = (contentStorageIndex << 24) + (oldId & 0x00FFFFFF);
  return id;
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



/*! \brief Merge backend: default constructor initializing the merged view state. */

MergeImplementation::MergeImplementation()
{
  FUNCTION_TRACE
  try
  {
    mThread = 0;  // joined in the destructor only if the thread was started
    mImplementationType = Implementation::Cache;
    mStartTime = 0;
    mSessionId = 0;
    mEventCounter = 0;
    mShutdownRequested = false;
    mUpdateInProgress = false;
    mReloadActivated = false;
    mProducerDeleteCounter = 0;
    mGenerationDeleteCounter = 0;
    mGeometryDeleteCounter = 0;
    mFileDeleteCounter = 0;
    mContentDeleteCounter = 0;
    mContentUpdateRequired = false;
    mActiveSearchStructure = 0;

    //mFileInfoList.setComparisonMethod(T::FileInfo::ComparisonMethod::none);
    //mContentInfoList.setComparisonMethod(T::ContentInfo::ComparisonMethod::file_message);
    mGenerationInfoList.setComparisonMethod(T::GenerationInfo::ComparisonMethod::generationId);

    mProducerInfoList.setLockingEnabled(true);
    mGenerationInfoList.setLockingEnabled(true);
    //mFileInfoList.setLockingEnabled(true);
    //mContentInfoList.setLockingEnabled(true);

    mContentUpdateTime = 0;
    mContentUpdateInterval = 180;
    mSearchStructurePtr[0] = nullptr;
    mSearchStructurePtr[1] = nullptr;
    mContentChangeTime = 0;
    mContentSwapCounter = 0;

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





/*! \brief Merge backend: destructor that requests shutdown and joins the event thread. */

MergeImplementation::~MergeImplementation()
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





/*! \brief Returns the active search structure (see the header). */

SearchStructure_sptr MergeImplementation::activeSearchStructure() const
{
  std::shared_lock<std::shared_mutex> lock(mSearchStructurePtrLock);
  return mSearchStructurePtr[mActiveSearchStructure];
}




/*! \brief Merge backend: collect cache statistics from the merged ContentServer instances. */

void MergeImplementation::getCacheStats(Fmi::Cache::CacheStatistics& /*statistics*/) const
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





/*! \brief Merge backend: configure the implementation with the upstream content storages to merge. */

void MergeImplementation::init(T::SessionId sessionId,T::SessionId dataServerSessionId,ContentServer_sptr_vec& contentStorages)
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::init();Start");
    mStartTime = time(nullptr);
    mSessionId = sessionId;
    mDataServerSessionId = dataServerSessionId;

    for (auto& contentStorage : contentStorages)
    {
      ContentSource source;
      source.mContentStorage = contentStorage;
      mContentSources.push_back(source);
    }

    uint len = mContentSources.size();
    mUpdateInProgress = true;
    {
      AutoWriteLock lock(&mModificationLock);

      for (uint t=0; t<len; t++)
      {
        if (mContentSources[t].mContentStorage != nullptr)
        {

          T::EventInfo eventInfo;
          eventInfo.mEventId = 0;
          if (mContentSources[t].mContentStorage->getLastEventInfo(sessionId,0,eventInfo) == 0)
          {
            mContentSources[t].mLastProcessedEventId = eventInfo.mEventId;
          mContentSources[t].mEventGap = EventGapState();
            mContentSources[t].mContentStorageStartTime = eventInfo.mServerTime;
          }

          readProducerList(t,mContentSources[t].mContentStorage);
          readGenerationList(t,mContentSources[t].mContentStorage);
          readGeometryList(t,mContentSources[t].mContentStorage);
          readFileList(t,mContentSources[t].mContentStorage);

          //mFileInfoList.sort(T::FileInfo::ComparisonMethod::fileId);

          readContentList(t,mContentSources[t].mContentStorage);
        }

        mUpdateInProgress = false;
      }
    }
    updateContent();

    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::init();End");
  }
  catch (...)
  {
    mUpdateInProgress = false;
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}







/*! \brief Merge backend: return true once the initial merge across all upstream sources is complete. */

bool MergeImplementation::isReady()
{
  FUNCTION_TRACE
  try
  {
    return mContentSwapCounter > 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: set how often content updates are pulled from the upstream sources. */

void MergeImplementation::setContentUpdateInterval(uint intervalInSec)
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





/*! \brief Merge backend: populate the attribute tree with the implementation's runtime state. */

void MergeImplementation::getStateAttributes(std::shared_ptr<T::AttributeNode> parent)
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

    //auto events = parent->addAttribute("Events");
    //events->addAttribute("Last event id",mLastProcessedEventId);

    auto swap = parent->addAttribute("Content Swap");
    long diff = time(nullptr) - mContentUpdateTime;
    swap->addAttribute("Last Swap (seconds ago)",diff);
    swap->addAttribute("Swap Interval (seconds)",mContentUpdateInterval);

    ServiceInterface::getStateAttributes(parent);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: configure swap-in wait times for the file cache. */

void MergeImplementation::setContentSwap(uint fileCacheMaxFirstWaitTime,uint fileCacheMaxWaitTime)
{
  FUNCTION_TRACE
  try
  {
    mCachedFiles_maxWaitTime = fileCacheMaxWaitTime;
    mCachedFiles_maxFirstWaitTime = fileCacheMaxFirstWaitTime;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: cap the maximum number of retained event entries. */

void MergeImplementation::setEventListMaxLength(uint maxLength)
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




/*! \brief Merge backend: spawn the background thread that consumes events from upstream sources. */

void MergeImplementation::startEventProcessing()
{
  FUNCTION_TRACE
  try
  {
    pthread_create(&mThread,nullptr,MergeImplementation_eventProcessingThread,this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: request the implementation to stop background processing. */

void MergeImplementation::shutdown()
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





/*! \brief Merge backend: return true if the given session id is currently valid. */

bool MergeImplementation::isSessionValid(T::SessionId /*sessionId*/)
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





/*! \brief Merge backend: not implemented; mutation methods are read-only on the merged view. */

int MergeImplementation::_clear(T::SessionId /*sessionId*/)
{
  FUNCTION_TRACE
  try
  {
    // Nothing is cleared: the request must not report success (as the other modifying requests)
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: schedule a full reload of all upstream content storages. */

int MergeImplementation::_reload(T::SessionId /*sessionId*/)
{
  FUNCTION_TRACE
  try
  {
    /*
    if (mContentStorage == nullptr)
      return Result::NO_PERMANENT_STORAGE_DEFINED;

    mContentStorage->reload(sessionId);
  */

    reloadData();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: read producers, generations, geometries, files and content from every upstream source. */

void MergeImplementation::reloadData()
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::reloadData();Start");

    mReloadActivated = true;

    uint len = mContentSources.size();
    mUpdateInProgress = true;
    {
      AutoWriteLock lock(&mModificationLock);

      mFileInfoList.clear();
      mProducerInfoList.clear();
      mGenerationInfoList.clear();
      mGeometryInfoList.clear();
      mContentInfoList.clear();
      mEventInfoList.clear();

      for (uint t=0; t<len; t++)
      {
        if (mContentSources[t].mContentStorage != nullptr)
        {

          T::EventInfo eventInfo;
          eventInfo.mEventId = 0;
          int result = mContentSources[t].mContentStorage->getLastEventInfo(mSessionId,0,eventInfo);
          if ((result == Result::OK || result == Result::DATA_NOT_FOUND)  &&  eventInfo.mServerTime > 0)
            mContentSources[t].mContentStorageStartTime = eventInfo.mServerTime;

          // A restarted storage that has no events yet starts its event ids from the beginning: the
          // old id must not stay (as in the content cache)

          mContentSources[t].mLastProcessedEventId = eventInfo.mEventId;
          mContentSources[t].mEventGap = EventGapState();

          readProducerList(t,mContentSources[t].mContentStorage);
          readGenerationList(t,mContentSources[t].mContentStorage);
          readGeometryList(t,mContentSources[t].mContentStorage);
          readFileList(t,mContentSources[t].mContentStorage);

          //mFileInfoList.sort(T::FileInfo::ComparisonMethod::fileId);

          readContentList(t,mContentSources[t].mContentStorage);
        }
      }
      mContentUpdateTime = 0;
      mUpdateInProgress = false;
      mReloadActivated = false;
    }
    updateContent();

    // The clients see a reload as a restart of the merge: they must drop what they hold and read
    // everything again (the records got new ids). Set only now that the new data is searchable.
    mStartTime = std::max(time(nullptr),mStartTime + 1);

    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::reloadData();End");
  }
  catch (...)
  {
    mReloadActivated = false;
    mUpdateInProgress = false;
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Sets how long (seconds) missing event ids of a source are waited for before a reload (checkEventGap). */

void MergeImplementation::setEventGapWaitTime(uint waitTimeInSec)
{
  mEventGapWaitTime = waitTimeInSec;
}





/*! \brief Merge backend: return the most recent content change time across the merged sources. */

int MergeImplementation::_getContentChangeTime(T::SessionId sessionId,time_t& changeTime)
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





/*! \brief Merge backend: not implemented; producer additions go directly to the upstream sources. */

int MergeImplementation::_addProducerInfo(T::SessionId /*sessionId*/,T::ProducerInfo& /*producerInfo*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; producer updates go directly to the upstream sources. */

int MergeImplementation::_setProducerInfo(T::SessionId /*sessionId*/,T::ProducerInfo& /*producerInfo*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; deletion is handled by the upstream sources. */

int MergeImplementation::_deleteProducerInfoById(T::SessionId /*sessionId*/,T::ProducerId /*producerId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; deletion by name is handled by the upstream sources. */

int MergeImplementation::_deleteProducerInfoByName(T::SessionId /*sessionId*/,const std::string& /*producerName*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: copy the merged producer with the given id into the output parameter. */

int MergeImplementation::_getProducerInfoById(T::SessionId sessionId,T::ProducerId producerId,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mProducerInfoList.getProducerInfoById(producerId,producerInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!ssp->mProducerInfoList.getProducerInfoById(producerId,producerInfo))
      return Result::DATA_NOT_FOUND;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; producer deletion is handled by the upstream sources. */

int MergeImplementation::_deleteProducerInfoListBySourceId(T::SessionId /*sessionId*/,T::SourceId /*sourceId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: copy the merged producer matching the name into the output parameter. */

int MergeImplementation::_getProducerInfoByName(T::SessionId sessionId,const std::string& producerName,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mProducerInfoList.getProducerInfoByName(producerName,producerInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!ssp->mProducerInfoList.getProducerInfoByName(producerName,producerInfo))
      return Result::DATA_NOT_FOUND;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return the merged list of producers across every upstream source. */

int MergeImplementation::_getProducerInfoList(T::SessionId sessionId,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      producerInfoList = mProducerInfoList;
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    producerInfoList.clear();
    producerInfoList = ssp->mProducerInfoList;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list merged producers offering data for the given parameter key. */

int MergeImplementation::_getProducerInfoListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    producerInfoList.clear();

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    T::ContentInfoList contentInfoList;

    time_t startTime = 0;
    time_t endTime = 0xFFFFFFFF;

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




/*! \brief Merge backend: list merged producers originating from the given source. */

int MergeImplementation::_getProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    producerInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mProducerInfoList.getProducerInfoListBySourceId(sourceId,producerInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mProducerInfoList.getProducerInfoListBySourceId(sourceId,producerInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return the total number of merged producers. */

int MergeImplementation::_getProducerInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mProducerInfoList.getLength();
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    count = ssp->mProducerInfoList.getLength();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: collect unique producer/geometry name pairs across the merged sources. */

int MergeImplementation::_getProducerNameAndGeometryList(T::SessionId sessionId,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    list.clear();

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





/*! \brief Merge backend: list parameters across all merged producers translated between key types. */

int MergeImplementation::_getProducerParameterList(T::SessionId sessionId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    list.clear();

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





/*! \brief Merge backend: list parameters offered by the given merged producer. */

int MergeImplementation::_getProducerParameterListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    list.clear();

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





/*! \brief Merge backend: not implemented; generation additions go directly to the upstream sources. */

int MergeImplementation::_addGenerationInfo(T::SessionId /*sessionId*/,T::GenerationInfo& /*generationInfo*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; generation updates go directly to the upstream sources. */

int MergeImplementation::_setGenerationInfo(T::SessionId /*sessionId*/,T::GenerationInfo& /*generationInfo*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; generation deletion is handled by the upstream sources. */

int MergeImplementation::_deleteGenerationInfoById(T::SessionId /*sessionId*/,T::GenerationId /*generationId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; generation deletion is handled by the upstream sources. */

int MergeImplementation::_deleteGenerationInfoByName(T::SessionId /*sessionId*/,const std::string& /*generationName*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; generation deletion is handled by the upstream sources. */

int MergeImplementation::_deleteGenerationInfoListByIdList(T::SessionId /*sessionId*/,std::set<T::GenerationId>& /*generationIdList*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; generation deletion is handled by the upstream sources. */

int MergeImplementation::_deleteGenerationInfoListByProducerId(T::SessionId /*sessionId*/,T::ProducerId /*producerId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; generation deletion is handled by the upstream sources. */

int MergeImplementation::_deleteGenerationInfoListByProducerName(T::SessionId /*sessionId*/,const std::string& /*producerName*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; generation deletion is handled by the upstream sources. */

int MergeImplementation::_deleteGenerationInfoListBySourceId(T::SessionId /*sessionId*/,T::SourceId /*sourceId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list unique generation/geometry/forecast-time triplets across the merged sources. */

int MergeImplementation::_getGenerationIdGeometryIdAndForecastTimeList(T::SessionId sessionId,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    list.clear();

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





/*! \brief Merge backend: list merged generations that contain data for the given geometry. */

int MergeImplementation::_getGenerationInfoListByGeometryId(T::SessionId sessionId,T::GeometryId geometryId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    generationInfoList.clear();

    std::set<T::GenerationId> idList;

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





/*! \brief Merge backend: copy the merged generation with the given id into the output parameter. */

int MergeImplementation::_getGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mGenerationInfoList.getGenerationInfoById(generationId,generationInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!ssp->mGenerationInfoList.getGenerationInfoById(generationId,generationInfo))
      return Result::DATA_NOT_FOUND;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: copy the merged generation with the given name into the output parameter. */

int MergeImplementation::_getGenerationInfoByName(T::SessionId sessionId,const std::string& generationName,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mGenerationInfoList.getGenerationInfoByName(generationName,generationInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!ssp->mGenerationInfoList.getGenerationInfoByName(generationName,generationInfo))
      return Result::DATA_NOT_FOUND;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return the merged list of generations across every upstream source. */

int MergeImplementation::_getGenerationInfoList(T::SessionId sessionId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    generationInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      generationInfoList = mGenerationInfoList;
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    generationInfoList = ssp->mGenerationInfoList;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list merged generations belonging to the given producer id. */

int MergeImplementation::_getGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    generationInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mGenerationInfoList.getGenerationInfoListByProducerId(producerId,generationInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mGenerationInfoList.getGenerationInfoListByProducerId(producerId,generationInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list merged generations belonging to the named producer. */

int MergeImplementation::_getGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    generationInfoList.clear();

    if (sessionId == mDataServerSessionId)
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

    T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_NAME;

    ssp->mGenerationInfoList.getGenerationInfoListByProducerId(producerInfo->mProducerId,generationInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list merged generations originating from the given source. */

int MergeImplementation::_getGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    generationInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mGenerationInfoList.getGenerationInfoListBySourceId(sourceId,generationInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mGenerationInfoList.getGenerationInfoListBySourceId(sourceId,generationInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return the most recent merged generation matching the producer and status. */

int MergeImplementation::_getLastGenerationInfoByProducerIdAndStatus(T::SessionId sessionId,T::ProducerId producerId,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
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





/*! \brief Merge backend: return the most recent merged generation matching the named producer and status. */

int MergeImplementation::_getLastGenerationInfoByProducerNameAndStatus(T::SessionId sessionId,const std::string& producerName,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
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





/*! \brief Merge backend: return the total number of merged generations. */

int MergeImplementation::_getGenerationInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mGenerationInfoList.getLength();
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    count = ssp->mGenerationInfoList.getLength();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; status changes go directly to the upstream sources. */

int MergeImplementation::_setGenerationInfoStatusById(T::SessionId /*sessionId*/,T::GenerationId /*generationId*/,uchar /*status*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; status changes go directly to the upstream sources. */

int MergeImplementation::_setGenerationInfoStatusByName(T::SessionId /*sessionId*/,const std::string& /*generationName*/,uchar /*status*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; geometry additions go directly to the upstream sources. */

int MergeImplementation::_addGeometryInfo(T::SessionId /*sessionId*/,T::GeometryInfo& /*geometryInfo*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: not implemented; geometry deletion is handled by the upstream sources. */

int MergeImplementation::_deleteGeometryInfoById(T::SessionId /*sessionId*/,T::GenerationId /*generationId*/,T::GeometryId /*geometryId*/,T::ParamLevelId /*levelId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; geometry deletion is handled by the upstream sources. */

int MergeImplementation::_deleteGeometryInfoListByGenerationId(T::SessionId /*sessionId*/,T::GenerationId /*generationId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; geometry deletion is handled by the upstream sources. */

int MergeImplementation::_deleteGeometryInfoListByProducerId(T::SessionId /*sessionId*/,T::ProducerId /*producerId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; geometry deletion is handled by the upstream sources. */

int MergeImplementation::_deleteGeometryInfoListBySourceId(T::SessionId /*sessionId*/,T::SourceId /*sourceId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: copy the merged geometry identified by generation, geometry and level id. */

int MergeImplementation::_getGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::GeometryInfo& geometryInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mGeometryInfoList.getGeometryInfoById(generationId,geometryId,levelId,geometryInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!ssp->mGeometryInfoList.getGeometryInfoById(generationId,geometryId,levelId,geometryInfo))
      return Result::DATA_NOT_FOUND;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: return the merged list of geometries across every upstream source. */

int MergeImplementation::_getGeometryInfoList(T::SessionId sessionId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      geometryInfoList = mGeometryInfoList;
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    geometryInfoList = ssp->mGeometryInfoList;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list merged geometries attached to the given generation id. */

int MergeImplementation::_getGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mGeometryInfoList.getGeometryInfoListByGenerationId(generationId,geometryInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mGeometryInfoList.getGeometryInfoListByGenerationId(generationId,geometryInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: list merged geometries belonging to the given producer id. */

int MergeImplementation::_getGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mGeometryInfoList.getGeometryInfoListByProducerId(producerId,geometryInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mGeometryInfoList.getGeometryInfoListByProducerId(producerId,geometryInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list merged geometries originating from the given source. */

int MergeImplementation::_getGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mGeometryInfoList.getGeometryInfoListBySourceId(sourceId,geometryInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mGeometryInfoList.getGeometryInfoListBySourceId(sourceId,geometryInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return the total number of merged geometry records. */

int MergeImplementation::_getGeometryInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mGeometryInfoList.getLength();
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    count = ssp->mGeometryInfoList.getLength();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; geometry updates go directly to the upstream sources. */

int MergeImplementation::_setGeometryInfo(T::SessionId /*sessionId*/,T::GeometryInfo& /*geometryInfo*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; geometry status changes go directly to the upstream sources. */

int MergeImplementation::_setGeometryInfoStatusById(T::SessionId /*sessionId*/,T::GenerationId /*generationId*/,T::GeometryId /*geometryId*/,T::ParamLevelId /*levelId*/,uchar /*status*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file additions go directly to the upstream sources. */

int MergeImplementation::_addFileInfo(T::SessionId /*sessionId*/,T::FileInfo& /*fileInfo*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file updates go directly to the upstream sources. */

int MergeImplementation::_setFileInfo(T::SessionId /*sessionId*/,T::FileInfo& /*fileInfo*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file additions go directly to the upstream sources. */

int MergeImplementation::_addFileInfoWithContentList(T::SessionId /*sessionId*/,T::FileInfo& /*fileInfo*/,T::ContentInfoList& /*contentInfoList*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; bulk file additions go directly to the upstream sources. */

int MergeImplementation::_addFileInfoListWithContent(T::SessionId /*sessionId*/,uint /*requestFlags*/,std::vector<T::FileAndContent>& /*fileAndContentList*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file deletion is handled by the upstream sources. */

int MergeImplementation::_deleteFileInfoById(T::SessionId /*sessionId*/,T::FileId /*fileId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file deletion by name is handled by the upstream sources. */

int MergeImplementation::_deleteFileInfoByName(T::SessionId /*sessionId*/,const std::string& /*filename*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file deletion is handled by the upstream sources. */

int MergeImplementation::_deleteFileInfoListByProducerId(T::SessionId /*sessionId*/,T::ProducerId /*producerId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file deletion is handled by the upstream sources. */

int MergeImplementation::_deleteFileInfoListByProducerName(T::SessionId /*sessionId*/,const std::string& /*producerName*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file deletion is handled by the upstream sources. */

int MergeImplementation::_deleteFileInfoListByGenerationId(T::SessionId /*sessionId*/,T::GenerationId /*generationId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file deletion is handled by the upstream sources. */

int MergeImplementation::_deleteFileInfoListByGenerationIdAndForecastTime(T::SessionId /*sessionId*/,T::GenerationId /*generationId*/,T::GeometryId /*geometryId*/,T::ForecastType /*forecastType*/,T::ForecastNumber /*forecastNumber*/,time_t /*forecastTime*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file deletion is handled by the upstream sources. */

int MergeImplementation::_deleteFileInfoListByForecastTimeList(T::SessionId /*sessionId*/,std::vector<T::ForecastTime>& /*forecastTimeList*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file deletion is handled by the upstream sources. */

int MergeImplementation::_deleteFileInfoListByGenerationName(T::SessionId /*sessionId*/,const std::string& /*generationName*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file deletion is handled by the upstream sources. */

int MergeImplementation::_deleteFileInfoListBySourceId(T::SessionId /*sessionId*/,T::SourceId /*sourceId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; file deletion is handled by the upstream sources. */

int MergeImplementation::_deleteFileInfoListByFileIdList(T::SessionId /*sessionId*/,std::set<T::FileId>& /*fileIdList*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: copy the merged file record with the given id into the output parameter. */

int MergeImplementation::_getFileInfoById(T::SessionId sessionId,T::FileId fileId,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mFileInfoList.getFileInfoById(fileId,fileInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!ssp->mFileInfoList.getFileInfoById(fileId,fileInfo))
      return Result::DATA_NOT_FOUND;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: copy the merged file record with the given name into the output parameter. */

int MergeImplementation::_getFileInfoByName(T::SessionId sessionId,const std::string& filename,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      if (!mFileInfoList.getFileInfoByName(filename,fileInfo))
        return Result::DATA_NOT_FOUND;

      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    if (!ssp->mFileInfoListByName.getFileInfoByName(filename,fileInfo))
      return Result::DATA_NOT_FOUND;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return a page of merged file records starting at the given file id. */

int MergeImplementation::_getFileInfoList(T::SessionId sessionId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    fileInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mFileInfoList.getFileInfoList(startFileId,maxRecords,fileInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mFileInfoList.getFileInfoList(startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return merged file records for every id appearing in the given list. */

int MergeImplementation::_getFileInfoListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    fileInfoList.clear();

    if (sessionId == mDataServerSessionId)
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




/*! \brief Merge backend: return a page of merged file records belonging to the given producer id. */

int MergeImplementation::_getFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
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

    ssp->mFileInfoList.getFileInfoListByProducerId(producerId,startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return a page of merged file records belonging to the named producer. */

int MergeImplementation::_getFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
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

    T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_NAME;

    ssp->mFileInfoList.getFileInfoListByProducerId(producerInfo->mProducerId,startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return a page of merged file records belonging to the given generation id. */

int MergeImplementation::_getFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    fileInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mFileInfoList.getFileInfoListByGenerationId(generationId,startFileId,maxRecords,fileInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mFileInfoList.getFileInfoListByGenerationId(generationId,startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return a page of merged file records belonging to the named generation. */

int MergeImplementation::_getFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    fileInfoList.clear();

    if (sessionId == mDataServerSessionId)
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

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoByName(generationName);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_NAME;

    ssp->mFileInfoList.getFileInfoListByGenerationId(generationInfo->mGenerationId,startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return a page of merged file records originating from the given source. */

int MergeImplementation::_getFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    fileInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mFileInfoList.getFileInfoListBySourceId(sourceId,startFileId,maxRecords,fileInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mFileInfoList.getFileInfoListBySourceId(sourceId,startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return the total number of merged file records. */

int MergeImplementation::_getFileInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mFileInfoList.getLength();
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    count = ssp->mFileInfoList.getLength();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: count merged file records belonging to the given producer id. */

int MergeImplementation::_getFileInfoCountByProducerId(T::SessionId sessionId,T::ProducerId producerId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mFileInfoList.getFileInfoCountByProducerId(producerId);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    count = ssp->mFileInfoList.getFileInfoCountByProducerId(producerId);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: count merged file records belonging to the given generation id. */

int MergeImplementation::_getFileInfoCountByGenerationId(T::SessionId sessionId,T::GenerationId generationId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mFileInfoList.getFileInfoCountByGenerationId(generationId);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    count = ssp->mFileInfoList.getFileInfoCountByGenerationId(generationId);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: count merged file records originating from the given source. */

int MergeImplementation::_getFileInfoCountBySourceId(T::SessionId sessionId,T::SourceId sourceId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mFileInfoList.getFileInfoCountBySourceId(sourceId);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    count = ssp->mFileInfoList.getFileInfoCountBySourceId(sourceId);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: helper that appends a typed event to the merged event log. */

T::EventId MergeImplementation::addEvent(uint eventType,UInt64 id1,UInt64 id2,UInt64 id3,UInt64 flags)
{
  FUNCTION_TRACE
  try
  {
    mEventCounter++;

    auto *eventInfo = new T::EventInfo(mStartTime,mEventCounter,eventType,id1,id2,id3,flags,"");
    eventInfo->mServerTime = mStartTime;
    mEventInfoList.addEventInfo(eventInfo);

    return mEventCounter;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: not implemented; events are produced by the upstream sources. */

int MergeImplementation::_addEventInfo(T::SessionId /*sessionId*/,T::EventInfo& /*eventInfo*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return the most recent merged event visible to the requesting server. */

int MergeImplementation::_getLastEventInfo(T::SessionId sessionId,uint /*requestingServerId*/,T::EventInfo& eventInfo)
{
  //FUNCTION_TRACE
  try
  {
    eventInfo.mServerTime = mStartTime; //mContentStorageStartTime;

    if (mReloadActivated)
      return Result::DATA_NOT_FOUND;

    AutoReadLock lock(&mModificationLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    T::EventInfo *lastEvent = mEventInfoList.getLastEvent();
    if (lastEvent == nullptr)
      return Result::DATA_NOT_FOUND;

    eventInfo = *lastEvent;
    // The events may be from before a reload
    eventInfo.mServerTime = mStartTime;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: return a page of merged event records starting at the given event id. */

int MergeImplementation::_getEventInfoList(T::SessionId sessionId,uint /*requestingServerId*/,T::EventId startEventId,int maxRecords,T::EventInfoList& eventInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    eventInfoList.clear();

    T::EventInfoList eventList;
    mEventInfoList.getEventInfoList(startEventId,maxRecords,eventList);


    T::EventInfo *event = eventList.getFirstEvent();
    while (event != nullptr)
    {
      auto *eventInfo = new T::EventInfo(*event);
      if (eventInfo->mType == EventType::FILE_ADDED)
      {

        T::FileInfo *fileInfo = mFileInfoList.getFileInfoById(eventInfo->mId1);
        if (fileInfo != nullptr)
        {
          std::ostringstream output;
          output << fileInfo->getCsv() << "\n";

          if (eventInfo->mId3 > 0)
          {
            T::ContentInfoList contentInfoList;
            mContentInfoList.getContentInfoListByFileId(fileInfo->mFileId,contentInfoList);

            uint len = contentInfoList.getLength();
            for (uint t=0; t<len; t++)
            {
              T::ContentInfo *contentInfo = contentInfoList.getContentInfoByIndex(t);
              output << contentInfo->getCsv() << "\n";
            }
          }
          eventInfo->mEventData = output.str();
        }
      }
      else if (eventInfo->mType == EventType::CONTENT_ADDED)
      {
        T::ContentInfo *contentInfo = mContentInfoList.getContentInfoByFileIdAndMessageIndex(eventInfo->mId1,eventInfo->mId2);

        if (contentInfo != nullptr)
        {
          eventInfo->mEventData = contentInfo->getCsv();
        }
        else
        {
         // Content not found
        }
      }

      eventInfo->mServerTime = mStartTime;
      eventInfoList.addEventInfo(eventInfo);
      event = event->nextItem;
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*
int MergeImplementation::_getEventInfoList(T::SessionId sessionId,uint requestingServerId,T::EventId startEventId,int maxRecords,T::EventInfoList& eventInfoList)
{
  //FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    eventInfoList.clear();

    mEventInfoList.getEventInfoList(startEventId,maxRecords,eventInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}
*/




/*! \brief Merge backend: return the number of event records in the merged log. */

int MergeImplementation::_getEventInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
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





/*! \brief Merge backend: not implemented; content additions go directly to the upstream sources. */

int MergeImplementation::_addContentInfo(T::SessionId /*sessionId*/,T::ContentInfo& /*contentInfo*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; content updates go directly to the upstream sources. */

int MergeImplementation::_setContentInfo(T::SessionId /*sessionId*/,T::ContentInfo& /*contentInfo*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; content additions go directly to the upstream sources. */

int MergeImplementation::_addContentList(T::SessionId /*sessionId*/,T::ContentInfoList& /*contentInfoList*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; content deletion is handled by the upstream sources. */

int MergeImplementation::_deleteContentInfo(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; content deletion is handled by the upstream sources. */

int MergeImplementation::_deleteContentListByFileId(T::SessionId /*sessionId*/,T::FileId /*fileId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; content deletion is handled by the upstream sources. */

int MergeImplementation::_deleteContentListByFileName(T::SessionId /*sessionId*/,const std::string& /*filename*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; content deletion is handled by the upstream sources. */

int MergeImplementation::_deleteContentListByProducerId(T::SessionId /*sessionId*/,T::ProducerId /*producerId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; content deletion is handled by the upstream sources. */

int MergeImplementation::_deleteContentListByProducerName(T::SessionId /*sessionId*/,const std::string& /*producerName*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; content deletion is handled by the upstream sources. */

int MergeImplementation::_deleteContentListByGenerationId(T::SessionId /*sessionId*/,T::GenerationId /*generationId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; content deletion is handled by the upstream sources. */

int MergeImplementation::_deleteContentListByGenerationName(T::SessionId /*sessionId*/,const std::string& /*generationName*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: not implemented; content deletion is handled by the upstream sources. */

int MergeImplementation::_deleteContentListBySourceId(T::SessionId /*sessionId*/,T::SourceId /*sourceId*/)
{
  FUNCTION_TRACE
  try
  {
    return Result::NO_PERMANENT_STORAGE_DEFINED;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: copy the merged content record identified by file id and message index. */

int MergeImplementation::_getContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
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

    T::ContentInfo *cInfo = ssp->mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(fileId,messageIndex);
    if (cInfo != nullptr)
    {
      contentInfo = *cInfo;
      return Result::OK;
    }
    return Result::DATA_NOT_FOUND;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return a page of merged content records starting at the given file/message position. */

int MergeImplementation::_getContentList(T::SessionId sessionId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mContentInfoList.getContentInfoList(startFileId,startMessageIndex,maxRecords,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;


    ssp->mContentInfoList[0].getContentInfoList(startFileId,startMessageIndex,maxRecords,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return merged content records belonging to the given file id. */

int MergeImplementation::_getContentListByFileId(T::SessionId sessionId,T::FileId fileId,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mContentInfoList.getContentInfoListByFileId(fileId,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mContentInfoList[0].getContentInfoListByFileId(fileId,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return merged content records for every file id in the given list. */

int MergeImplementation::_getContentListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (sessionId == mDataServerSessionId)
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





/*! \brief Merge backend: return merged content records belonging to the named file. */

int MergeImplementation::_getContentListByFileName(T::SessionId sessionId,const std::string& filename,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (sessionId == mDataServerSessionId)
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

    T::FileInfo *fileInfo = ssp->mFileInfoListByName.getFileInfoByName(filename);
    if (fileInfo == nullptr)
      return Result::UNKNOWN_FILE_NAME;

    ssp->mContentInfoList[0].getContentInfoListByFileId(fileInfo->mFileId,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return a page of merged content records belonging to the given producer id. */

int MergeImplementation::_getContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (sessionId == mDataServerSessionId)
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

    ssp->mContentInfoList[0].getContentInfoListByProducerId(producerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return a page of merged content records belonging to the named producer. */

int MergeImplementation::_getContentListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (sessionId == mDataServerSessionId)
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

    T::ProducerInfo *producerInfo = ssp->mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_NAME;

    ssp->mContentInfoList[0].getContentInfoListByProducerId(producerInfo->mProducerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: return a page of merged content records belonging to the given generation id. */

int MergeImplementation::_getContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (sessionId == mDataServerSessionId)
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

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    if (requestFlags < CONTENT_LIST_COUNT)
      ssp->mContentInfoList[requestFlags].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    else
      ssp->mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startFileId,startMessageIndex,maxRecords,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return a page of merged content records belonging to the named generation. */

int MergeImplementation::_getContentListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (sessionId == mDataServerSessionId)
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

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoByName(generationName);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_NAME;

    ssp->mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return merged content records for a generation within the time range. */

int MergeImplementation::_getContentListByGenerationIdAndTimeRange(T::SessionId sessionId,T::GenerationId generationId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (sessionId == mDataServerSessionId)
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

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    ssp->mContentInfoList[1].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startTime,endTime,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return merged content records for the named generation within the time range. */

int MergeImplementation::_getContentListByGenerationNameAndTimeRange(T::SessionId sessionId,const std::string& generationName,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (sessionId == mDataServerSessionId)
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

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoByName(generationName);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_NAME;

    ssp->mContentInfoList[1].getContentInfoListByGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,startTime,endTime,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return a page of merged content records originating from the given source. */

int MergeImplementation::_getContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    contentInfoList.clear();

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mContentInfoList.getContentInfoListBySourceId(sourceId,startFileId,startMessageIndex,maxRecords,contentInfoList);
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mContentInfoList[0].getContentInfoListBySourceId(sourceId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return merged content records matching the parameter and filter criteria. */

int MergeImplementation::_getContentListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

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

    ssp->mContentInfoList[1].getContentInfoListByFmiParameterId(fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return merged content records matching the parameter filter within a single generation. */

int MergeImplementation::_getContentListByParameterAndGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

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





/*! \brief Merge backend: return merged content records matching the parameter filter within a named generation. */

int MergeImplementation::_getContentListByParameterAndGenerationName(T::SessionId sessionId,const std::string& generationName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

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




/*! \brief Merge backend: return merged content records matching the parameter filter within a single producer. */

int MergeImplementation::_getContentListByParameterAndProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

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




/*! \brief Merge backend: return merged content records matching the parameter filter within a named producer. */

int MergeImplementation::_getContentListByParameterAndProducerName(T::SessionId sessionId,const std::string& producerName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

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





/*! \brief Merge backend: return merged content records bracketing the requested forecast time. */

int MergeImplementation::_getContentListByParameterGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel level,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t forecastTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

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

bool MergeImplementation::hasInvalidIntegrity(SearchStructure& ss,T::ContentInfo& cInfo)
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





/*! \brief Merge backend: return merged content records referencing missing producers, generations or files. */

int MergeImplementation::_getContentListOfInvalidIntegrity(T::SessionId sessionId,T::ContentInfoList& contentInfoList)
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





/*! \brief Merge backend: list distinct geometry ids appearing in merged content for the given generation. */

int MergeImplementation::_getContentGeometryIdListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<T::GeometryId>& geometryIdList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    geometryIdList.clear();

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    ssp->mContentInfoList[1].getContentGeometryIdListByGenerationId(generationInfo->mProducerId,generationId,geometryIdList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list unique parameter descriptors present in merged content for the given generation. */

int MergeImplementation::_getContentParamListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ContentInfoList& contentParamList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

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
      if (info == nullptr)
        continue;

      if ((prev == nullptr ||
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





/*! \brief Merge backend: list distinct parameter keys in merged content for a generation. */

int MergeImplementation::_getContentParamKeyListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    paramKeyList.clear();

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    ssp->mContentInfoList[1].getContentParamKeyListByGenerationId(generationInfo->mProducerId,generationId,parameterKeyType,paramKeyList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list distinct parameter keys in merged content for a generation and geometry. */

int MergeImplementation::_getContentParamKeyListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    paramKeyList.clear();

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    ssp->mContentInfoList[1].getContentParamKeyListByGenerationAndGeometryId(generationInfo->mProducerId,generationId,geometryId,parameterKeyType,paramKeyList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list distinct parameter keys in merged content for a generation, geometry and level. */

int MergeImplementation::_getContentParamKeyListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    paramKeyList.clear();

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    ssp->mContentInfoList[1].getContentParamKeyListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,parameterKeyType,paramKeyList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list distinct levels in merged content for a generation, geometry and level id. */

int MergeImplementation::_getContentLevelListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentLevelList.clear();

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    ssp->mContentInfoList[1].getContentLevelListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,contentLevelList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list merged levels available for a parameter within a generation and geometry. */

int MergeImplementation::_getContentLevelListByParameterGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::string parameterKey,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentLevelList.clear();

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    ssp->mContentInfoList[1].getContentLevelListByParameterGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,parameterKey,levelId,contentLevelList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: list forecast times appearing in merged content for the given generation. */

int MergeImplementation::_getContentTimeListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentTimeList.clear();

    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    AutoReadLock cacheLock(&mContentTimeCache_modificationLock);
    auto it = mContentTimeCache.find(generationId);
    if (it == mContentTimeCache.end())
    {
      ssp->mContentInfoList[1].getForecastTimeListByGenerationId(generationInfo->mProducerId,generationId,contentTimeList);

      if (generationInfo->mStatus == T::GenerationInfo::Status::Ready)
      {
        mContentTimeCache_modificationLock.writeLockWhenInsideReadLock();
        if (mContentTimeCache.size() > 100000)
          mContentTimeCache.clear();

        mContentTimeCache.insert(std::pair<T::GenerationId,std::set<std::string>>(generationId,contentTimeList));
        mContentTimeCache_modificationLock.writeUnlock();
      }
    }
    else
    {
      contentTimeList = it->second;
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: compute the time range spanned by merged content for a producer and generation. */

int MergeImplementation::_getContentTimeRangeByProducerAndGenerationId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationId generationId,time_t& startTime,time_t& endTime)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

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
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: compute the time range spanned by merged content for the given generation. */

int MergeImplementation::_getContentTimeRangeByGenerationId(T::SessionId sessionId,T::GenerationId generationId,time_t& startTime,time_t& endTime)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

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
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list forecast times in merged content for the generation and geometry. */

int MergeImplementation::_getContentTimeListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentTimeList.clear();

    AutoReadLock readLock(&mSearchModificationLock);
    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    ssp->mContentInfoList[1].getForecastTimeListByGenerationAndGeometry(generationInfo->mProducerId,generationId,geometryId,contentTimeList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list forecast times in merged content for the generation, geometry and level. */

int MergeImplementation::_getContentTimeListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentTimeList.clear();

    AutoReadLock readLock(&mSearchModificationLock);
    T::GenerationInfo *generationInfo = ssp->mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    ssp->mContentInfoList[1].getForecastTimeListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,contentTimeList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: list forecast times appearing in merged content for the given producer. */

int MergeImplementation::_getContentTimeListByProducerId(T::SessionId sessionId,T::ProducerId producerId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    contentTimeList.clear();

    ssp->mContentInfoList[1].getForecastTimeListByProducerId(producerId,contentTimeList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: return the total number of merged content records. */

int MergeImplementation::_getContentCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      count = mContentInfoList.getLength();
      return Result::OK;
    }

    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    count = ssp->mContentInfoList[0].getLength();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: returns the content summaries of the generation geometries of the active search
           structure (built when the search structure is replaced). */

int MergeImplementation::_getGeometrySummaries(T::SessionId sessionId,T::GeometrySummaryMap_sptr& summaries)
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

    summaries = ssp->mGeometrySummaries;
    if (!summaries)
      return Result::DATA_NOT_FOUND;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: compute the content hash of the merged state for the given producer. */

int MergeImplementation::_getHashByProducerId(T::SessionId sessionId,T::ProducerId producerId,UInt64 & hash)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (sessionId == mDataServerSessionId)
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





/*! \brief Merge backend: list distinct parameter-level descriptors across the merged content. */

int MergeImplementation::_getLevelInfoList(T::SessionId sessionId,T::LevelInfoList& levelInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    levelInfoList.clear();
/*
    if (sessionId == mDataServerSessionId)
    {
      AutoReadLock lock(&mModificationLock);
      mContentInfoList.getLevelInfoList(levelInfoList);
      return Result::OK;
    }
*/
    auto ssp = activeSearchStructure();
    if (!ssp)
      return Result::DATA_NOT_FOUND;

    ssp->mContentInfoList[0].getLevelInfoList(levelInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: refresh cached file entries for the supplied file ids. */

int MergeImplementation::_updateCachedFiles(T::SessionId sessionId,std::set<T::FileId>& fileIdList)
{
  FUNCTION_TRACE
  try
  {
    if (sessionId == mDataServerSessionId)
    {
      AutoWriteLock lock(&mModificationLock);

      mCachedFiles.clear();
      for (auto fileId : fileIdList)
        mCachedFiles.insert(static_cast<uint>(fileId));
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: pull the producer list from the given upstream storage into the merged view. */

void MergeImplementation::readProducerList(uint contentStorageIndex,ContentServer_sptr contentStorage)
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::readProducerList(%u);Start",contentStorageIndex);

    if (contentStorage == nullptr)
      return;

    if (mShutdownRequested)
      return;

    T::ProducerInfoList producerInfoList;
    int result = contentStorage->getProducerInfoList(mSessionId,producerInfoList);
    if (result != 0)
    {
      Fmi::Exception exception(BCP,"Cannot read the producer list from the content storage!");
      exception.addParameter("ServiceResult",getResultString(result));
      throw exception;
    }

    uint len = producerInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      if (mShutdownRequested)
        return;

      T::ProducerInfo *producerInfo = producerInfoList.getProducerInfoByIndex(t);
      if (producerInfo != nullptr)
      {
        producerInfo->mProducerId = getNewProducerId(contentStorageIndex,producerInfo->mProducerId);
        producerInfo->mSourceId = getNewSourceId(contentStorageIndex,producerInfo->mSourceId);
        producerInfo->mStorageId = contentStorageIndex;

        mProducerInfoList.addProducerInfo(producerInfo->duplicate());
      }
    }
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::readProducerList(%u);End",contentStorageIndex);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: pull the generation list from the given upstream storage into the merged view. */

void MergeImplementation::readGenerationList(uint contentStorageIndex,ContentServer_sptr contentStorage)
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::readGenerationList(%u);Start",contentStorageIndex);

    if (contentStorage == nullptr)
      return;

    if (mShutdownRequested)
      return;

    T::GenerationInfoList generationInfoList;

    int result = contentStorage->getGenerationInfoList(mSessionId,generationInfoList);
    if (result != 0)
    {
      Fmi::Exception exception(BCP,"Cannot read the generation list from the content storage!");
      exception.addParameter("ServiceResult",getResultString(result));
      throw exception;
    }

    uint len = generationInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      if (mShutdownRequested)
        return;

      T::GenerationInfo *generationInfo = generationInfoList.getGenerationInfoByIndex(t);
      if (generationInfo != nullptr)
      {
        generationInfo->mProducerId = getNewProducerId(contentStorageIndex,generationInfo->mProducerId);
        generationInfo->mGenerationId = getNewGenerationId(contentStorageIndex,generationInfo->mGenerationId);
        generationInfo->mSourceId = getNewSourceId(contentStorageIndex,generationInfo->mSourceId);
        generationInfo->mStorageId = contentStorageIndex;

        mGenerationInfoList.addGenerationInfo(generationInfo->duplicate());
      }
    }

    mGenerationInfoList.setComparisonMethod(T::GenerationInfo::ComparisonMethod::generationId);
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::readGenerationList(%u);End",contentStorageIndex);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: pull the geometry list from the given upstream storage into the merged view. */

void MergeImplementation::readGeometryList(uint contentStorageIndex,ContentServer_sptr contentStorage)
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::readGeometryList(%u);Start",contentStorageIndex);

    if (contentStorage == nullptr)
      return;

    if (mShutdownRequested)
      return;

    T::GeometryInfoList geometryInfoList;

    int result = contentStorage->getGeometryInfoList(mSessionId,geometryInfoList);
    if (result != 0)
    {
      Fmi::Exception exception(BCP,"Cannot read the geometry list from the content storage!");
      exception.addParameter("ServiceResult",getResultString(result));
      throw exception;
    }

    uint len = geometryInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      if (mShutdownRequested)
        return;

      T::GeometryInfo *geometryInfo = geometryInfoList.getGeometryInfoByIndex(t);
      if (geometryInfo != nullptr)
      {
        geometryInfo->mProducerId = getNewProducerId(contentStorageIndex,geometryInfo->mProducerId);
        geometryInfo->mGenerationId = getNewGenerationId(contentStorageIndex,geometryInfo->mGenerationId);
        //geometryInfo->mGeometryId = getNewIntId(contentStorageIndex,geometryInfo->mGeometryId);
        geometryInfo->mSourceId = getNewSourceId(contentStorageIndex,geometryInfo->mSourceId);
        geometryInfo->mStorageId = contentStorageIndex;

        mGeometryInfoList.addGeometryInfo(geometryInfo->duplicate());
      }
    }

    mGeometryInfoList.setComparisonMethod(T::GeometryInfo::ComparisonMethod::generationId);
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::readGeometryList(%u);End",contentStorageIndex);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: pull the file list from the given upstream storage into the merged view. */

void MergeImplementation::readFileList(uint contentStorageIndex,ContentServer_sptr contentStorage)
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::readFileList(%u);Start",contentStorageIndex);

    if (contentStorage == nullptr)
      return;

    if (mShutdownRequested)
      return;

    //mFileInfoList.clear();
    //mFileInfoList.setComparisonMethod(T::FileInfo::ComparisonMethod::none);


    T::FileId startFileId = 0;
    uint len = 50000;
    while (len > 0)
    {
      if (mShutdownRequested)
        return;

      // Lets the Reactor interrupt a long initial load when the server shuts down during init
      boost::this_thread::interruption_point();

      T::FileInfoList fileInfoList;

      int result = contentStorage->getFileInfoList(mSessionId,startFileId,50000,fileInfoList);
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

          fileInfo->mProducerId = getNewProducerId(contentStorageIndex,fileInfo->mProducerId);
          fileInfo->mGenerationId = getNewGenerationId(contentStorageIndex,fileInfo->mGenerationId);
          fileInfo->mFileId = getNewFileId(contentStorageIndex,fileInfo->mFileId);
          fileInfo->mSourceId = getNewSourceId(contentStorageIndex,fileInfo->mSourceId);
          fileInfo->mStorageId = contentStorageIndex;

          mFileInfoList.addFileInfo(fileInfo->duplicate());
        }
      }
    }
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::readFileList(%u);End",contentStorageIndex);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: pull the content list from the given upstream storage into the merged view. */

void MergeImplementation::readContentList(uint contentStorageIndex,ContentServer_sptr contentStorage)
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::readContentList(%u);Start",contentStorageIndex);

    if (contentStorage == nullptr)
      return;

    if (mShutdownRequested)
      return;

    //mContentInfoList.clear();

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

      int result = contentStorage->getContentList(mSessionId,startFileId,startMessageIndex,50000,contentInfoList);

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

          contentInfo->mProducerId = getNewProducerId(contentStorageIndex,contentInfo->mProducerId);
          contentInfo->mGenerationId = getNewGenerationId(contentStorageIndex,contentInfo->mGenerationId);
          contentInfo->mFileId = getNewFileId(contentStorageIndex,contentInfo->mFileId);
          contentInfo->mSourceId = getNewSourceId(contentStorageIndex,contentInfo->mSourceId);
          contentInfo->mStorageId = contentStorageIndex;

          T::ContentInfo *newContentInfo = contentInfo->duplicate();
          if (mContentInfoList.addContentInfo(newContentInfo) != newContentInfo)
            delete newContentInfo;
        }
      }
    }
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::readContentList(%u);End",contentStorageIndex);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Merge backend: handle a clear event from the given upstream content storage. */

void MergeImplementation::event_clear(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::event_clear(%u);",contentStorageIndex);

    AutoWriteLock lock(&mModificationLock);

    {
      AutoWriteLock cacheLock(&mContentTimeCache_modificationLock);
      mContentTimeCache.clear();
    }

    mEventInfoList.clear();
    mFileInfoList.deleteFileInfoByStorageId(contentStorageIndex);
    mProducerInfoList.deleteProducerInfoListByStorageId(contentStorageIndex);
    mGenerationInfoList.deleteGenerationInfoListByStorageId(contentStorageIndex);
    mGeometryInfoList.deleteGeometryInfoListByStorageId(contentStorageIndex);
    mContentInfoList.deleteContentInfoByStorageId(contentStorageIndex);

    // Switching the search structure
    mContentUpdateTime = time(nullptr) - mContentUpdateInterval;

    addEvent(EventType::STORAGE_CLEAR,contentStorageIndex,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a content server reload event by reimporting from the given storage. */

void MergeImplementation::event_contentServerReload(uint /*contentStorageIndex*/,T::EventInfo& /*eventInfo*/)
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





/*! \brief Merge backend: handle the start of an upstream update cycle. */

void MergeImplementation::event_updateLoopStart(uint contentStorageIndex,T::EventInfo& /*eventInfo*/)
{
  FUNCTION_TRACE
  try
  {
    mContentSources[contentStorageIndex].mHash = mFileInfoList.getHashByStorageId(contentStorageIndex)
        + mProducerInfoList.getHashByStorageId(contentStorageIndex)
        + mGenerationInfoList.getHashByStorageId(contentStorageIndex)
        + mGeometryInfoList.getHashByStorageId(contentStorageIndex)
        + mContentInfoList.getHashByStorageId(contentStorageIndex);

    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::event_updateLoopStart(%u);Hash %zu",contentStorageIndex,mContentSources[contentStorageIndex].mHash);
  }
  catch (...)
  {
    mUpdateInProgress = false;
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle the end of an upstream update cycle. */

void MergeImplementation::event_updateLoopEnd(uint contentStorageIndex,T::EventInfo& /*eventInfo*/)
{
  FUNCTION_TRACE
  try
  {
    std::size_t hash = mFileInfoList.getHashByStorageId(contentStorageIndex)
        + mProducerInfoList.getHashByStorageId(contentStorageIndex)
        + mGenerationInfoList.getHashByStorageId(contentStorageIndex)
        + mGeometryInfoList.getHashByStorageId(contentStorageIndex)
        + mContentInfoList.getHashByStorageId(contentStorageIndex);

    // Content will be swapped if it has changed

    if (hash != mContentSources[contentStorageIndex].mHash)
    {
      PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::event_updateLoopEnd(%u);### Hash changed %zu ###",contentStorageIndex,hash);
      mContentUpdateRequired = true;
    }
    else
    {
      PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::event_updateLoopEnd(%u);Hash not changed %zu",contentStorageIndex,hash);
    }

    mContentSources[contentStorageIndex].mHash = hash;
  }
  catch (...)
  {
    mUpdateInProgress = false;
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a producer-added event from an upstream content storage. */

void MergeImplementation::event_producerAdded(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    T::ProducerId newProducerId = getNewProducerId(contentStorageIndex,eventInfo.mId1);

    T::ProducerInfo *info = mProducerInfoList.getProducerInfoById(newProducerId);
    if (info != nullptr)
      return; // Already in the cache

    T::ProducerInfo producerInfo;
    if (mContentSources[contentStorageIndex].mContentStorage->getProducerInfoById(mSessionId,eventInfo.mId1,producerInfo) == Result::OK)
    {
      producerInfo.mProducerId = newProducerId;
      producerInfo.mSourceId = getNewSourceId(contentStorageIndex,producerInfo.mSourceId);
      producerInfo.mStorageId = contentStorageIndex;
      mProducerInfoList.addProducerInfo(producerInfo.duplicate());

      addEvent(eventInfo.mType,newProducerId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a producer-deleted event from an upstream content storage. */

void MergeImplementation::event_producerDeleted(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    T::ProducerId newProducerId = getNewProducerId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedByProducerId(newProducerId);
    mFileDeleteCounter += mFileInfoList.markDeletedByProducerId(newProducerId);
    mGeometryDeleteCounter += mGeometryInfoList.markDeletedByProducerId(newProducerId);
    mGenerationDeleteCounter += mGenerationInfoList.markDeletedByProducerId(newProducerId);
    mProducerDeleteCounter += mProducerInfoList.markDeletedById(newProducerId);

    addEvent(eventInfo.mType,newProducerId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a producer-updated event from an upstream content storage. */

void MergeImplementation::event_producerUpdated(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    T::ProducerInfo producerInfo;
    T::ProducerId newProducerId = getNewProducerId(contentStorageIndex,eventInfo.mId1);

    if (mContentSources[contentStorageIndex].mContentStorage->getProducerInfoById(mSessionId,eventInfo.mId1,producerInfo) != Result::OK)
      return;

    {
      AutoWriteLock lock(&mModificationLock);
      T::ProducerInfo *info = mProducerInfoList.getProducerInfoById(newProducerId);
      if (info)
      {
        producerInfo.mProducerId = newProducerId;
        producerInfo.mSourceId = getNewSourceId(contentStorageIndex,producerInfo.mSourceId);
        producerInfo.mStorageId = contentStorageIndex;
        *info = producerInfo;

        addEvent(eventInfo.mType,newProducerId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
        return;
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle bulk producer deletion by source id from an upstream content storage. */

void MergeImplementation::event_producerListDeletedBySourceId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    T::SourceId newSourceId = getNewSourceId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedBySourceId(newSourceId);
    mFileDeleteCounter += mFileInfoList.markDeletedBySourceId(newSourceId);
    mGeometryDeleteCounter += mGeometryInfoList.markDeletedBySourceId(newSourceId);
    mGenerationDeleteCounter += mGenerationInfoList.markDeletedBySourceId(newSourceId);
    mProducerDeleteCounter += mProducerInfoList.markDeletedBySourceId(newSourceId);

    addEvent(eventInfo.mType,newSourceId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a generation-added event from an upstream content storage. */

void MergeImplementation::event_generationAdded(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);
    T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,eventInfo.mId1);

    T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoById(newGenerationId);
    if (info != nullptr)
      return; // Already in the cache

    T::GenerationInfo generationInfo;
    if (mContentSources[contentStorageIndex].mContentStorage->getGenerationInfoById(mSessionId,eventInfo.mId1,generationInfo) == Result::OK)
    {
      generationInfo.mGenerationId = newGenerationId;
      generationInfo.mProducerId = getNewSourceId(contentStorageIndex,generationInfo.mProducerId);
      generationInfo.mSourceId = getNewSourceId(contentStorageIndex,generationInfo.mSourceId);
      generationInfo.mStorageId = contentStorageIndex;
      mGenerationInfoList.addGenerationInfo(generationInfo.duplicate());

      addEvent(eventInfo.mType,newGenerationId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a generation-deleted event from an upstream content storage. */

void MergeImplementation::event_generationDeleted(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);
    T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,eventInfo.mId1);

    {
      AutoWriteLock cacheLock(&mContentTimeCache_modificationLock);
      if (mContentTimeCache.find(newGenerationId) != mContentTimeCache.end())
        mContentTimeCache.erase(newGenerationId);
    }

    mContentDeleteCounter += mContentInfoList.markDeletedByGenerationId(newGenerationId);
    mFileDeleteCounter += mFileInfoList.markDeletedByGenerationId(newGenerationId);
    mGeometryDeleteCounter += mGeometryInfoList.markDeletedByGenerationId(newGenerationId);
    mGenerationDeleteCounter += mGenerationInfoList.deleteGenerationInfoById(newGenerationId);

    addEvent(eventInfo.mType,newGenerationId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a generation-updated event from an upstream content storage. */

void MergeImplementation::event_generationUpdated(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,eventInfo.mId1);

    T::GenerationInfo generationInfo;
    if (mContentSources[contentStorageIndex].mContentStorage->getGenerationInfoById(mSessionId,eventInfo.mId1,generationInfo) != Result::OK)
      return;

    {
      AutoWriteLock lock(&mModificationLock);
      T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoById(newGenerationId);
      if (info)
      {
        generationInfo.mGenerationId = newGenerationId;
        generationInfo.mProducerId = getNewProducerId(contentStorageIndex,generationInfo.mProducerId);
        generationInfo.mSourceId = getNewSourceId(contentStorageIndex,generationInfo.mSourceId);
        generationInfo.mStorageId = contentStorageIndex;
        *info = generationInfo;

        addEvent(eventInfo.mType,newGenerationId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a generation status change event from an upstream content storage. */

void MergeImplementation::event_generationStatusChanged(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    {
      AutoWriteLock lock(&mModificationLock);
      T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,eventInfo.mId1);

      T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoById(newGenerationId);
      if (info != nullptr)
        info->mStatus = eventInfo.mId2;

      addEvent(eventInfo.mType,newGenerationId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle bulk generation deletion by producer id from an upstream content storage. */

void MergeImplementation::event_generationListDeletedByProducerId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    T::ProducerId newProducerId = getNewProducerId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.deleteContentInfoByProducerId(newProducerId);
    mFileDeleteCounter += mFileInfoList.deleteFileInfoByProducerId(newProducerId);
    mGeometryDeleteCounter += mGeometryInfoList.deleteGeometryInfoListByProducerId(newProducerId);
    mGenerationDeleteCounter += mGenerationInfoList.deleteGenerationInfoListByProducerId(newProducerId);

    addEvent(eventInfo.mType,newProducerId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle bulk generation deletion by source id from an upstream content storage. */

void MergeImplementation::event_generationListDeletedBySourceId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    T::SourceId newSourceId = getNewSourceId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedBySourceId(newSourceId);
    mFileDeleteCounter += mFileInfoList.markDeletedBySourceId(newSourceId);
    mGeometryDeleteCounter += mGeometryInfoList.markDeletedBySourceId(newSourceId);
    mGenerationDeleteCounter += mGenerationInfoList.markDeletedBySourceId(newSourceId);

    addEvent(eventInfo.mType,newSourceId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a geometry-added event from an upstream content storage. */

void MergeImplementation::event_geometryAdded(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,eventInfo.mId1);
    T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(newGenerationId,eventInfo.mId2,eventInfo.mId3);
    if (info != nullptr)
      return; // Already in the cache

    T::GeometryInfo geometryInfo;
    if (mContentSources[contentStorageIndex].mContentStorage->getGeometryInfoById(mSessionId,eventInfo.mId1,eventInfo.mId2,eventInfo.mId3,geometryInfo) == Result::OK)
    {
      geometryInfo.mGenerationId = getNewGenerationId(contentStorageIndex,geometryInfo.mGenerationId);
      geometryInfo.mProducerId = getNewProducerId(contentStorageIndex,geometryInfo.mProducerId);
      geometryInfo.mSourceId = getNewSourceId(contentStorageIndex,geometryInfo.mSourceId);
      geometryInfo.mStorageId = contentStorageIndex;
      mGeometryInfoList.addGeometryInfo(geometryInfo.duplicate());

      addEvent(eventInfo.mType,newGenerationId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: handle a geometry-deleted event from an upstream content storage. */

void MergeImplementation::event_geometryDeleted(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,eventInfo.mId1);
    mContentDeleteCounter += mContentInfoList.markDeletedByGenerationAndGeometryId(newGenerationId,eventInfo.mId2);
    mGeometryDeleteCounter += mGeometryInfoList.deleteGeometryInfoById(newGenerationId,eventInfo.mId2,eventInfo.mId3);

    addEvent(eventInfo.mType,newGenerationId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: handle a geometry status change event from an upstream content storage. */

void MergeImplementation::event_geometryStatusChanged(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    {
      AutoWriteLock lock(&mModificationLock);
      T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,eventInfo.mId1);
      T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(newGenerationId,eventInfo.mId2,eventInfo.mId3);
      if (info)
      {
        info->mStatus = eventInfo.mFlags;
        addEvent(eventInfo.mType,newGenerationId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
        return;
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: handle a geometry-updated event from an upstream content storage. */

void MergeImplementation::event_geometryUpdated(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    T::GeometryInfo geometryInfo;
    if (mContentSources[contentStorageIndex].mContentStorage->getGeometryInfoById(mSessionId,eventInfo.mId1,eventInfo.mId2,eventInfo.mId3,geometryInfo) != Result::OK)
      return;

    {
      AutoWriteLock lock(&mModificationLock);
      T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,eventInfo.mId1);
      T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(newGenerationId,eventInfo.mId2,eventInfo.mId3);
      if (info)
      {
        geometryInfo.mGenerationId = getNewGenerationId(contentStorageIndex,geometryInfo.mGenerationId);
        geometryInfo.mProducerId = getNewProducerId(contentStorageIndex,geometryInfo.mProducerId);
        geometryInfo.mSourceId = getNewSourceId(contentStorageIndex,geometryInfo.mSourceId);
        geometryInfo.mStorageId = contentStorageIndex;
        *info = geometryInfo;
        addEvent(eventInfo.mType,newGenerationId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
        return;
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: handle bulk geometry deletion by producer id from an upstream content storage. */

void MergeImplementation::event_geometryListDeletedByProducerId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    T::ProducerId newProducerId = getNewProducerId(contentStorageIndex,eventInfo.mId1);
    mGeometryDeleteCounter += mGeometryInfoList.deleteGeometryInfoListByProducerId(newProducerId);

    addEvent(eventInfo.mType,newProducerId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle bulk geometry deletion by generation id from an upstream content storage. */

void MergeImplementation::event_geometryListDeletedByGenerationId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,eventInfo.mId1);
    mGeometryDeleteCounter += mGeometryInfoList.deleteGeometryInfoListByGenerationId(newGenerationId);

    addEvent(eventInfo.mType,newGenerationId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Merge backend: handle bulk geometry deletion by source id from an upstream content storage. */

void MergeImplementation::event_geometryListDeletedBySourceId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    T::SourceId newSourceId = getNewSourceId(contentStorageIndex,eventInfo.mId1);
    mGeometryDeleteCounter += mGeometryInfoList.deleteGeometryInfoListBySourceId(newSourceId);

    addEvent(eventInfo.mType,newSourceId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Adds a content record to the primary content list. If the list has a record of the
    same message that is marked deleted (old content of a file that was registered again), the
    record is reused for the new content. Previously the new content was dropped, so a file that
    was rewritten in place lost its messages. Takes the ownership of contentInfo.
*/

namespace
{
template <typename List>
void addOrReplaceContent(List& list,T::ContentInfo *contentInfo,uint& deleteCounter)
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





/*! \brief Add the content (with the merged ids) into the content list, and its forecast time into the cached forecast times of its generation. */

void MergeImplementation::addMergedContent(T::ContentInfo *contentInfo)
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





/*! \brief Add the file (first line) and the contents (other lines) of the FILE_ADDED event data of the content storage
           that are not yet in the lists, with the merged ids. */

void MergeImplementation::addEventFileAndContents(uint contentStorageIndex,T::FileId newFileId,const std::string& eventData)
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

        if (mFileInfoList.getFileInfoById(newFileId) == nullptr)
        {
          fileInfo->mProducerId = getNewProducerId(contentStorageIndex,fileInfo->mProducerId);
          fileInfo->mGenerationId = getNewGenerationId(contentStorageIndex,fileInfo->mGenerationId);
          fileInfo->mFileId = getNewFileId(contentStorageIndex,fileInfo->mFileId);
          fileInfo->mSourceId = getNewSourceId(contentStorageIndex,fileInfo->mSourceId);
          fileInfo->mStorageId = contentStorageIndex;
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

        T::FileId newContentFileId = getNewFileId(contentStorageIndex,contentInfo->mFileId);
        T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,contentInfo->mGenerationId);
        T::SourceId newSourceId = getNewSourceId(contentStorageIndex,contentInfo->mSourceId);

        if (mContentInfoList.getContentInfoByFileIdAndMessageIndex(newContentFileId,contentInfo->mMessageIndex) == nullptr)
        {
          contentInfo->mProducerId = getNewProducerId(contentStorageIndex,contentInfo->mProducerId);
          contentInfo->mGenerationId = newGenerationId;
          contentInfo->mFileId = newContentFileId;
          contentInfo->mSourceId = newSourceId;
          contentInfo->mStorageId = contentStorageIndex;

          addMergedContent(contentInfo);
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





/*! \brief Add the file of the FILE_ADDED event and its contents (if the event says it has some) from the content storage, with the merged ids. */

void MergeImplementation::addStoredFileAndContents(uint contentStorageIndex,T::FileId newFileId,T::EventInfo& eventInfo)
{
  try
  {
    T::FileInfo fileInfo;

    if (mContentSources[contentStorageIndex].mContentStorage->getFileInfoById(mSessionId,eventInfo.mId1,fileInfo) != Result::OK)
      return;

    T::FileInfo *fInfo = fileInfo.duplicate();
    fInfo->mProducerId = getNewProducerId(contentStorageIndex,fileInfo.mProducerId);
    fInfo->mGenerationId = getNewGenerationId(contentStorageIndex,fileInfo.mGenerationId);
    fInfo->mFileId = newFileId;
    fInfo->mSourceId = getNewSourceId(contentStorageIndex,fileInfo.mSourceId);
    fInfo->mStorageId = contentStorageIndex;
    T::SourceId newSourceId = fInfo->mSourceId;

    // As in the event data path, a file that is already in the list is not added twice
    if (mFileInfoList.getFileInfoById(newFileId) == nullptr)
      mFileInfoList.addFileInfo(fInfo);
    else
      delete fInfo;

    if (eventInfo.mId3 == 0)
      return;

    T::ContentInfoList contentInfoList;
    if (mContentSources[contentStorageIndex].mContentStorage->getContentListByFileId(mSessionId,fileInfo.mFileId,contentInfoList) != Result::OK)
      return;

    uint len = contentInfoList.getLength();
    for (uint c=0; c<len; c++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(c);

      // The lookup does not return deleted contents. A content marked deleted (old content of a file that was
      // registered again) is replaced by the new content in addOrReplaceContent.
      if (info == nullptr  ||  mContentInfoList.getContentInfoByFileIdAndMessageIndex(newFileId,info->mMessageIndex) != nullptr)
        continue;

      T::ContentInfo *cInfo = info->duplicate();
      cInfo->mFileId = newFileId;
      cInfo->mProducerId = getNewProducerId(contentStorageIndex,info->mProducerId);
      cInfo->mGenerationId = getNewGenerationId(contentStorageIndex,info->mGenerationId);
      cInfo->mSourceId = newSourceId;
      cInfo->mStorageId = contentStorageIndex;

      addMergedContent(cInfo);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a file-added event from an upstream content storage. */

void MergeImplementation::event_fileAdded(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  //FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    T::FileId newFileId = getNewFileId(contentStorageIndex,eventInfo.mId1);
    uint len = eventInfo.mEventData.length();

    if (len > 0)
      addEventFileAndContents(contentStorageIndex,newFileId,eventInfo.mEventData);
    else
      addStoredFileAndContents(contentStorageIndex,newFileId,eventInfo);

    addEvent(eventInfo.mType,newFileId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a file-deleted event from an upstream content storage. */

void MergeImplementation::event_fileDeleted(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);
    T::FileId newFileId = getNewFileId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedByFileId(newFileId);
    mFileDeleteCounter += mFileInfoList.markDeletedById(newFileId);

    addEvent(eventInfo.mType,newFileId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a file-updated event from an upstream content storage. */

void MergeImplementation::event_fileUpdated(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);
    T::FileId newFileId = getNewFileId(contentStorageIndex,eventInfo.mId1);

    T::FileInfo fileInfo;
    if (mContentSources[contentStorageIndex].mContentStorage->getFileInfoById(mSessionId,eventInfo.mId1,fileInfo) == Result::OK)
    {
      T::FileInfo *info = mFileInfoList.getFileInfoById(newFileId);
      if (info != nullptr)
      {
        mContentDeleteCounter += mContentInfoList.markDeletedByFileId(newFileId);
        *info = fileInfo;
        info->mProducerId = getNewProducerId(contentStorageIndex,fileInfo.mProducerId);
        info->mGenerationId = getNewGenerationId(contentStorageIndex,fileInfo.mGenerationId);
        info->mSourceId = getNewSourceId(contentStorageIndex,fileInfo.mSourceId);
        info->mStorageId = contentStorageIndex;
        info->mFileId = newFileId;
      }
      else
      {
        T::FileInfo *fInfo = fileInfo.duplicate();
        fInfo->mProducerId = getNewProducerId(contentStorageIndex,fileInfo.mProducerId);
        fInfo->mGenerationId = getNewGenerationId(contentStorageIndex,fileInfo.mGenerationId);
        fInfo->mSourceId = getNewSourceId(contentStorageIndex,fileInfo.mSourceId);
        fInfo->mStorageId = contentStorageIndex;
        fInfo->mFileId = newFileId;
        mFileInfoList.addFileInfo(fInfo);
      }

      T::ContentInfoList contentInfoList;
      if (mContentSources[contentStorageIndex].mContentStorage->getContentListByFileId(mSessionId,fileInfo.mFileId,contentInfoList) == Result::OK)
      {
        uint len = contentInfoList.getLength();
        for (uint c=0; c<len; c++)
        {
          T::ContentInfo *info = contentInfoList.getContentInfoByIndex(c);

          // The old contents of the file were marked deleted above (by the merged file id, which is also the id of
          // the lookup). The lookup does not return deleted contents, and addOrReplaceContent replaces a deleted
          // content by the new content.
          if (info == nullptr  ||  mContentInfoList.getContentInfoByFileIdAndMessageIndex(newFileId,info->mMessageIndex) != nullptr)
            continue;

          T::ContentInfo *cInfo = info->duplicate();
          cInfo->mProducerId = getNewProducerId(contentStorageIndex,fileInfo.mProducerId);
          cInfo->mGenerationId = getNewGenerationId(contentStorageIndex,fileInfo.mGenerationId);
          cInfo->mSourceId = getNewSourceId(contentStorageIndex,fileInfo.mSourceId);
          cInfo->mStorageId = contentStorageIndex;
          cInfo->mFileId = newFileId;

          addOrReplaceContent(mContentInfoList,cInfo,mContentDeleteCounter);
        }
      }
      addEvent(eventInfo.mType,newFileId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle bulk file deletion by producer id from an upstream content storage. */

void MergeImplementation::event_fileListDeletedByProducerId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    T::ProducerId newProducerId = getNewProducerId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedByProducerId(newProducerId);
    mFileDeleteCounter += mFileInfoList.markDeletedByProducerId(newProducerId);

    addEvent(eventInfo.mType,newProducerId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle bulk file deletion by generation id from an upstream content storage. */

void MergeImplementation::event_fileListDeletedByGenerationId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedByGenerationId(newGenerationId);
    mFileDeleteCounter += mFileInfoList.markDeletedByGenerationId(newGenerationId);

    addEvent(eventInfo.mType,newGenerationId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Merge backend: handle bulk file deletion by source id from an upstream content storage. */

void MergeImplementation::event_fileListDeletedBySourceId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    T::SourceId newSourceId = getNewSourceId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedBySourceId(newSourceId);
    mFileDeleteCounter += mFileInfoList.markDeletedBySourceId(newSourceId);

    addEvent(eventInfo.mType,newSourceId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle bulk content deletion by file id from an upstream content storage. */

void MergeImplementation::event_contentListDeletedByFileId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    T::FileId newFileId = getNewFileId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedByFileId(newFileId);

    addEvent(eventInfo.mType,newFileId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle bulk content deletion by producer id from an upstream content storage. */

void MergeImplementation::event_contentListDeletedByProducerId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    T::ProducerId newProducerId = getNewProducerId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedByProducerId(newProducerId);

    addEvent(eventInfo.mType,newProducerId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle bulk content deletion by source id from an upstream content storage. */

void MergeImplementation::event_contentListDeletedBySourceId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    T::SourceId newSourceId = getNewSourceId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedBySourceId(newSourceId);

    addEvent(eventInfo.mType,newSourceId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle bulk content deletion by generation id from an upstream content storage. */

void MergeImplementation::event_contentListDeletedByGenerationId(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedByGenerationId(newGenerationId);

    addEvent(eventInfo.mType,newGenerationId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a content-added event from an upstream content storage. */

void MergeImplementation::event_contentAdded(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    T::FileId newFileId = getNewFileId(contentStorageIndex,eventInfo.mId1);

    {
      AutoReadLock lock(&mModificationLock);
      T::ContentInfo *oInfo = mContentInfoList.getContentInfoByFileIdAndMessageIndex(newFileId,eventInfo.mId2);
      if (oInfo != nullptr  &&  (oInfo->mFlags & T::ContentInfo::Flags::DeletedContent) == 0)
      {
        return;  // The content info is already in the cache.
      }
    }

    T::ContentInfo contentInfo;
    if (eventInfo.mEventData > " ")
      contentInfo.setCsv(eventInfo.mEventData);
    else
    {
      if (mContentSources[contentStorageIndex].mContentStorage->getContentInfo(mSessionId,eventInfo.mId1,eventInfo.mId2,contentInfo) != Result::OK)
        return;
    }

    if (mContentInfoList.getContentInfoByFileIdAndMessageIndex(newFileId,contentInfo.mMessageIndex) == nullptr)
    {
      T::GenerationId newGenerationId = getNewGenerationId(contentStorageIndex,contentInfo.mGenerationId);

      AutoWriteLock cacheLock(&mContentTimeCache_modificationLock);
      auto it = mContentTimeCache.find(newGenerationId);
      if (it != mContentTimeCache.end())
      {
        //if (it->second.find(contentInfo.mForecastTime) == it->second.end())
          it->second.insert(contentInfo.getForecastTime());
      }

      AutoWriteLock lock(&mModificationLock);
      T::ContentInfo *cInfo = contentInfo.duplicate();
      cInfo->mProducerId = getNewProducerId(contentStorageIndex,contentInfo.mProducerId);
      cInfo->mGenerationId = getNewGenerationId(contentStorageIndex,contentInfo.mGenerationId);
      cInfo->mSourceId = getNewSourceId(contentStorageIndex,contentInfo.mSourceId);
      cInfo->mStorageId = contentStorageIndex;
      cInfo->mFileId = newFileId;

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

    addEvent(eventInfo.mType,newFileId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a content-updated event from an upstream content storage. */

void MergeImplementation::event_contentUpdated(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    T::FileId newFileId = getNewFileId(contentStorageIndex,eventInfo.mId1);
   {
      AutoWriteLock lock(&mModificationLock);
      mContentInfoList.deleteContentInfoByFileIdAndMessageIndex(newFileId,eventInfo.mId2);
    }

    event_contentAdded(contentStorageIndex,eventInfo);

    addEvent(eventInfo.mType,newFileId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: handle a content-deleted event from an upstream content storage. */

void MergeImplementation::event_contentDeleted(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);
    T::FileId newFileId = getNewFileId(contentStorageIndex,eventInfo.mId1);

    mContentDeleteCounter += mContentInfoList.markDeletedByFileIdAndMessageIndex(newFileId,eventInfo.mId2);

    addEvent(eventInfo.mType,newFileId,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: dispatch a single event to the appropriate type-specific event handler. */

void MergeImplementation::processEvent(uint contentStorageIndex,T::EventInfo& eventInfo)
{
  //FUNCTION_TRACE
  try
  {
    if (contentStorageIndex >= mContentSources.size() || mContentSources[contentStorageIndex].mContentStorage == nullptr)
      return;

    if (mShutdownRequested)
      return;

    switch (eventInfo.mType)
    {
      case EventType::UNKNOWN:
        break;

      case EventType::CLEAR:
        event_clear(contentStorageIndex,eventInfo);
        break;

      case EventType::UPDATE_LOOP_START:
        event_updateLoopStart(contentStorageIndex,eventInfo);
        break;

      case EventType::UPDATE_LOOP_END:
        event_updateLoopEnd(contentStorageIndex,eventInfo);
        break;

      case EventType::CONTENT_SERVER_RELOAD:
        event_contentServerReload(contentStorageIndex,eventInfo);
        break;

      case EventType::PRODUCER_ADDED:
        event_producerAdded(contentStorageIndex,eventInfo);
        break;

      case EventType::PRODUCER_DELETED:
        event_producerDeleted(contentStorageIndex,eventInfo);
        break;

      case EventType::PRODUCER_UPDATED:
        event_producerUpdated(contentStorageIndex,eventInfo);
        break;

      case EventType::PRODUCER_LIST_DELETED_BY_SOURCE_ID:
        event_producerListDeletedBySourceId(contentStorageIndex,eventInfo);
        break;

      case EventType::GENERATION_ADDED:
        event_generationAdded(contentStorageIndex,eventInfo);
        break;

      case EventType::GENERATION_DELETED:
        event_generationDeleted(contentStorageIndex,eventInfo);
        break;

      case EventType::GENERATION_UPDATED:
        event_generationUpdated(contentStorageIndex,eventInfo);
        break;

      case EventType::GENERATION_STATUS_CHANGED:
        event_generationStatusChanged(contentStorageIndex,eventInfo);
        break;

      case EventType::GENERATION_LIST_DELETED_BY_PRODUCER_ID:
        event_generationListDeletedByProducerId(contentStorageIndex,eventInfo);
        break;

      case EventType::GENERATION_LIST_DELETED_BY_SOURCE_ID:
        event_generationListDeletedBySourceId(contentStorageIndex,eventInfo);
        break;

      case EventType::GEOMETRY_ADDED:
        event_geometryAdded(contentStorageIndex,eventInfo);
        break;

      case EventType::GEOMETRY_DELETED:
        event_geometryDeleted(contentStorageIndex,eventInfo);
        break;

      case EventType::GEOMETRY_UPDATED:
        event_geometryUpdated(contentStorageIndex,eventInfo);
        break;

      case EventType::GEOMETRY_STATUS_CHANGED:
        event_geometryStatusChanged(contentStorageIndex,eventInfo);
        break;

      case EventType::GEOMETRY_LIST_DELETED_BY_PRODUCER_ID:
        event_geometryListDeletedByProducerId(contentStorageIndex,eventInfo);
        break;

      case EventType::GEOMETRY_LIST_DELETED_BY_GENERATION_ID:
        event_geometryListDeletedByGenerationId(contentStorageIndex,eventInfo);
        break;

      case EventType::GEOMETRY_LIST_DELETED_BY_SOURCE_ID:
        event_geometryListDeletedBySourceId(contentStorageIndex,eventInfo);
        break;

      case EventType::FILE_ADDED:
        event_fileAdded(contentStorageIndex,eventInfo);
        break;

      case EventType::FILE_DELETED:
        event_fileDeleted(contentStorageIndex,eventInfo);
        break;

      case EventType::FILE_UPDATED:
        event_fileUpdated(contentStorageIndex,eventInfo);
        break;

      case EventType::FILE_LIST_DELETED_BY_PRODUCER_ID:
        event_fileListDeletedByProducerId(contentStorageIndex,eventInfo);
        break;

      case EventType::FILE_LIST_DELETED_BY_GENERATION_ID:
        event_fileListDeletedByGenerationId(contentStorageIndex,eventInfo);
        break;

      case EventType::FILE_LIST_DELETED_BY_SOURCE_ID:
        event_fileListDeletedBySourceId(contentStorageIndex,eventInfo);
        break;

      case EventType::CONTENT_LIST_DELETED_BY_FILE_ID:
        event_contentListDeletedByFileId(contentStorageIndex,eventInfo);
        break;

      case EventType::CONTENT_LIST_DELETED_BY_PRODUCER_ID:
        event_contentListDeletedByProducerId(contentStorageIndex,eventInfo);
        break;

      case EventType::CONTENT_LIST_DELETED_BY_GENERATION_ID:
        event_contentListDeletedByGenerationId(contentStorageIndex,eventInfo);
        break;

      case EventType::CONTENT_LIST_DELETED_BY_SOURCE_ID:
        event_contentListDeletedBySourceId(contentStorageIndex,eventInfo);
        break;

      case EventType::CONTENT_ADDED:
        event_contentAdded(contentStorageIndex,eventInfo);
        break;

      case EventType::CONTENT_DELETED:
        event_contentDeleted(contentStorageIndex,eventInfo);
        break;

      case EventType::CONTENT_UPDATED:
        event_contentUpdated(contentStorageIndex,eventInfo);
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





/*! \brief Update the content when the update interval has changed or an update was requested, but not more often than every 30 seconds. */

void MergeImplementation::updateContentIfRequired()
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





/*! \brief Reload the data if the content storage has restarted after its last known start (according to the last event). Returns true after a reload. */

bool MergeImplementation::reloadAfterRestart(uint s,const T::EventInfo& eventInfo)
{
  try
  {
    if (mContentSources[s].mContentStorageStartTime > 0 &&  mContentSources[s].mContentStorageStartTime < eventInfo.mServerTime)
    {
      PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::processEvents(%u);Content server restart detected, reload required",s);
      mEventInfoList.clear();
      reloadData();
      mContentSources[s].mContentStorageStartTime = eventInfo.mServerTime;
      mContentUpdateRequired  = true;
      return true;
    }
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Process the events of the content storage (logging failures). Returns false if a shutdown was requested. */

bool MergeImplementation::processEventInfoList(uint s,T::EventInfoList& eventInfoList,uint& ecnt)
{
  try
  {
    T::EventInfo *it = eventInfoList.getFirstEvent();
    while (it != nullptr)
    {
      try
      {
        processEvent(s,*it);
        ecnt++;
      }
      catch (...)
      {
        Fmi::Exception exception(BCP,"Operation failed!",nullptr);
        exception.printError();
      }

      mContentSources[s].mLastProcessedEventId = it->mEventId;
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





/*! \brief Fetch and process the new events of the content storage, adding their number to tlen. Returns false if
           the processing should stop (reload after a restart, a fetch error or a shutdown request). */

bool MergeImplementation::processSourceEvents(uint s,bool eventThread,uint& tlen,uint& ecnt)
{
  try
  {
    T::EventInfo eventInfo;
    eventInfo.mEventId = 0;
    int result = mContentSources[s].mContentStorage->getLastEventInfo(mSessionId,0,eventInfo);
    if ((result == Result::DATA_NOT_FOUND || result == Result::OK)  &&  eventThread  &&  reloadAfterRestart(s,eventInfo))
      return false;

    if (result != Result::OK)
      return true;

    if (eventThread  &&  mContentSources[s].mContentStorageStartTime == 0)
      mContentSources[s].mContentStorageStartTime = eventInfo.mServerTime;

    if (eventInfo.mEventId <= mContentSources[s].mLastProcessedEventId)
      return true;

    // The last processed event is fetched too: it shows whether the source still retains the
    // events after it (see checkEventGap)

    T::EventInfoList eventInfoList;
    result = mContentSources[s].mContentStorage->getEventInfoList(mSessionId,0,std::max(mContentSources[s].mLastProcessedEventId,static_cast<T::EventId>(1)),10000,eventInfoList);
    if (result != 0)
    {
      return false;
    }

    // The source may have restarted or switched to another Redis while the events were fetched:
    // the events of the new source must not be applied to the data of the old one. The batch is
    // applied only if the start time is still the one the data is from; the next round reloads.
    T::EventInfo checkInfo;
    result = mContentSources[s].mContentStorage->getLastEventInfo(mSessionId,0,checkInfo);
    if (result != Result::OK  &&  result != Result::DATA_NOT_FOUND)
      return false;
    if (mContentSources[s].mContentStorageStartTime > 0  &&  checkInfo.mServerTime > mContentSources[s].mContentStorageStartTime)
      return false;

    auto& gap = mContentSources[s].mEventGap;
    if (checkEventGap(eventInfoList,mContentSources[s].mLastProcessedEventId,gap,mEventGapWaitTime,time(nullptr)) == EventGapAction::Reload)
    {
      PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::processEvents(%u);Events %lu.. missing, reload required",s,gap.mMissingEventId);
      mEventInfoList.clear();
      reloadData();
      mContentUpdateRequired  = true;
      return false;
    }

    // Zero after a gap: the missing events are waited for
    uint len = eventInfoList.getLength();
    tlen += len;

    return processEventInfoList(s,eventInfoList,ecnt);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Delete the records that are marked to be deleted from the primary lists. The delete events only mark
           the records, and the marked records are left out when a new search structure is built, so without
           this they would stay allocated for the lifetime of the process (as in the content cache). */

void MergeImplementation::deleteMarkedRecords()
{
  try
  {
    if ((mContentDeleteCounter == 0 && mFileDeleteCounter == 0 && mGenerationDeleteCounter == 0 &&
         mGeometryDeleteCounter == 0 && mProducerDeleteCounter == 0)  ||  mShutdownRequested)
      return;

    AutoWriteLock writeLock(&mModificationLock);

    if (mContentDeleteCounter > 0)
    {
      mContentInfoList.deleteMarkedContent();
      mContentDeleteCounter = 0;
    }

    if (mFileDeleteCounter > 0)
    {
      mFileInfoList.deleteMarkedFiles();
      mFileDeleteCounter = 0;
    }

    if (mGenerationDeleteCounter > 0)
    {
      mGenerationInfoList.deleteMarkedGenerations();
      mGenerationDeleteCounter = 0;
    }

    if (mGeometryDeleteCounter > 0)
    {
      mGeometryInfoList.deleteMarkedGeometries();
      mGeometryDeleteCounter = 0;
    }

    if (mProducerDeleteCounter > 0)
    {
      mProducerInfoList.deleteMarkedProducers();
      mProducerDeleteCounter = 0;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Remove the cached forecast times of the generations that are not in the active search structure. */

void MergeImplementation::removeUnknownGenerationTimes()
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





/*! \brief Merge backend: drain pending events from each upstream content storage and apply them. */

void MergeImplementation::processEvents(bool eventThread)
{
  // FUNCTION_TRACE
  try
  {
    if (mContentSources.empty())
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

    uint slen = mContentSources.size();
    uint ecnt = 0;

    UInt64 startEventId[slen];
    for (uint s=0; s<slen; s++)
    {
      startEventId[s] = mContentSources[s].mLastProcessedEventId;
    }


    uint tlen = 1000;
    while (tlen > 0)
    {
      if (mShutdownRequested)
        return;

      tlen = 0;
      for (uint s=0; s<slen; s++)
      {
        if (mShutdownRequested)
          return;

        if (!processSourceEvents(s,eventThread,tlen,ecnt))
          return;
      }
    }

    if (ecnt > 0)
    {
      std::string buf;
      for (uint s=0; s<slen; s++)
      {
        buf += fmt::format("{:d}:{:d} ",s,mContentSources[s].mLastProcessedEventId-startEventId[s]);
      }

      PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::processEvents();%s",buf.c_str());

      removeUnknownGenerationTimes();
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: main loop of the background thread that processes upstream events. */

void MergeImplementation::eventProcessingThread()
{
  FUNCTION_TRACE
  try
  {
    while (!mShutdownRequested)
    {
      try
      {
        processEvents(true);
        time_usleep(1,0);
      }
      catch (...)
      {
        Fmi::Exception exception(BCP,"Operation failed!",nullptr);
        exception.printError();
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Return true if no files are waited for the local cache and the hashes of the search structure lists
           match the hashes of the current lists. The hashes are logged. */

bool MergeImplementation::isSearchStructureCurrent(SearchStructure& ss)
{
  try
  {
    if (mDebugLog &&  mDebugLog->isEnabled())
    {
      PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::updateContent();Comparing hash values");

      PRINT_DATA(mDebugLog,"  ** Producers    %zu  %zu\n",ss.mProducerInfoList.getHash(),mProducerInfoList.getHash());
      PRINT_DATA(mDebugLog,"  ** Generations  %zu  %zu\n",ss.mGenerationInfoList.getHash(),mGenerationInfoList.getHash());
      PRINT_DATA(mDebugLog,"  ** Geometries   %zu  %zu\n",ss.mGeometryInfoList.getHash(),mGeometryInfoList.getHash());
      PRINT_DATA(mDebugLog,"  ** Files        %zu  %zu\n",ss.mFileInfoList.getHash(),mFileInfoList.getHash());
      PRINT_DATA(mDebugLog,"  ** Content      %zu  %zu\n",ss.mContentInfoList[0].getHash(),mContentInfoList.getHash());
    }
    // The file and content storages count their hash per source, so they are compared with
    // their own hashes from the time the structure was built, not with the hashes of the
    // merged lists of the structure (equal only with one source)
    return mCachedFiles_totalWaitTime == 0 &&
           mSsProducerHash == mProducerInfoList.getHash() &&
           mSsGenerationHash == mGenerationInfoList.getHash() &&
           mSsGeometryHash == mGeometryInfoList.getHash() &&
           mSsFileHash == mFileInfoList.getHash() &&
           mSsContentHash == mContentInfoList.getHash();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Return true if the search structure swap may still wait for the locally cached files (the maximum wait time of the first or of the later swaps is not reached). */

bool MergeImplementation::isCachedFileWaitAllowed()
{
  return (mContentSwapCounter == 0 && mCachedFiles_maxFirstWaitTime > 0 && mCachedFiles_totalWaitTime < mCachedFiles_maxFirstWaitTime) ||
         (mContentSwapCounter > 0 && mCachedFiles_maxWaitTime > 0 && mCachedFiles_totalWaitTime < mCachedFiles_maxWaitTime);
}




/*! \brief Return true if the file should be in the local cache but is not: it is marked for caching, it is not
           deleted soon, its generation is ready and the original file exists. */

bool MergeImplementation::isMissingFromLocalCache(T::FileInfo& fInfo)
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

T::FileInfo* MergeImplementation::getFileMissingFromLocalCache()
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

void MergeImplementation::delayContentSwap(T::FileInfo& file)
{
  try
  {
    T::FileInfo *fInfo = &file;
    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::updateContent();Delaying the search structure swap about %u seconds",mCachedFiles_waitTime);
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

void MergeImplementation::reportExceededCachedFileWait()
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





/*! \brief Update the producer hashes, the generation time ranges and the geometry summaries of the new search
           structure (sharing the unchanged summaries with the previous structure). Returns false if a shutdown
           was requested. */

bool MergeImplementation::updateSearchStructureHashes(SearchStructure& ss,const SearchStructure* previous)
{
  try
  {
    // ### Updating producer hash values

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
        std::size_t contentHash = ss.mContentInfoList[1].getHashByProducerId(producerInfo->mProducerId);

        std::size_t h = 0;
        Fmi::hash_merge(h,generationHash);
        Fmi::hash_merge(h,geometryHash);
        Fmi::hash_merge(h,fileHash);
        Fmi::hash_merge(h,contentHash);

        producerInfo->mHash = h;
      }
    }

    //PRINT_EVENT_LINE(mDebugLog,"** producerHash calculated");


    // ### Updating generation time ranges and geometry summaries

    const T::GeometrySummaryMap* previousSummaries = nullptr;
    if (previous != nullptr)
      previousSummaries = previous->mGeometrySummaries.get();

    auto summaries = T::updateGenerationContentInfo(ss.mContentInfoList[1],ss.mGenerationInfoList,previousSummaries,&mShutdownRequested);
    if (!summaries)
      return false;

    ss.mGeometrySummaries = summaries;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Merge backend: pull the latest content changes from every upstream content storage. */

void MergeImplementation::updateContent()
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

    deleteMarkedRecords();

    auto ssp = activeSearchStructure();
    // We create totally new search structure and replace the the old one.

    if (ssp  &&  isSearchStructureCurrent(*ssp))
    {
      // Nothing has changed. No swapping needed.

      PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::updateContent();No search structure swapping required");
      mContentUpdateTime = time(nullptr);
      return;
    }

    AutoReadLock lock(&mModificationLock);

    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::updateContent();Search structure swapping started");


    if (isCachedFileWaitAllowed())
    {
      // We can swap the search structure only if the locally cached files are ready.

      T::FileInfo *fInfo = getFileMissingFromLocalCache();
      if (fInfo != nullptr)
      {
        delayContentSwap(*fInfo);
        return;
      }
    }

    reportExceededCachedFileWait();

    mCachedFiles_totalWaitTime = 0;

    // The new structure is filled first and published at the end. Readers still using the
    // replaced structure keep it alive through their references.
    auto nptr = std::make_shared<SearchStructure>();

    const std::size_t producerHash = mProducerInfoList.getHash();
    const std::size_t generationHash = mGenerationInfoList.getHash();
    const std::size_t geometryHash = mGeometryInfoList.getHash();
    const std::size_t fileHash = mFileInfoList.getHash();
    const std::size_t contentHash = mContentInfoList.getHash();

    nptr->mProducerInfoList = mProducerInfoList;
    //PRINT_EVENT_LINE(mDebugLog,"** producerList copied");
    nptr->mGenerationInfoList = mGenerationInfoList;
    //PRINT_EVENT_LINE(mDebugLog,"** generationList copied");
    nptr->mGeometryInfoList = mGeometryInfoList;
    //PRINT_EVENT_LINE(mDebugLog,"** geometryList copied");
    mFileInfoList.getFileInfoList(nptr->mFileInfoList);
    //PRINT_EVENT_LINE(mDebugLog,"** fileList copied");
    nptr->mFileInfoListByName.setReleaseObjects(false);
    nptr->mFileInfoListByName = nptr->mFileInfoList;
    //PRINT_EVENT_LINE(mDebugLog,"** fileNameList copied");
    mContentInfoList.getContentInfoList(nptr->mContentInfoList[0]);
   //PRINT_EVENT_LINE(mDebugLog,"** contentList copied");

    nptr->mFileInfoList.sort(T::FileInfo::ComparisonMethod::fileId);
    //PRINT_EVENT_LINE(mDebugLog,"** fileList sorted");
    nptr->mFileInfoListByName.sort(T::FileInfo::ComparisonMethod::fileName);
    //PRINT_EVENT_LINE(mDebugLog,"** fileNameList sorted");

    for (int t=1; t<CONTENT_LIST_COUNT; t++)
    {
      nptr->mContentInfoList[t].setReleaseObjects(false);
      nptr->mContentInfoList[t] = nptr->mContentInfoList[0];
    }
    //PRINT_EVENT_LINE(mDebugLog,"** contentList pointer copied");

    nptr->mContentInfoList[0].sort(T::ContentInfo::ComparisonMethod::file_message);
    //PRINT_EVENT_LINE(mDebugLog,"** contentList 1 sorted");
    nptr->mContentInfoList[1].sort(T::ContentInfo::ComparisonMethod::fmiId_producer_generation_level_time);
    //PRINT_EVENT_LINE(mDebugLog,"** contentList 2 sorted");

    if (!updateSearchStructureHashes(*nptr,ssp.get()))
      return;

    PRINT_EVENT_LINE(mDebugLog,"MergeImplementation::updateContent();Search structure swapping ended");

    {
      std::unique_lock<std::shared_mutex> lock(mSearchStructurePtrLock);
      const uint inactive = (mActiveSearchStructure == 0 ? 1 : 0);
      mSearchStructurePtr[inactive] = nptr;
      mActiveSearchStructure = inactive;
    }

    mSsProducerHash = producerHash;
    mSsGenerationHash = generationHash;
    mSsGeometryHash = geometryHash;
    mSsFileHash = fileHash;
    mSsContentHash = contentHash;

    mContentChangeTime = time(nullptr);
    mContentSwapCounter++;

    mContentUpdateTime = time(nullptr);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


}
}
