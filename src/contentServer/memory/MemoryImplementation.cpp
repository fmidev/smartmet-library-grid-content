#include "MemoryImplementation.h"
#include <macgyver/Exception.h>
#include <macgyver/ThreadName.h>
#include <grid-files/common/AutoWriteLock.h>
#include <grid-files/common/AutoReadLock.h>
#include <grid-files/common/ShowFunction.h>
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/identification/GridDef.h>
#include <macgyver/Hash.h>
#include <boost/thread/thread.hpp>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <utility>
#include <vector>
#include "../definition/ContentInfo.h"
#include "../definition/EventInfo.h"
#include "../definition/FileAndContent.h"
#include "../definition/FileInfo.h"
#include "../definition/ForecastTime.h"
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



/*! \brief Memory backend: thread entry point that invokes syncProcessingThread on the implementation. */

namespace
{
void* MemoryImplementation_syncProcessingThread(void *arg)
{
  try
  {
    Fmi::set_thread_name("cs-mem-sync");
    auto *service = (MemoryImplementation*)arg;
    service->syncProcessingThread();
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



/*! \brief Make the contents of a file and content pair match the file and collect them, with CONTENT_ADDED events
           when contents are added to an existing file without replacing its old contents. */

void collectFileContents(T::FileAndContent& ff,bool existingFile,uint requestFlags,T::ContentInfoList& tmpContentList,T::EventInfoList& tmpEventList)
{
  uint len = ff.mContentInfoList.getLength();
  //printf("-- contentList %u\n",len);
  for (uint t=0; t<len; t++)
  {
    T::ContentInfo *info = ff.mContentInfoList.getContentInfoByIndex(t);
    if (info != nullptr)
    {
      //T::ContentInfo *cInfo = info->duplicate();
      // ### Making sure that content data matches the file data.

      info->mFileId = ff.mFileInfo.mFileId;
      if (info->mFileType == 0)
        info->mFileType = ff.mFileInfo.mFileType;

      info->mProducerId = ff.mFileInfo.mProducerId;
      info->mGenerationId = ff.mFileInfo.mGenerationId;
      info->mFlags = info->mFlags;


      // The caller owns the records of the batch, so the database gets its own copies.
      //mContentInfoList[0].addContentInfo(cInfo);
      tmpContentList.addContentInfo(info->duplicate());

      if (existingFile  &&  (requestFlags & 0x00000001) == 0)
        tmpEventList.addEventInfo(new T::EventInfo(0,0,EventType::CONTENT_ADDED,info->mFileId,info->mMessageIndex,0,0,""));
    }
  }
}
}  // namespace





/*! \brief Memory backend: default constructor initializing counters, lists and flags. */

MemoryImplementation::MemoryImplementation()
{
  FUNCTION_TRACE
  try
  {
    mThread = 0;  // joined in the destructor only if the thread was started
    mImplementationType = Implementation::Memory;
    mStartTime = time(nullptr);

    mContentLoadEnabled = false;
    mContentSaveEnabled = false;
    mContentSyncEnabled = false;
    mContentSaveInterval = 60;
    mEventsEnabled = true;

    mMaxProducerId = 0;
    mMaxGenerationId = 0;
    mMaxFileId = 0;
    mMaxEventId = 0;

    mProducerCount = 1000000000;
    mGenerationCount = 1000000000;
    mGeometryCount = 1000000000;
    mFileCount = 1000000000;
    mContentCount = 1000000000;

    mShutdownRequested = false;
    mUpdateInProgress = false;
    mReloadActivated = false;
    mLastSaveTime = time(nullptr);

    mProducerInfoList.setLockingEnabled(true);
    mGenerationInfoList.setLockingEnabled(true);
    mGeometryInfoList.setLockingEnabled(true);
    mFileInfoList.setComparisonMethod(T::FileInfo::ComparisonMethod::none);
    mFileInfoList.setLockingEnabled(true);

    mFileInfoListByName.setReleaseObjects(false);
    mFileInfoListByName.setComparisonMethod(T::FileInfo::ComparisonMethod::none);
    mFileInfoListByName.setLockingEnabled(true);

    mContentInfoList[0].setComparisonMethod(T::ContentInfo::ComparisonMethod::file_message);
    mContentInfoList[0].setLockingEnabled(true);
    mContentChangeTime = 0;

    for (int t=1; t<CONTENT_LIST_COUNT; t++)
    {
      mContentInfoList[t].setReleaseObjects(false);
      mContentInfoList[t].setLockingEnabled(true);
    }

    mProducerStorage_modificationTime = 0;
    mGenerationStorage_modificationTime = 0;
    mGeometryStorage_modificationTime = 0;
    mFileStorage_modificationTime = 0;
    mContentStorage_modificationTime = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: destructor that requests shutdown and joins the sync thread. */

MemoryImplementation::~MemoryImplementation()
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





/*! \brief Memory backend: configure load/save/sync behaviour and optionally read content from disk. */

void MemoryImplementation::init(bool contentLoadEnabled,bool contentSaveEnabled,bool contentSyncEnabled,bool eventsEnabled,const std::string& contentDir,uint contentSaveInterval)
{
  FUNCTION_TRACE
  try
  {
    mSourceInfo = "memory";

    if (contentSaveEnabled && contentSyncEnabled)
      throw Fmi::Exception(BCP,"Content save and sync cannot be set at the same time!");

    mEventsEnabled = eventsEnabled;

    mContentLoadEnabled = contentLoadEnabled;
    mContentSaveEnabled = contentSaveEnabled;
    mContentSyncEnabled = contentSyncEnabled;

    if (mContentSyncEnabled)
      mContentLoadEnabled = true;

    mContentDir = contentDir;
    mContentSaveInterval = contentSaveInterval;

    readProducerList();
    readGenerationList();
    readGeometryList();
    readFileList();

    mFileInfoListByName = mFileInfoList;

    mFileInfoList.sort(T::FileInfo::ComparisonMethod::fileId);
    mFileInfoListByName.sort(T::FileInfo::ComparisonMethod::fileName);

    readContentList();

    for (int t=1; t<CONTENT_LIST_COUNT; t++)
    {
      mContentInfoList[t] = mContentInfoList[0];
    }

    mContentInfoList[0].sort(T::ContentInfo::ComparisonMethod::file_message);
    mContentInfoList[1].sort(T::ContentInfo::ComparisonMethod::fmiId_producer_generation_level_time);

    mUpdateInProgress = false;

    if (mContentSyncEnabled)
      startSyncProcessing();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Memory backend: request the implementation to stop background processing. */

void MemoryImplementation::shutdown()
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





/*! \brief Memory backend: return true if the given session id is currently valid. */

bool MemoryImplementation::isSessionValid(T::SessionId /*sessionId*/)
{
  FUNCTION_TRACE
  try
  {
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: spawn the background sync processing thread. */

void MemoryImplementation::startSyncProcessing()
{
  FUNCTION_TRACE
  try
  {
    pthread_create(&mThread,nullptr,MemoryImplementation_syncProcessingThread,this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: main loop of the background sync/save processing thread. */

void MemoryImplementation::syncProcessingThread()
{
  FUNCTION_TRACE
  try
  {
    if (!mContentSyncEnabled)
      return;

    char filename[2048];
    time_t delay = 10;
    while (!mShutdownRequested)
    {
      try
      {

        time_t tt = time(nullptr) - delay;

        snprintf(filename,sizeof(filename),"%s/producers.csv",mContentDir.c_str());
        time_t t1 = getFileModificationTime(filename);

        snprintf(filename,sizeof(filename),"%s/generations.csv",mContentDir.c_str());
        time_t t2 = getFileModificationTime(filename);

        snprintf(filename,sizeof(filename),"%s/geometries.csv",mContentDir.c_str());
        time_t t3 = getFileModificationTime(filename);

        snprintf(filename,sizeof(filename),"%s/files.csv",mContentDir.c_str());
        time_t t4 = getFileModificationTime(filename);

        snprintf(filename,sizeof(filename),"%s/content.csv",mContentDir.c_str());
        time_t t5 = getFileModificationTime(filename);

        time_t max = t1;
        max = std::max(t2, max);

        max = std::max(t3, max);

        max = std::max(t4, max);

        max = std::max(t5, max);

        if (max < tt && (mProducerStorage_modificationTime != t1 ||
                         mGenerationStorage_modificationTime != t2 ||
                         mGeometryStorage_modificationTime != t3 ||
                         mFileStorage_modificationTime != t4 ||
                         mContentStorage_modificationTime != t5))
        {
          while (!syncProducerList())  boost::this_thread::sleep(boost::posix_time::seconds(10));
          while (!syncGenerationList()) boost::this_thread::sleep(boost::posix_time::seconds(10));
          while (!syncGeometryList()) boost::this_thread::sleep(boost::posix_time::seconds(10));
          while (!syncFileList()) boost::this_thread::sleep(boost::posix_time::seconds(10));
          while (!syncContentList()) boost::this_thread::sleep(boost::posix_time::seconds(10));
        }
        boost::this_thread::sleep(boost::posix_time::seconds(10));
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





/*! \brief Memory backend: cap the maximum number of retained event entries. */

void MemoryImplementation::setEventListMaxLength(uint maxLength)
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





/*! \brief Memory backend: erase all in-memory data and counters. */

int MemoryImplementation::_clear(T::SessionId sessionId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    mFileInfoListByName.clear();
    mFileInfoList.clear();
    mProducerInfoList.clear();
    mGenerationInfoList.clear();
    mGeometryInfoList.clear();
    mEventInfoList.clear();

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].clear();

    // The caches that follow the event list must clear their content too.

    addEvent(EventType::CLEAR,0,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: reload data from disk storage into memory. */

int MemoryImplementation::_reload(T::SessionId sessionId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    mFileInfoListByName.clear();
    mFileInfoList.clear();
    mProducerInfoList.clear();
    mGenerationInfoList.clear();
    mGeometryInfoList.clear();
    mEventInfoList.clear();

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].clear();

    readProducerList();
    readGenerationList();
    readGeometryList();
    readFileList();

    mFileInfoListByName = mFileInfoList;

    mFileInfoList.sort(T::FileInfo::ComparisonMethod::fileId);
    mFileInfoListByName.sort(T::FileInfo::ComparisonMethod::fileName);

    readContentList();

    for (int t=1; t<CONTENT_LIST_COUNT; t++)
    {
      mContentInfoList[t] = mContentInfoList[0];
    }

    mContentInfoList[0].sort(T::ContentInfo::ComparisonMethod::file_message);
    mContentInfoList[1].sort(T::ContentInfo::ComparisonMethod::fmiId_producer_generation_level_time);

    mUpdateInProgress = false;

    // The events were dropped: the clients must see the reload as a restart and read everything
    mStartTime = std::max(time(nullptr),mStartTime + 1);

   return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return the timestamp of the last content modification. */

int MemoryImplementation::_getContentChangeTime(T::SessionId sessionId,time_t& changeTime)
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





/*! \brief Memory backend: register a new producer record. */

int MemoryImplementation::_addProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *info = mProducerInfoList.getProducerInfoByName(producerInfo.mName);
    if (info != nullptr)
      return Result::PRODUCER_NAME_ALREADY_REGISTERED;

    if (producerInfo.mProducerId == 0)
    {
      mMaxProducerId++;
      producerInfo.mProducerId = mMaxProducerId;
      mProducerInfoList.addProducerInfo(producerInfo.duplicate());
    }
    else
    {
      T::ProducerInfo *info = mProducerInfoList.getProducerInfoById(producerInfo.mProducerId);
      if (info != nullptr)
        return Result::PRODUCER_ID_ALREADY_REGISTERED;

      mMaxProducerId = std::max(producerInfo.mProducerId, mMaxProducerId);
      mProducerInfoList.addProducerInfo(producerInfo.duplicate());
    }

    addEvent(EventType::PRODUCER_ADDED,producerInfo.mProducerId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: update the fields of an existing producer record. */

int MemoryImplementation::_setProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *info = mProducerInfoList.getProducerInfoById(producerInfo.mProducerId);
    if (info == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    T::ProducerInfo *info2 = mProducerInfoList.getProducerInfoByName(producerInfo.mName);
    if (info2 != nullptr && info2->mProducerId != producerInfo.mProducerId)
      return Result::PRODUCER_NAME_ALREADY_REGISTERED;

    *info = producerInfo;

    addEvent(EventType::PRODUCER_UPDATED,producerInfo.mProducerId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete the producer matching the given id along with its dependants. */

int MemoryImplementation::_deleteProducerInfoById(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *info = mProducerInfoList.getProducerInfoById(producerId);
    if (info == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByProducerId(producerId);

    mFileInfoListByName.deleteFileInfoByProducerId(producerId);
    mFileInfoList.deleteFileInfoByProducerId(producerId);

    mGeometryInfoList.deleteGeometryInfoListByProducerId(producerId);
    mGenerationInfoList.deleteGenerationInfoListByProducerId(producerId);

    mProducerInfoList.deleteProducerInfoById(producerId);

    addEvent(EventType::PRODUCER_DELETED,producerId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete the producer matching the given name along with its dependants. */

int MemoryImplementation::_deleteProducerInfoByName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *info = mProducerInfoList.getProducerInfoByName(producerName);
    if (info == nullptr)
      return Result::UNKNOWN_PRODUCER_NAME;

    // The record is freed below, the event needs the id afterwards
    const auto producerId = info->mProducerId;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByProducerId(producerId);

    mFileInfoListByName.deleteFileInfoByProducerId(producerId);
    mFileInfoList.deleteFileInfoByProducerId(producerId);

    mGeometryInfoList.deleteGeometryInfoListByProducerId(producerId);
    mGenerationInfoList.deleteGenerationInfoListByProducerId(producerId);

    mProducerInfoList.deleteProducerInfoById(producerId);

    addEvent(EventType::PRODUCER_DELETED,producerId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every producer originating from the given source. */

int MemoryImplementation::_deleteProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoBySourceId(sourceId);

    mFileInfoListByName.deleteFileInfoBySourceId(sourceId);
    mFileInfoList.deleteFileInfoBySourceId(sourceId);

    mGeometryInfoList.deleteGeometryInfoListBySourceId(sourceId);
    mGenerationInfoList.deleteGenerationInfoListBySourceId(sourceId);

    mProducerInfoList.deleteProducerInfoListBySourceId(sourceId);

    addEvent(EventType::PRODUCER_LIST_DELETED_BY_SOURCE_ID,sourceId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: copy the producer with the given id into the output parameter. */

int MemoryImplementation::_getProducerInfoById(T::SessionId sessionId,T::ProducerId producerId,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *info = mProducerInfoList.getProducerInfoById(producerId);
    if (info == nullptr)
      return Result::DATA_NOT_FOUND;

    updateProducerHashNoLock(info->mProducerId);

    producerInfo = *info;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: copy the producer with the given name into the output parameter. */

int MemoryImplementation::_getProducerInfoByName(T::SessionId sessionId,const std::string& producerName,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *info = mProducerInfoList.getProducerInfoByName(producerName);
    if (info == nullptr)
      return Result::DATA_NOT_FOUND;

    updateProducerHashNoLock(info->mProducerId);

    producerInfo = *info;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return the complete list of producer records. */

int MemoryImplementation::_getProducerInfoList(T::SessionId sessionId,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    producerInfoList.clear();

    uint pLen = mProducerInfoList.getLength();

    for (uint p=0; p<pLen; p++)
    {
      T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByIndex(p);
      if (producerInfo)
        updateProducerHashNoLock(producerInfo->mProducerId);
    }

    producerInfoList = mProducerInfoList;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list producers offering data for the given parameter key. */

int MemoryImplementation::_getProducerInfoListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    producerInfoList.clear();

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

    mContentInfoList[1].getContentInfoListByFmiParameterId(fmiId,-1,-1000000000,1000000000,-2,-2,-2,startTime,endTime,0,contentInfoList);

    std::set<T::ProducerId> producerIdList;
    uint len = contentInfoList.getLength();
    T::ProducerId prevProducerId = 0;
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
      if (prevProducerId != info->mProducerId  &&  producerIdList.find(info->mProducerId) == producerIdList.end())
      {
        prevProducerId = info->mProducerId;
        producerIdList.insert(info->mProducerId);

        updateProducerHashNoLock(info->mProducerId);

        T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(info->mProducerId);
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





/*! \brief Memory backend: list every producer originating from the given source. */

int MemoryImplementation::_getProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    producerInfoList.clear();

    uint pLen = mProducerInfoList.getLength();

    for (uint p=0; p<pLen; p++)
    {
      T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByIndex(p);
      if (producerInfo)
        updateProducerHashNoLock(producerInfo->mProducerId);
    }

    mProducerInfoList.getProducerInfoListBySourceId(sourceId,producerInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return the number of registered producers. */

int MemoryImplementation::_getProducerInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    count = mProducerInfoList.getLength();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: collect all unique producer/geometry name pairs known to the server. */

int MemoryImplementation::_getProducerNameAndGeometryList(T::SessionId sessionId,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    list.clear();

    uint pLen = mProducerInfoList.getLength();

    for (uint p=0; p<pLen; p++)
    {
      T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByIndex(p);

      std::set<T::GeometryId> geometryIdList;

      uint len = mContentInfoList[0].getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *contentInfo = mContentInfoList[0].getContentInfoByIndex(t);
        if (producerInfo->mProducerId == contentInfo->mProducerId  &&  geometryIdList.find(contentInfo->mGeometryId) == geometryIdList.end())
        {
          list.insert(producerInfo->mName + ";" + std::to_string(contentInfo->mGeometryId));
          geometryIdList.insert(contentInfo->mGeometryId);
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





/*! \brief Memory backend: list all distinct parameters across producers translated between key types. */

int MemoryImplementation::_getProducerParameterList(T::SessionId sessionId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    list.clear();

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfoList producerList = mProducerInfoList;
    std::map<T::ProducerId,T::ProducerInfo*> producers;
    uint plen = producerList.getLength();
    for (uint t=0; t<plen; t++)
    {
      auto *prod = producerList.getProducerInfoByIndex(t);
      producers.insert(std::pair<T::ProducerId,T::ProducerInfo*>(prod->mProducerId,prod));
    }


    std::set<std::size_t> tmpList;

    uint len = mContentInfoList[0].getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *contentInfo = mContentInfoList[0].getContentInfoByIndex(t);
      std::string sourceParamKey;
      std::string targetParamKey;
      T::ParamLevelId paramLevelId = contentInfo->mFmiParameterLevelId;

      sourceParamKey = getParameterKeyByType(*contentInfo,sourceParameterKeyType);


      targetParamKey = getParameterKeyByType(*contentInfo,targetParameterKeyType);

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

          auto it = producers.find(contentInfo->mProducerId);
          if (it != producers.end())
          {
            char levelBuf[10];
            snprintf(levelBuf,sizeof(levelBuf),"%06d",contentInfo->mParameterLevel);
            std::string tmp =
                  it->second->mName + ";" +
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





/*! \brief Memory backend: list all distinct parameters offered by the given producer. */

int MemoryImplementation::_getProducerParameterListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    list.clear();

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    std::set<std::size_t> tmpList;

    uint len = mContentInfoList[0].getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *contentInfo = mContentInfoList[0].getContentInfoByIndex(t);
      if (contentInfo->mProducerId == producerId)
      {
        std::string sourceParamKey;
        std::string targetParamKey;
        T::ParamLevelId paramLevelId = contentInfo->mFmiParameterLevelId;

        sourceParamKey = getParameterKeyByType(*contentInfo,sourceParameterKeyType);


        targetParamKey = getParameterKeyByType(*contentInfo,targetParameterKeyType);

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





/*! \brief Memory backend: register a new generation record under an existing producer. */

int MemoryImplementation::_addGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(generationInfo.mProducerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoByName(generationInfo.mName);
    if (info != nullptr)
      return Result::GENERATION_NAME_ALREADY_REGISTERED;

    mMaxGenerationId++;
    generationInfo.mGenerationId = mMaxGenerationId;

    mGenerationInfoList.addGenerationInfo(generationInfo.duplicate());

    addEvent(EventType::GENERATION_ADDED,generationInfo.mGenerationId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: update the fields of an existing generation record. */

int MemoryImplementation::_setGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoById(generationInfo.mGenerationId);
    if (info == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    T::GenerationInfo *gInfo = mGenerationInfoList.getGenerationInfoByName(generationInfo.mName);
    if (gInfo != nullptr && gInfo != info)
      return Result::GENERATION_NAME_ALREADY_REGISTERED;

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(generationInfo.mProducerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    *info = generationInfo;

    addEvent(EventType::GENERATION_UPDATED,generationInfo.mGenerationId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete the generation with the given id and its dependent data. */

int MemoryImplementation::_deleteGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoById(generationId);
    if (info == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    // The record is freed below, the event needs the id afterwards
    const auto deletedGenerationId = info->mGenerationId;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByGenerationId(deletedGenerationId);

    mFileInfoListByName.deleteFileInfoByGenerationId(deletedGenerationId);
    mFileInfoList.deleteFileInfoByGenerationId(deletedGenerationId);

    mGeometryInfoList.deleteGeometryInfoListByGenerationId(deletedGenerationId);

    mGenerationInfoList.deleteGenerationInfoById(deletedGenerationId);

    addEvent(EventType::GENERATION_DELETED,deletedGenerationId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete the generation with the given name and its dependent data. */

int MemoryImplementation::_deleteGenerationInfoByName(T::SessionId sessionId,const std::string& generationName)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoByName(generationName);
    if (info == nullptr)
      return Result::UNKNOWN_GENERATION_NAME;

    // The record is freed below, the event needs the id afterwards
    const auto generationId = info->mGenerationId;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByGenerationId(generationId);

    mFileInfoListByName.deleteFileInfoByGenerationId(generationId);
    mFileInfoList.deleteFileInfoByGenerationId(generationId);

    mGeometryInfoList.deleteGeometryInfoListByGenerationId(generationId);

    mGenerationInfoList.deleteGenerationInfoById(generationId);

    addEvent(EventType::GENERATION_DELETED,generationId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete all generations whose ids appear in the given list. */

int MemoryImplementation::_deleteGenerationInfoListByIdList(T::SessionId sessionId,std::set<T::GenerationId>& generationIdList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByGenerationIdList(generationIdList);

    mFileInfoListByName.deleteFileInfoByGenerationIdList(generationIdList);
    mFileInfoList.deleteFileInfoByGenerationIdList(generationIdList);

    mGeometryInfoList.deleteGeometryInfoListByGenerationIdList(generationIdList);

    for (unsigned long it : generationIdList)
    {
      if (mGenerationInfoList.deleteGenerationInfoById(it))
        addEvent(EventType::GENERATION_DELETED,it,0,0,0);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete all generations belonging to the given producer id. */

int MemoryImplementation::_deleteGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;


    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByProducerId(producerInfo->mProducerId);

    mFileInfoListByName.deleteFileInfoByProducerId(producerInfo->mProducerId);
    mFileInfoList.deleteFileInfoByProducerId(producerInfo->mProducerId);

    mGeometryInfoList.deleteGeometryInfoListByProducerId(producerInfo->mProducerId);
    mGenerationInfoList.deleteGenerationInfoListByProducerId(producerInfo->mProducerId);

    addEvent(EventType::GENERATION_LIST_DELETED_BY_PRODUCER_ID,producerInfo->mProducerId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete all generations belonging to the named producer. */

int MemoryImplementation::_deleteGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_NAME;


    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByProducerId(producerInfo->mProducerId);

    mFileInfoListByName.deleteFileInfoByProducerId(producerInfo->mProducerId);
    mFileInfoList.deleteFileInfoByProducerId(producerInfo->mProducerId);

    mGeometryInfoList.deleteGeometryInfoListByProducerId(producerInfo->mProducerId);

    mGenerationInfoList.deleteGenerationInfoListByProducerId(producerInfo->mProducerId);

    addEvent(EventType::GENERATION_LIST_DELETED_BY_PRODUCER_ID,producerInfo->mProducerId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete all generations originating from the given source. */

int MemoryImplementation::_deleteGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoBySourceId(sourceId);

    mFileInfoListByName.deleteFileInfoBySourceId(sourceId);
    mFileInfoList.deleteFileInfoBySourceId(sourceId);

    mGeometryInfoList.deleteGeometryInfoListBySourceId(sourceId);
    mGenerationInfoList.deleteGenerationInfoListBySourceId(sourceId);

    addEvent(EventType::GENERATION_LIST_DELETED_BY_SOURCE_ID,sourceId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: copy the generation with the given id into the output parameter. */

int MemoryImplementation::_getGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoById(generationId);
    if (info == nullptr)
      return Result::DATA_NOT_FOUND;

    updateProducerHashNoLock(info->mProducerId);

    generationInfo = *info;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: copy the generation with the given name into the output parameter. */

int MemoryImplementation::_getGenerationInfoByName(T::SessionId sessionId,const std::string& generationName,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoByName(generationName);
    if (info == nullptr)
      return Result::DATA_NOT_FOUND;

    updateProducerHashNoLock(info->mProducerId);

    generationInfo = *info;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return the complete list of generations. */

int MemoryImplementation::_getGenerationInfoList(T::SessionId sessionId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    generationInfoList.clear();

    generationInfoList = mGenerationInfoList;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list generations that contain data for the given geometry. */

int MemoryImplementation::_getGenerationInfoListByGeometryId(T::SessionId sessionId,T::GeometryId geometryId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    generationInfoList.clear();

    std::set<T::GenerationId> idList;

    mContentInfoList[0].getGenerationIdListByGeometryId(geometryId,idList);

    for (unsigned long it : idList)
    {
      T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(it);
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





/*! \brief Memory backend: list generations belonging to the given producer id. */

int MemoryImplementation::_getGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    generationInfoList.clear();

    mGenerationInfoList.getGenerationInfoListByProducerId(producerId,generationInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list generations belonging to the named producer. */

int MemoryImplementation::_getGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_NAME;

    generationInfoList.clear();

    mGenerationInfoList.getGenerationInfoListByProducerId(producerInfo->mProducerId,generationInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list generations originating from the given source. */

int MemoryImplementation::_getGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    generationInfoList.clear();

    mGenerationInfoList.getGenerationInfoListBySourceId(sourceId,generationInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return the most recent generation matching the producer and status. */

int MemoryImplementation::_getLastGenerationInfoByProducerIdAndStatus(T::SessionId sessionId,T::ProducerId producerId,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;


    T::GenerationInfo *info = mGenerationInfoList.getLastGenerationInfoByProducerIdAndStatus(producerId,generationStatus);
    if (info == nullptr)
      return Result::DATA_NOT_FOUND;

    generationInfo = *info;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: return the most recent generation matching the named producer and status. */

int MemoryImplementation::_getLastGenerationInfoByProducerNameAndStatus(T::SessionId sessionId,const std::string& producerName,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo *info = mGenerationInfoList.getLastGenerationInfoByProducerIdAndStatus(producerInfo->mProducerId,generationStatus);
    if (info == nullptr)
      return Result::DATA_NOT_FOUND;

    generationInfo = *info;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: return the number of registered generations. */

int MemoryImplementation::_getGenerationInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    count = mGenerationInfoList.getLength();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: change the status of the generation with the given id. */

int MemoryImplementation::_setGenerationInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,uchar status)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    generationInfo->mStatus = status;

    addEvent(EventType::GENERATION_STATUS_CHANGED,generationId,status,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: change the status of the generation with the given name. */

int MemoryImplementation::_setGenerationInfoStatusByName(T::SessionId sessionId,const std::string& generationName,uchar status)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoByName(generationName);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_NAME;

    generationInfo->mStatus = status;

    addEvent(EventType::GENERATION_STATUS_CHANGED,generationInfo->mGenerationId,status,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: register a new geometry record for a generation. */

int MemoryImplementation::_addGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(geometryInfo.mProducerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(geometryInfo.mGenerationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(geometryInfo.mGenerationId,geometryInfo.mGeometryId,geometryInfo.mLevelId);
    if (info != nullptr)
      return Result::GEOMETRY_ALREADY_REGISTERED;

    mGeometryInfoList.addGeometryInfo(geometryInfo.duplicate());

    addEvent(EventType::GEOMETRY_ADDED,geometryInfo.mGenerationId,geometryInfo.mGeometryId,geometryInfo.mLevelId,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete the geometry identified by generation, geometry and level id. */

int MemoryImplementation::_deleteGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(generationId,geometryId,levelId);
    if (info == nullptr)
      return Result::UNKNOWN_GEOMETRY;

    mGeometryInfoList.deleteGeometryInfoById(generationId,geometryId,levelId);

    addEvent(EventType::GEOMETRY_DELETED,generationId,geometryId,levelId,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every geometry attached to the given generation id. */

int MemoryImplementation::_deleteGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    mGeometryInfoList.deleteGeometryInfoListByGenerationId(generationId);

    addEvent(EventType::GEOMETRY_LIST_DELETED_BY_GENERATION_ID,generationId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every geometry belonging to the given producer id. */

int MemoryImplementation::_deleteGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    mGeometryInfoList.deleteGeometryInfoListByProducerId(producerId);

    addEvent(EventType::GEOMETRY_LIST_DELETED_BY_PRODUCER_ID,producerId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: delete every geometry originating from the given source. */

int MemoryImplementation::_deleteGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    mGeometryInfoList.deleteGeometryInfoListBySourceId(sourceId);

    addEvent(EventType::GEOMETRY_LIST_DELETED_BY_SOURCE_ID,sourceId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: copy the geometry identified by generation, geometry and level id. */

int MemoryImplementation::_getGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::GeometryInfo& geometryInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(generationId,geometryId,levelId);
    if (info == nullptr)
      return Result::DATA_NOT_FOUND;

    geometryInfo = *info;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: return the complete list of geometries. */

int MemoryImplementation::_getGeometryInfoList(T::SessionId sessionId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    geometryInfoList.clear();

    geometryInfoList = mGeometryInfoList;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: list every geometry attached to the given generation id. */

int MemoryImplementation::_getGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    geometryInfoList.clear();

    mGeometryInfoList.getGeometryInfoListByGenerationId(generationId,geometryInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list every geometry belonging to the given producer id. */

int MemoryImplementation::_getGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    geometryInfoList.clear();

    mGeometryInfoList.getGeometryInfoListByProducerId(producerId,geometryInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: list every geometry originating from the given source. */

int MemoryImplementation::_getGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    geometryInfoList.clear();

    mGeometryInfoList.getGeometryInfoListBySourceId(sourceId,geometryInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return the number of registered geometry records. */

int MemoryImplementation::_getGeometryInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    count = mGeometryInfoList.getLength();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: update the fields of an existing geometry record. */

int MemoryImplementation::_setGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(geometryInfo.mGenerationId,geometryInfo.mGeometryId,geometryInfo.mLevelId);
    if (info == nullptr)
      return Result::UNKNOWN_GEOMETRY;

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(geometryInfo.mProducerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(geometryInfo.mGenerationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    *info = geometryInfo;

    addEvent(EventType::GEOMETRY_UPDATED,geometryInfo.mGenerationId,geometryInfo.mGeometryId,geometryInfo.mLevelId,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: change the status of a geometry identified by generation, geometry and level id. */

int MemoryImplementation::_setGeometryInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,uchar status)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(generationId,geometryId,levelId);
    if (info == nullptr)
      return Result::UNKNOWN_GEOMETRY;

    if (info->mStatus != status)
    {
      info->mStatus = status;
      addEvent(EventType::GEOMETRY_STATUS_CHANGED,generationId,geometryId,levelId,status);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: register a new file metadata record. */

int MemoryImplementation::_addFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(fileInfo.mProducerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo* generationInfo = mGenerationInfoList.getGenerationInfoById(fileInfo.mGenerationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    if (producerInfo->mProducerId != generationInfo->mProducerId)
      return Result::PRODUCER_AND_GENERATION_DO_NOT_MATCH;

    // ### Checking if the filename already exists in the database.

    T::FileInfo *info = mFileInfoListByName.getFileInfoByName(fileInfo.mName);
    if (info != nullptr)
    {
      // ### File with the same name already exists. Let's return
      // ### the current file-id.

      fileInfo.mFileId = info->mFileId;

      // ### Adding an event to the event list.

      addEvent(EventType::FILE_UPDATED,fileInfo.mFileId,fileInfo.mFileType,0,0);
    }
    else
    {
      // ### Generating a new file-id.

      mMaxFileId++;

      fileInfo.mFileId = mMaxFileId;

      info = fileInfo.duplicate();
      mFileInfoList.addFileInfo(info);
      mFileInfoListByName.addFileInfo(info);

      // ### Adding an event to the event list.

      addEvent(EventType::FILE_ADDED,fileInfo.mFileId,fileInfo.mFileType,0,0);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: update the fields of an existing file metadata record. */

int MemoryImplementation::_setFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::FileInfo *fInfo = mFileInfoList.getFileInfoById(fileInfo.mFileId);
    if (fInfo == nullptr)
      return Result::UNKNOWN_FILE_ID;

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(fileInfo.mProducerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo* generationInfo = mGenerationInfoList.getGenerationInfoById(fileInfo.mGenerationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    if (producerInfo->mProducerId != generationInfo->mProducerId)
      return Result::PRODUCER_AND_GENERATION_DO_NOT_MATCH;

    // ### Checking if the filename already exists in the database.

    T::FileInfo *info = mFileInfoListByName.getFileInfoByName(fileInfo.mName);
    if (info != nullptr  &&  info->mFileId != fileInfo.mFileId)
      return Result::FILE_NAME_ALREADY_REGISTERED;

    if (fInfo->mName != fileInfo.mName)
    {
      mFileInfoListByName.deleteFileInfoByName(fInfo->mName);
      *fInfo = fileInfo;
      mFileInfoListByName.addFileInfo(fInfo);
    }
    else
    {
      *fInfo = fileInfo;
    }

    addEvent(EventType::FILE_UPDATED,fileInfo.mFileId,fileInfo.mFileType,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: register a file together with its associated content records. */

int MemoryImplementation::_addFileInfoWithContentList(T::SessionId sessionId,T::FileInfo& fileInfo,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(fileInfo.mProducerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo* generationInfo = mGenerationInfoList.getGenerationInfoById(fileInfo.mGenerationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    if (producerInfo->mProducerId != generationInfo->mProducerId)
      return Result::PRODUCER_AND_GENERATION_DO_NOT_MATCH;


    // ### Checking if the filename already exists in the database.

    T::FileInfo *info = mFileInfoListByName.getFileInfoByName(fileInfo.mName);
    const bool existingFile = (info != nullptr);
    if (info != nullptr)
    {
      // ### File with the same name already exists. Let's return
      // ### the current file-id.

      fileInfo.mFileId = info->mFileId;

      // ### Deleting old content information.

      for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
        mContentInfoList[t].deleteContentInfoByFileId(fileInfo.mFileId);
    }
    else
    {
      // ### Generating a new file-id.

      mMaxFileId++;

      fileInfo.mFileId = mMaxFileId;

      info = fileInfo.duplicate();
      mFileInfoList.addFileInfo(info);
      mFileInfoListByName.addFileInfo(info);
    }


    // ### Adding the content information into the database.

    uint len = contentInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
      if (info != nullptr)
      {
        T::ContentInfo *cInfo = info->duplicate();
        // ### Making sure that content data matches the file data.

        cInfo->mFileId = fileInfo.mFileId;
        if (cInfo->mFileType == 0)
          cInfo->mFileType = fileInfo.mFileType;
        cInfo->mProducerId = fileInfo.mProducerId;
        cInfo->mGenerationId = fileInfo.mGenerationId;
        cInfo->mFlags = cInfo->mFlags;

        for (auto& t : mContentInfoList)
        {
          t.addContentInfo(cInfo);
        }
      }
    }

    // ### Adding an event to the event list.

    // (Comparing the file id to mMaxFileId reported the update of the most recently added
    // file as FILE_ADDED, which the content caches ignore for a file they already have.)
    // The content count tells the content caches to fetch the content of the file (as in
    // the Redis implementation)
    if (existingFile)
    {
      //printf("-- file update event\n");
      addEvent(EventType::FILE_UPDATED,fileInfo.mFileId,fileInfo.mFileType,len,0);
    }
    else
    {
      addEvent(EventType::FILE_ADDED,fileInfo.mFileId,fileInfo.mFileType,len,0);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: set the file id of a file and content pair to the id of an existing file with the same
           name (marking its old contents deleted if requested), or to a new id adding the file to tmpFileList.
           Returns true for an existing file. */

bool MemoryImplementation::prepareFileOfContent(T::FileAndContent& ff,uint requestFlags,T::FileInfoList& tmpFileList)
{
  FUNCTION_TRACE
  try
  {
    // ### Checking if the filename already exists in the database.

    T::FileInfo *info = mFileInfoListByName.getFileInfoByName(ff.mFileInfo.mName);
    const bool existingFile = (info != nullptr);
    if (info != nullptr)
    {
      //printf("** File exists %s\n",fileInfo.mName.c_str());
      // ### File with the same name already exists. Let's return
      // ### the current file-id.

      ff.mFileInfo.mFileId = info->mFileId;

      // ### Deleting old content information.

      if (requestFlags & 0x00000001)
        mContentInfoList[0].markDeletedByFileId(ff.mFileInfo.mFileId);
    }
    else
    {
      // ### Generating a new file-id.
      //printf("** File added %s\n",fileInfo.mName.c_str());

      mMaxFileId++;

      ff.mFileInfo.mFileId = mMaxFileId;

      info = ff.mFileInfo.duplicate();

      tmpFileList.addFileInfo(info);
      //mFileInfoList.addFileInfo(info);
      //mFileInfoListByName.addFileInfo(info);
    }

    return existingFile;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: bulk register a batch of files together with their content lists. */

int MemoryImplementation::_addFileInfoListWithContent(T::SessionId sessionId,uint requestFlags,std::vector<T::FileAndContent>& fileAndContentList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::FileInfoList tmpFileList;
    tmpFileList.setReleaseObjects(false);

    T::ContentInfoList tmpContentList;
    tmpContentList.setReleaseObjects(false);

    T::EventInfoList tmpEventList;

    for (auto& ff : fileAndContentList)
    {
      T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(ff.mFileInfo.mProducerId);
      if (producerInfo == nullptr)
      {
        tmpFileList.setReleaseObjects(true);
        tmpContentList.setReleaseObjects(true);
        return Result::UNKNOWN_PRODUCER_ID;
      }

      T::GenerationInfo* generationInfo = mGenerationInfoList.getGenerationInfoById(ff.mFileInfo.mGenerationId);
      if (generationInfo == nullptr)
      {
        tmpFileList.setReleaseObjects(true);
        tmpContentList.setReleaseObjects(true);
        return Result::UNKNOWN_GENERATION_ID;
      }

      if (producerInfo->mProducerId != generationInfo->mProducerId)
      {
        tmpFileList.setReleaseObjects(true);
        tmpContentList.setReleaseObjects(true);
        return Result::PRODUCER_AND_GENERATION_DO_NOT_MATCH;
      }


      const bool existingFile = prepareFileOfContent(ff,requestFlags,tmpFileList);


      // ### Adding the content information into the database.

      uint len = ff.mContentInfoList.getLength();
      collectFileContents(ff,existingFile,requestFlags,tmpContentList,tmpEventList);

      // ### Adding an event to the event list.

      // (Comparing the file id to mMaxFileId treated all but the last new file of the batch
      // as existing files, so they got no FILE_ADDED events.)
      if (existingFile)
      {
        //printf("-- file update event\n");
        if (requestFlags & 0x00000001)
          tmpEventList.addEventInfo(new T::EventInfo(0,0,EventType::FILE_UPDATED,ff.mFileInfo.mFileId,ff.mFileInfo.mFileType,0,0,""));
      }
      else
      {
        //printf("-- file add event\n");
        tmpEventList.addEventInfo(new T::EventInfo(0,0,EventType::FILE_ADDED,ff.mFileInfo.mFileId,ff.mFileInfo.mFileType,len,0,""));
      }
    }

    if (requestFlags & 0x00000001)
    {
      for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
        mContentInfoList[t].deleteMarkedContent();
    }

    // The temporary lists contain new objects, which the owning lists (mFileInfoList and
    // mContentInfoList[0]) must take as they are (i.e. without duplicating them), because
    // the other lists point to the same objects.

    mFileInfoList.setReleaseObjects(false);
    mFileInfoList.addFileInfoList(tmpFileList);
    mFileInfoList.setReleaseObjects(true);
    mFileInfoListByName.addFileInfoList(tmpFileList);

    mContentInfoList[0].setReleaseObjects(false);
    mContentInfoList[0].addContentInfoList(tmpContentList);
    mContentInfoList[0].setReleaseObjects(true);

    for (int t=1; t<CONTENT_LIST_COUNT; t++)
    {
      mContentInfoList[t].addContentInfoList(tmpContentList);
    }

    auto *it = tmpEventList.getFirstEvent();
    while (it != nullptr)
    {
      addEvent(it->mType,it->mId1,it->mId2,it->mId3,it->mFlags);
      it = it->nextItem;
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: delete the file with the given id and its content records. */

int MemoryImplementation::_deleteFileInfoById(T::SessionId sessionId,T::FileId fileId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::FileInfo *fileInfo = mFileInfoList.getFileInfoById(fileId);
    if (fileInfo == nullptr)
      return Result::UNKNOWN_FILE_ID;

    auto fType = fileInfo->mFileType;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByFileId(fileInfo->mFileId);

    mFileInfoListByName.deleteFileInfoByName(fileInfo->mName);
    mFileInfoList.deleteFileInfoById(fileId);
    addEvent(EventType::FILE_DELETED,fileId,fType,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete the file with the given name and its content records. */

int MemoryImplementation::_deleteFileInfoByName(T::SessionId sessionId,const std::string& filename)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::FileInfo *fileInfo = mFileInfoList.getFileInfoByName(filename);
    if (fileInfo == nullptr)
      return Result::UNKNOWN_FILE_NAME;

    T::FileInfo fInfo(*fileInfo);

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByFileId(fInfo.mFileId);

    mFileInfoListByName.deleteFileInfoByName(fInfo.mName);
    mFileInfoList.deleteFileInfoById(fInfo.mFileId);

    addEvent(EventType::FILE_DELETED,fInfo.mFileId,fInfo.mFileType,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete files whose forecast time matches any entry in the list. */

int MemoryImplementation::_deleteFileInfoListByForecastTimeList(T::SessionId sessionId,std::vector<T::ForecastTime>& forecastTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;


    AutoWriteLock lock(&mModificationLock);


    for (auto& fTime : forecastTimeList)
    {
      auto forecastTimeUTC = utcTimeToTimeT(fTime.mForecastTime);

      T::ContentInfoList contentInfoList;
      T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(fTime.mGenerationId);
      if (generationInfo != nullptr)
      {
        mContentInfoList[0].getContentInfoListByGenerationAndGeometryId(generationInfo->mProducerId,fTime.mGenerationId,fTime.mGeometryId,0,0,1000000,contentInfoList);
        uint len = contentInfoList.getLength();
        for (uint t=0; t<len; t++)
        {
          T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
          if (info->mForecastType == fTime.mForecastType  &&
              info->mForecastNumber == fTime.mForecastNumber &&
              info->mForecastTimeUTC == forecastTimeUTC)
          {
            // The file is deleted, so all its content must be deleted (not only the content
            // that matches the forecast time).

            mContentInfoList[0].markDeletedByFileId(info->mFileId);

            T::FileInfo *fileInfo = mFileInfoList.getFileInfoById(info->mFileId);
            if (fileInfo != nullptr  &&  (fileInfo->mFlags & T::FileInfo::Flags::DeletedFile) == 0)
            {
              fileInfo->mFlags = fileInfo->mFlags | T::FileInfo::Flags::DeletedFile;
              addEvent(EventType::FILE_DELETED,fileInfo->mFileId,fileInfo->mFileType,0,0);
            }
          }
        }
      }
    }

    mFileInfoListByName.deleteMarkedFiles();
    mFileInfoList.deleteMarkedFiles();

    for (int a=CONTENT_LIST_COUNT-1; a>=0; a--)
      mContentInfoList[a].deleteMarkedContent();

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every file belonging to the given producer id. */

int MemoryImplementation::_deleteFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByProducerId(producerInfo->mProducerId);

    mFileInfoListByName.deleteFileInfoByProducerId(producerInfo->mProducerId);
    mFileInfoList.deleteFileInfoByProducerId(producerInfo->mProducerId);

    addEvent(EventType::FILE_LIST_DELETED_BY_PRODUCER_ID,producerId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every file belonging to the named producer. */

int MemoryImplementation::_deleteFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_NAME;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByProducerId(producerInfo->mProducerId);

    mFileInfoListByName.deleteFileInfoByProducerId(producerInfo->mProducerId);
    mFileInfoList.deleteFileInfoByProducerId(producerInfo->mProducerId);

    addEvent(EventType::FILE_LIST_DELETED_BY_PRODUCER_ID,producerInfo->mProducerId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every file belonging to the given generation id. */

int MemoryImplementation::_deleteFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByGenerationId(generationInfo->mGenerationId);

    mFileInfoListByName.deleteFileInfoByGenerationId(generationInfo->mGenerationId);
    mFileInfoList.deleteFileInfoByGenerationId(generationInfo->mGenerationId);

    addEvent(EventType::FILE_LIST_DELETED_BY_GENERATION_ID,generationInfo->mGenerationId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete files matching the given generation, geometry and forecast key. */

int MemoryImplementation::_deleteFileInfoListByGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ForecastType forecastType,T::ForecastNumber forecastNumber,time_t forecastTime)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;


    T::ContentInfoList contentInfoList;
    mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,forecastTime,forecastTime,contentInfoList);

    // Only the matching content is deleted (as in the other back ends). A file left without
    // content is deleted too (FILE_DELETED), the others report CONTENT_DELETED.

    std::map<T::FileId,std::vector<T::MessageIndex>> deletedContent;
    uint len = contentInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
      if (info->mGeometryId == geometryId  &&  info->mForecastType == forecastType  &&  info->mForecastNumber == forecastNumber)
      {
        mContentInfoList[0].markDeletedByFileIdAndMessageIndex(info->mFileId,info->mMessageIndex);
        deletedContent[info->mFileId].push_back(info->mMessageIndex);
      }
    }

    for (const auto& it : deletedContent)
    {
      T::ContentInfoList fileContent;
      mContentInfoList[0].getContentInfoListByFileId(it.first,fileContent);
      if (fileContent.getLength() > 0)
      {
        for (auto messageIndex : it.second)
          addEvent(EventType::CONTENT_DELETED,it.first,messageIndex,0,0);
      }
      else
      {
        T::FileInfo *fileInfo = mFileInfoList.getFileInfoById(it.first);
        if (fileInfo != nullptr  &&  (fileInfo->mFlags & T::FileInfo::Flags::DeletedFile) == 0)
        {
          fileInfo->mFlags = fileInfo->mFlags | T::FileInfo::Flags::DeletedFile;
          addEvent(EventType::FILE_DELETED,fileInfo->mFileId,fileInfo->mFileType,0,0);
        }
      }
    }

    mFileInfoListByName.deleteMarkedFiles();
    mFileInfoList.deleteMarkedFiles();

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteMarkedContent();

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: delete every file belonging to the named generation. */

int MemoryImplementation::_deleteFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoByName(generationName);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_NAME;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByGenerationId(generationInfo->mGenerationId);

    mFileInfoListByName.deleteFileInfoByGenerationId(generationInfo->mGenerationId);
    mFileInfoList.deleteFileInfoByGenerationId(generationInfo->mGenerationId);

    addEvent(EventType::FILE_LIST_DELETED_BY_GENERATION_ID,generationInfo->mGenerationId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every file originating from the given source. */

int MemoryImplementation::_deleteFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoBySourceId(sourceId);

    mFileInfoListByName.deleteFileInfoBySourceId(sourceId);
    mFileInfoList.deleteFileInfoBySourceId(sourceId);

    addEvent(EventType::FILE_LIST_DELETED_BY_SOURCE_ID,sourceId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every file whose id appears in the given list. */

int MemoryImplementation::_deleteFileInfoListByFileIdList(T::SessionId sessionId,std::set<T::FileId>& fileIdList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    // Only the files that exist are reported as deleted
    std::vector<T::FileId> deletedFiles;
    for (unsigned long it : fileIdList)
    {
      if (mFileInfoList.getFileInfoById(it) != nullptr)
        deletedFiles.emplace_back(it);
    }

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByFileIdList(fileIdList);

    mFileInfoListByName.deleteFileInfoByFileIdList(fileIdList);
    mFileInfoList.deleteFileInfoByFileIdList(fileIdList);

    for (unsigned long it : deletedFiles)
    {
      addEvent(EventType::FILE_DELETED,it,0,0,0);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: copy the file record with the given id into the output parameter. */

int MemoryImplementation::_getFileInfoById(T::SessionId sessionId,T::FileId fileId,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::FileInfo *info = mFileInfoList.getFileInfoById(fileId);
    if (info == nullptr)
      return Result::DATA_NOT_FOUND;

    fileInfo = *info;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: copy the file record with the given name into the output parameter. */

int MemoryImplementation::_getFileInfoByName(T::SessionId sessionId,const std::string& filename,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::FileInfo *info = mFileInfoListByName.getFileInfoByName(filename);
    if (info == nullptr)
      return Result::DATA_NOT_FOUND;

    fileInfo = *info;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return a page of file records starting at the given file id. */

int MemoryImplementation::_getFileInfoList(T::SessionId sessionId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    fileInfoList.clear();

    mFileInfoList.getFileInfoList(startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return file records for every id appearing in the given list. */

int MemoryImplementation::_getFileInfoListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    fileInfoList.clear();

    for (unsigned long & it : fileIdList)
    {
      T::FileInfo *info = mFileInfoList.getFileInfoById(it);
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





/*! \brief Memory backend: return a page of file records belonging to the given producer id. */

int MemoryImplementation::_getFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    fileInfoList.clear();

    mFileInfoList.getFileInfoListByProducerId(producerId,startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return a page of file records belonging to the named producer. */

int MemoryImplementation::_getFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_NAME;

    fileInfoList.clear();

    mFileInfoList.getFileInfoListByProducerId(producerInfo->mProducerId,startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return a page of file records belonging to the given generation id. */

int MemoryImplementation::_getFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    fileInfoList.clear();

    mFileInfoList.getFileInfoListByGenerationId(generationId,startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return a page of file records belonging to the named generation. */

int MemoryImplementation::_getFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoByName(generationName);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_NAME;

    fileInfoList.clear();

    mFileInfoList.getFileInfoListByGenerationId(generationInfo->mGenerationId,startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: return a page of file records originating from the given source. */

int MemoryImplementation::_getFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    fileInfoList.clear();

    mFileInfoList.getFileInfoListBySourceId(sourceId,startFileId,maxRecords,fileInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return the total number of registered file records. */

int MemoryImplementation::_getFileInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    count = mFileInfoList.getLength();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: count the file records belonging to the given producer id. */

int MemoryImplementation::_getFileInfoCountByProducerId(T::SessionId sessionId,T::ProducerId producerId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    count = mFileInfoList.getFileInfoCountByProducerId(producerId);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: count the file records belonging to the given generation id. */

int MemoryImplementation::_getFileInfoCountByGenerationId(T::SessionId sessionId,T::GenerationId generationId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    count = mFileInfoList.getFileInfoCountByGenerationId(generationId);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: count the file records originating from the given source. */

int MemoryImplementation::_getFileInfoCountBySourceId(T::SessionId sessionId,T::SourceId sourceId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    count = mFileInfoList.getFileInfoCountBySourceId(sourceId);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: append an event record to the event log. */

int MemoryImplementation::_addEventInfo(T::SessionId sessionId,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    eventInfo.mEventId = addEvent(eventInfo.mType,eventInfo.mId1,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return the most recent event record visible to the requesting server. */

int MemoryImplementation::_getLastEventInfo(T::SessionId sessionId,uint /*requestingServerId*/,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    eventInfo.mServerTime = mStartTime;

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::EventInfo *lastEvent = mEventInfoList.getLastEvent();
    if (lastEvent == nullptr)
      return Result::DATA_NOT_FOUND;

    eventInfo = *lastEvent;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return a page of event records starting at the given event id. */

int MemoryImplementation::_getEventInfoList(T::SessionId sessionId,uint /*requestingServerId*/,T::EventId startEventId,int maxRecords,T::EventInfoList& eventInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!mEventsEnabled)
      return Result::DATA_NOT_FOUND;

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
            mContentInfoList[0].getContentInfoListByFileId(fileInfo->mFileId,contentInfoList);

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
        T::ContentInfo *contentInfo = mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(eventInfo->mId1,eventInfo->mId2);

        if (contentInfo != nullptr)
        {
          eventInfo->mEventData = contentInfo->getCsv();
        }
        else
        {
         // Content not found
        }
      }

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





/*! \brief Memory backend: return the number of event records in the log. */

int MemoryImplementation::_getEventInfoCount(T::SessionId sessionId,uint& count)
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





/*! \brief Memory backend: register a single content record. */

int MemoryImplementation::_addContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(contentInfo.mProducerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(contentInfo.mGenerationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    T::FileInfo *fileInfo = mFileInfoList.getFileInfoById(contentInfo.mFileId);
    if (fileInfo == nullptr)
      return Result::UNKNOWN_FILE_ID;

    if (producerInfo->mProducerId != generationInfo->mProducerId)
      return Result::PRODUCER_AND_GENERATION_DO_NOT_MATCH;

    if (producerInfo->mProducerId != fileInfo->mProducerId)
      return Result::PRODUCER_AND_FILE_DO_NOT_MATCH;

    if (generationInfo->mGenerationId != fileInfo->mGenerationId)
      return Result::GENERATION_AND_FILE_DO_NOT_MATCH;


    T::ContentInfo *cInfo = mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(contentInfo.mFileId,contentInfo.mMessageIndex);
    if (cInfo != nullptr)
      return Result::CONTENT_ALREADY_EXISTS;

    cInfo = contentInfo.duplicate();
    for (auto& t : mContentInfoList)
    {
      t.addContentInfo(cInfo);
    }

    addEvent(EventType::CONTENT_ADDED,contentInfo.mFileId,contentInfo.mMessageIndex,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: update the fields of an existing content record. */

int MemoryImplementation::_setContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ContentInfo *cInfo = mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(contentInfo.mFileId,contentInfo.mMessageIndex);
    if (cInfo == nullptr)
      return Result::UNKNOWN_CONTENT;

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(contentInfo.mProducerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(contentInfo.mGenerationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    T::FileInfo *fileInfo = mFileInfoList.getFileInfoById(contentInfo.mFileId);
    if (fileInfo == nullptr)
      return Result::UNKNOWN_FILE_ID;

    if (producerInfo->mProducerId != generationInfo->mProducerId)
      return Result::PRODUCER_AND_GENERATION_DO_NOT_MATCH;

    if (producerInfo->mProducerId != fileInfo->mProducerId)
      return Result::PRODUCER_AND_FILE_DO_NOT_MATCH;

    if (generationInfo->mGenerationId != fileInfo->mGenerationId)
      return Result::GENERATION_AND_FILE_DO_NOT_MATCH;

    for (int t=CONTENT_LIST_COUNT-1; t>0; t--)
      mContentInfoList[t].deleteContentInfoByFileIdAndMessageIndex(contentInfo.mFileId,contentInfo.mMessageIndex);

    // The stored record gets the new values; the lists sorted by them are rebuilt below
    *cInfo = contentInfo;

    for (int t=1; t<CONTENT_LIST_COUNT; t++)
    {
      mContentInfoList[t].addContentInfo(cInfo);
    }

    addEvent(EventType::CONTENT_UPDATED,contentInfo.mFileId,contentInfo.mMessageIndex,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: register a batch of content records in one call. */

int MemoryImplementation::_addContentList(T::SessionId sessionId,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ContentInfoList list;
    list.setReleaseObjects(false);
    uint len = contentInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
      T::ContentInfo contentInfo;
      if (mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(info->mFileId,info->mMessageIndex) != nullptr)
      {
        // Content already added
      }
      else
      {
        T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(info->mProducerId);
        if (producerInfo == nullptr)
          return Result::UNKNOWN_PRODUCER_ID;

        T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(info->mGenerationId);
        if (generationInfo == nullptr)
          return Result::UNKNOWN_GENERATION_ID;

        T::FileInfo *fileInfo = mFileInfoList.getFileInfoById(info->mFileId);
        if (fileInfo == nullptr)
          return Result::UNKNOWN_FILE_ID;

        if (producerInfo->mProducerId != generationInfo->mProducerId)
          return Result::PRODUCER_AND_GENERATION_DO_NOT_MATCH;

        if (producerInfo->mProducerId != fileInfo->mProducerId)
          return Result::PRODUCER_AND_FILE_DO_NOT_MATCH;

        if (generationInfo->mGenerationId != fileInfo->mGenerationId)
          return Result::GENERATION_AND_FILE_DO_NOT_MATCH;

        //printf("-- add content %u\n",info->mFileId);

        T::ContentInfo *cInfo = info->duplicate();
        mContentInfoList[0].addContentInfo(cInfo);
        addEvent(EventType::CONTENT_ADDED,info->mFileId,info->mMessageIndex,0,0);
        list.addContentInfo(cInfo);
      }
    }

    for (int t=1; t<CONTENT_LIST_COUNT; t++)
    {
      mContentInfoList[t].addContentInfoList(list);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete the content record identified by file id and message index. */

int MemoryImplementation::_deleteContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ContentInfo *cInfo = mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(fileId,messageIndex);
    if (cInfo == nullptr)
      return Result::UNKNOWN_CONTENT;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByFileIdAndMessageIndex(fileId,messageIndex);


    addEvent(EventType::CONTENT_DELETED,fileId,messageIndex,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every content record belonging to the given file id. */

int MemoryImplementation::_deleteContentListByFileId(T::SessionId sessionId,T::FileId fileId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::FileInfo *fileInfo = mFileInfoList.getFileInfoById(fileId);
    if (fileInfo == nullptr)
      return Result::UNKNOWN_FILE_ID;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByFileId(fileId);

    addEvent(EventType::CONTENT_LIST_DELETED_BY_FILE_ID,fileId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every content record belonging to the named file. */

int MemoryImplementation::_deleteContentListByFileName(T::SessionId sessionId,const std::string& filename)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::FileInfo *fileInfo = mFileInfoList.getFileInfoByName(filename);
    if (fileInfo == nullptr)
      return Result::UNKNOWN_FILE_NAME;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByFileId(fileInfo->mFileId);

    addEvent(EventType::CONTENT_LIST_DELETED_BY_FILE_ID,fileInfo->mFileId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every content record belonging to the given producer id. */

int MemoryImplementation::_deleteContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByProducerId(producerId);

    addEvent(EventType::CONTENT_LIST_DELETED_BY_PRODUCER_ID,producerId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every content record belonging to the named producer. */

int MemoryImplementation::_deleteContentListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_NAME;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByProducerId(producerInfo->mProducerId);

    addEvent(EventType::CONTENT_LIST_DELETED_BY_PRODUCER_ID,producerInfo->mProducerId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every content record belonging to the given generation id. */

int MemoryImplementation::_deleteContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByGenerationId(generationInfo->mGenerationId);

    addEvent(EventType::CONTENT_LIST_DELETED_BY_GENERATION_ID,generationInfo->mGenerationId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every content record belonging to the named generation. */

int MemoryImplementation::_deleteContentListByGenerationName(T::SessionId sessionId,const std::string& generationName)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoByName(generationName);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_NAME;

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoByGenerationId(generationInfo->mGenerationId);

    addEvent(EventType::CONTENT_LIST_DELETED_BY_GENERATION_ID,generationInfo->mGenerationId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete every content record originating from the given source. */

int MemoryImplementation::_deleteContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoWriteLock lock(&mModificationLock);

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      mContentInfoList[t].deleteContentInfoBySourceId(sourceId);

    addEvent(EventType::CONTENT_LIST_DELETED_BY_SOURCE_ID,sourceId,0,0,0);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: copy the content record identified by file id and message index. */

int MemoryImplementation::_getContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ContentInfo *cInfo = mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(fileId,messageIndex);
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





/*! \brief Memory backend: return a page of content records starting at the given file/message position. */

int MemoryImplementation::_getContentList(T::SessionId sessionId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    contentInfoList.clear();

    mContentInfoList[0].getContentInfoList(startFileId,startMessageIndex,maxRecords,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return every content record belonging to the given file id. */

int MemoryImplementation::_getContentListByFileId(T::SessionId sessionId,T::FileId fileId,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    contentInfoList.clear();

    mContentInfoList[0].getContentInfoListByFileId(fileId,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return content records for every file id appearing in the given list. */

int MemoryImplementation::_getContentListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    contentInfoList.clear();

    for (unsigned long & it : fileIdList)
    {
      T::ContentInfoList contentList;
      mContentInfoList[0].getContentInfoListByFileId(it,contentList);
      contentInfoList.addContentInfoList(contentList);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return every content record belonging to the named file. */

int MemoryImplementation::_getContentListByFileName(T::SessionId sessionId,const std::string& filename,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    contentInfoList.clear();

    T::FileInfo *fileInfo = mFileInfoListByName.getFileInfoByName(filename);
    if (fileInfo == nullptr)
      return Result::UNKNOWN_FILE_NAME;

    mContentInfoList[0].getContentInfoListByFileId(fileInfo->mFileId,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return a page of content records belonging to the given producer id. */

int MemoryImplementation::_getContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    contentInfoList.clear();

    mContentInfoList[0].getContentInfoListByProducerId(producerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return a page of content records belonging to the named producer. */

int MemoryImplementation::_getContentListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByName(producerName);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_NAME;

    contentInfoList.clear();

    mContentInfoList[0].getContentInfoListByProducerId(producerInfo->mProducerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return a page of content records belonging to the given generation id. */

int MemoryImplementation::_getContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,uint /*requestFlags*/,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    contentInfoList.clear();

    mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return a page of content records belonging to the named generation. */

int MemoryImplementation::_getContentListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoByName(generationName);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_NAME;

    contentInfoList.clear();

    mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return content records for the given generation within the time range. */

int MemoryImplementation::_getContentListByGenerationIdAndTimeRange(T::SessionId sessionId,T::GenerationId generationId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    contentInfoList.clear();

    mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,startTime,endTime,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return content records for the named generation within the time range. */

int MemoryImplementation::_getContentListByGenerationNameAndTimeRange(T::SessionId sessionId,const std::string& generationName,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoByName(generationName);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_NAME;

    contentInfoList.clear();

    mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,startTime,endTime,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return a page of content records originating from the given source. */

int MemoryImplementation::_getContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    contentInfoList.clear();

    mContentInfoList[0].getContentInfoListBySourceId(sourceId,startFileId,startMessageIndex,maxRecords,contentInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return content records matching the specified parameter and filter criteria. */

int MemoryImplementation::_getContentListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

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

    mContentInfoList[1].getContentInfoListByFmiParameterId(fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return content records matching the parameter filter within a single generation. */

int MemoryImplementation::_getContentListByParameterAndGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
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

    mContentInfoList[1].getContentInfoListByFmiParameterIdAndGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return content records matching the parameter filter within a named generation. */

int MemoryImplementation::_getContentListByParameterAndGenerationName(T::SessionId sessionId,const std::string& generationName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoByName(generationName);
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

    mContentInfoList[1].getContentInfoListByFmiParameterIdAndGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return content records matching the parameter filter within a single producer. */

int MemoryImplementation::_getContentListByParameterAndProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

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


    mContentInfoList[1].getContentInfoListByFmiParameterIdAndProducerId(producerInfo->mProducerId,fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return content records bracketing the requested forecast time for a parameter and generation. */

int MemoryImplementation::_getContentListByParameterGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel level,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t forecastTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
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

    T::ContentInfo *cInfo = mContentInfoList[1].getContentInfoByFmiParameterIdAndGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,fmiId,parameterLevelId,level,forecastType,forecastNumber,geometryId,forecastTime);
    if (cInfo != nullptr)
    {
      contentInfoList.addContentInfo(cInfo->duplicate());
      return Result::OK;
    }
    mContentInfoList[1].getContentInfoListByFmiParameterIdAndGenerationId(generationInfo->mProducerId,generationInfo->mGenerationId,fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentList);
    contentInfoList = contentList;
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return content records matching the parameter filter within a named producer. */

int MemoryImplementation::_getContentListByParameterAndProducerName(T::SessionId sessionId,const std::string& producerName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoByName(producerName);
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

    mContentInfoList[1].getContentInfoListByFmiParameterIdAndProducerId(producerInfo->mProducerId,fmiId,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return content records that reference missing producers, generations or files. */

int MemoryImplementation::_getContentListOfInvalidIntegrity(T::SessionId sessionId,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    contentInfoList.clear();

    uint cLen = mContentInfoList[0].getLength();
    for (uint c=0; c<cLen; c++)
    {
      T::ContentInfo *cInfo = mContentInfoList[0].getContentInfoByIndex(c);
      T::ContentInfo *cError = nullptr;
      if (cInfo != nullptr)
      {
        T::FileInfo *fileInfo = mFileInfoList.getFileInfoById(cInfo->mFileId);
        if (fileInfo == nullptr)
        {
          printf("**** INTEGRITY ERROR : File missing (%lu)! *****\n",cInfo->mFileId);
          cError = cInfo;
        }

        if (cError == nullptr)
        {
          T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(cInfo->mGenerationId);
          if (generationInfo == nullptr)
          {
            printf("**** INTEGRITY ERROR : Generation missing (%lu)! *****\n",cInfo->mGenerationId);
            cError = cInfo;
          }
        }

        if (cError == nullptr)
        {
          T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(cInfo->mProducerId);
          if (producerInfo == nullptr)
          {
            printf("**** INTEGRITY ERROR : Producer missing (%u)! *****\n",cInfo->mProducerId);
            cError = cInfo;
          }
        }

        if (cError != nullptr)
          contentInfoList.addContentInfo(cError->duplicate());
      }
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list distinct geometry ids appearing in content for the given generation. */

int MemoryImplementation::_getContentGeometryIdListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<T::GeometryId>& geometryIdList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    geometryIdList.clear();

    mContentInfoList[0].getContentGeometryIdListByGenerationId(generationInfo->mProducerId,generationId,geometryIdList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list unique parameter descriptors present in content for the given generation. */

int MemoryImplementation::_getContentParamListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ContentInfoList& contentParamList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    contentParamList.clear();

    T::ContentInfoList contentInfoList;
    mContentInfoList[0].getContentInfoListByGenerationId(generationInfo->mProducerId,generationId,0,0,1000000,contentInfoList);
    contentInfoList.sort(T::ContentInfo::ComparisonMethod::fmiName_fmiLevelId_level_starttime_file_message);
    uint len = contentInfoList.getLength();
    T::ContentInfo *prev = nullptr;
    T::ContentInfo *currentInfo = nullptr;
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);

      if (prev == nullptr ||
          info->getFmiParameterName() != prev->getFmiParameterName() ||
          info->mFmiParameterLevelId != prev->mFmiParameterLevelId ||
          info->mParameterLevel != prev->mParameterLevel ||
          info->mForecastType != prev->mForecastType ||
          info->mForecastNumber != prev->mForecastNumber)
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





/*! \brief Memory backend: list distinct parameter keys for a generation using the given key type. */

int MemoryImplementation::_getContentParamKeyListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    paramKeyList.clear();

    mContentInfoList[0].getContentParamKeyListByGenerationId(generationInfo->mProducerId,generationId,parameterKeyType,paramKeyList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list distinct parameter keys for a generation and geometry combination. */

int MemoryImplementation::_getContentParamKeyListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    paramKeyList.clear();

    mContentInfoList[0].getContentParamKeyListByGenerationAndGeometryId(generationInfo->mProducerId,generationId,geometryId,parameterKeyType,paramKeyList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list distinct parameter keys for a generation, geometry and level combination. */

int MemoryImplementation::_getContentParamKeyListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    paramKeyList.clear();

    mContentInfoList[0].getContentParamKeyListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,parameterKeyType,paramKeyList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list distinct forecast times appearing in content for the given generation. */

int MemoryImplementation::_getContentTimeListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    contentTimeList.clear();

    mContentInfoList[0].getForecastTimeListByGenerationId(generationInfo->mProducerId,generationId,contentTimeList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: compute the time range spanned by content for the given producer and generation. */

int MemoryImplementation::_getContentTimeRangeByProducerAndGenerationId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationId generationId,time_t& startTime,time_t& endTime)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    // Computed every time: the range used to be cached in the generation record on the first
    // call (under a read lock), and content added to the generation later was never included
    mContentInfoList[1].getForecastTimeRangeByGenerationId(producerId,generationId,startTime,endTime);

    //mContentInfoList[0].getForecastTimeRangeByGenerationId(producerId,generationId,startTime,endTime);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: compute the time range spanned by content for the given generation. */

int MemoryImplementation::_getContentTimeRangeByGenerationId(T::SessionId sessionId,T::GenerationId generationId,time_t& startTime,time_t& endTime)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    mContentInfoList[0].getForecastTimeRangeByGenerationId(generationInfo->mProducerId,generationId,startTime,endTime);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list forecast times appearing in content for the generation and geometry. */

int MemoryImplementation::_getContentTimeListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    contentTimeList.clear();

    mContentInfoList[0].getForecastTimeListByGenerationAndGeometry(generationInfo->mProducerId,generationId,geometryId,contentTimeList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list distinct levels for the generation, geometry and level id combination. */

int MemoryImplementation::_getContentLevelListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    contentLevelList.clear();

    mContentInfoList[0].getContentLevelListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,contentLevelList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: list levels available for the given parameter within a generation and geometry. */

int MemoryImplementation::_getContentLevelListByParameterGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::string parameterKey,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    contentLevelList.clear();

    mContentInfoList[0].getContentLevelListByParameterGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,parameterKey,levelId,contentLevelList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Memory backend: list forecast times available for the generation, geometry and level id combination. */

int MemoryImplementation::_getContentTimeListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    T::GenerationInfo *generationInfo = mGenerationInfoList.getGenerationInfoById(generationId);
    if (generationInfo == nullptr)
      return Result::UNKNOWN_GENERATION_ID;

    contentTimeList.clear();

    mContentInfoList[0].getForecastTimeListByGenerationGeometryAndLevelId(generationInfo->mProducerId,generationId,geometryId,levelId,contentTimeList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list forecast times appearing in content for the given producer. */

int MemoryImplementation::_getContentTimeListByProducerId(T::SessionId sessionId,T::ProducerId producerId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    contentTimeList.clear();

    mContentInfoList[0].getForecastTimeListByProducerId(producerId,contentTimeList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list unique generation/geometry/forecast-time triplets across all content. */

int MemoryImplementation::_getGenerationIdGeometryIdAndForecastTimeList(T::SessionId sessionId,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    AutoReadLock lock(&mModificationLock);

    list.clear();

    uint len = mContentInfoList[0].getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = mContentInfoList[0].getContentInfoByIndex(t);
      char st[1000];
      snprintf(st,sizeof(st),"%u;%lu;%d;%d;%d;%s;%ld;%ld;",info->mSourceId,info->mGenerationId,info->mGeometryId,info->mForecastType,info->mForecastNumber,info->getForecastTime(),info->mModificationTime,info->mDeletionTime);
      std::string str = st;


      if (list.find(str) == list.end())
        list.insert(str);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return the total number of registered content records. */

int MemoryImplementation::_getContentCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    count = mContentInfoList[0].getLength();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: return a content hash representing the current state of the given producer. */

int MemoryImplementation::_getHashByProducerId(T::SessionId sessionId,T::ProducerId producerId,UInt64 & hash)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return Result::UNKNOWN_PRODUCER_ID;

    hash = updateProducerHashNoLock(producerId);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: recompute the cached hash for the producer assuming the caller holds the lock. */

UInt64 MemoryImplementation::updateProducerHashNoLock(T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    T::ProducerInfo *producerInfo = mProducerInfoList.getProducerInfoById(producerId);
    if (producerInfo == nullptr)
      return 0;

    std::size_t generationHash = mGenerationInfoList.getHashByProducerId(producerId);
    std::size_t geometryHash = mGeometryInfoList.getHashByProducerId(producerId);
    std::size_t fileHash = mFileInfoList.getHashByProducerId(producerId);
    std::size_t contentHash = mContentInfoList[0].getHashByProducerId(producerId);

    std::size_t h = 0;
    Fmi::hash_merge(h,generationHash);
    Fmi::hash_merge(h,geometryHash);
    Fmi::hash_merge(h,fileHash);
    Fmi::hash_merge(h,contentHash);

    producerInfo->mHash = h;
    return h;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: list distinct parameter-level descriptors across all content. */

int MemoryImplementation::_getLevelInfoList(T::SessionId sessionId,T::LevelInfoList& levelInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    levelInfoList.clear();

    mContentInfoList[0].getLevelInfoList(levelInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: helper that appends a typed event to the event log. */

T::EventId MemoryImplementation::addEvent(uint eventType,UInt64 id1,UInt64 id2,UInt64 id3,UInt64 flags)
{
  FUNCTION_TRACE
  try
  {
    // The saving compares the record counts. A change can keep the count (an updated record,
    // a file registered again), so the lists the event belongs to are marked as changed.

    const uint unknownCount = 1000000000;
    if (eventType >= EventType::PRODUCER_ADDED  &&  eventType < EventType::GENERATION_ADDED)
      mProducerCount = unknownCount;
    else
    if (eventType >= EventType::GENERATION_ADDED  &&  eventType < EventType::GEOMETRY_ADDED)
      mGenerationCount = unknownCount;
    else
    if (eventType >= EventType::GEOMETRY_ADDED  &&  eventType < EventType::FILE_ADDED)
      mGeometryCount = unknownCount;
    else
    if (eventType >= EventType::FILE_ADDED  &&  eventType < EventType::CONTENT_ADDED)
    {
      mFileCount = unknownCount;
      mContentCount = unknownCount;
    }
    else
    if (eventType >= EventType::CONTENT_ADDED  &&  eventType < EventType::DELETE_VIRTUAL_CONTENT)
      mContentCount = unknownCount;

    saveData();

    if (!mEventsEnabled)
      return 0;

    mMaxEventId++;
    T::EventId eventId = mMaxEventId;

    auto *eventInfo = new T::EventInfo(mStartTime,eventId,eventType,id1,id2,id3,flags,"");
    mEventInfoList.addEventInfo(eventInfo);

    return eventId;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Memory backend: load the producer list from disk storage into memory. */

void MemoryImplementation::readProducerList()
{
  FUNCTION_TRACE
  try
  {
    mProducerInfoList.clear();

    if (!mContentLoadEnabled)
      return;

    char filename[2048];

    snprintf(filename,sizeof(filename),"%s/producers.csv",mContentDir.c_str());
    FILE *file = fopen(filename,"re");
    if (file == nullptr)
      return;

    char st[1000];

    while (fgets(st,1000,file) != nullptr)
    {
      if (st[0] != '#')
      {
        char *p = strstr(st,"\n");
        if (p != nullptr)
          *p = '\0';

        auto *rec = new T::ProducerInfo();
        rec->setCsv(st);

        mMaxProducerId = std::max(rec->mProducerId, mMaxProducerId);

        mProducerInfoList.addProducerInfo(rec);

      }
    }
    (void)fclose(file);

    mProducerStorage_modificationTime = getFileModificationTime(filename);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: load the generation list from disk storage into memory. */

void MemoryImplementation::readGenerationList()
{
  FUNCTION_TRACE
  try
  {
    mGenerationInfoList.clear();

    if (!mContentLoadEnabled)
      return;

    char filename[2048];

    snprintf(filename,sizeof(filename),"%s/generations.csv",mContentDir.c_str());
    FILE *file = fopen(filename,"re");
    if (file == nullptr)
      return;

    char st[1000];

    while (fgets(st,1000,file) != nullptr)
    {
      if (st[0] != '#')
      {
        char *p = strstr(st,"\n");
        if (p != nullptr)
          *p = '\0';

        auto *rec = new T::GenerationInfo();
        rec->setCsv(st);

        mMaxGenerationId = std::max(rec->mGenerationId, mMaxGenerationId);

        mGenerationInfoList.addGenerationInfo(rec);
      }
    }
    (void)fclose(file);
    mGenerationStorage_modificationTime = getFileModificationTime(filename);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: load the geometry list from disk storage into memory. */

void MemoryImplementation::readGeometryList()
{
  FUNCTION_TRACE
  try
  {
    // (This used to clear mGenerationInfoList, so every load from the content directory lost
    // all generations and a "file" content source served no data)
    mGeometryInfoList.clear();

    if (!mContentLoadEnabled)
      return;

    char filename[2048];

    snprintf(filename,sizeof(filename),"%s/geometries.csv",mContentDir.c_str());
    FILE *file = fopen(filename,"re");
    if (file == nullptr)
      return;

    char st[1000];

    while (fgets(st,1000,file) != nullptr)
    {
      if (st[0] != '#')
      {
        char *p = strstr(st,"\n");
        if (p != nullptr)
          *p = '\0';

        auto *rec = new T::GeometryInfo();
        rec->setCsv(st);

        mGeometryInfoList.addGeometryInfo(rec);
      }
    }
    (void)fclose(file);
    mGeometryStorage_modificationTime = getFileModificationTime(filename);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: load the file list from disk storage into memory. */

void MemoryImplementation::readFileList()
{
  FUNCTION_TRACE
  FILE *file = nullptr;
  try
  {
    mFileInfoList.clear();

    if (!mContentLoadEnabled)
      return;

    char filename[2048];

    snprintf(filename,sizeof(filename),"%s/files.csv",mContentDir.c_str());
    file = fopen(filename,"re");
    if (file == nullptr)
      return;

    char st[1000];

    while (fgets(st,1000,file) != nullptr)
    {
      // Lets the Reactor interrupt a long initial load when the server shuts down during init
      boost::this_thread::interruption_point();

      if (st[0] != '#')
      {
        char *p = strstr(st,"\n");
        if (p != nullptr)
          *p = '\0';

        auto *rec = new T::FileInfo();
        rec->setCsv(st);

        mMaxFileId = std::max(rec->mFileId, mMaxFileId);

        mFileInfoList.addFileInfo(rec);
      }
    }
    (void)fclose(file);
    file = nullptr;
    mFileStorage_modificationTime = getFileModificationTime(filename);
  }
  catch (...)
  {
    if (file != nullptr)
      fclose(file);

    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: load the content list from disk storage into memory. */

void MemoryImplementation::readContentList()
{
  FUNCTION_TRACE
  FILE *file = nullptr;
  try
  {
    mContentInfoList[0].clear();

    if (!mContentLoadEnabled)
      return;

    char filename[2048];

    snprintf(filename,sizeof(filename),"%s/content.csv",mContentDir.c_str());
    file = fopen(filename,"re");
    if (file == nullptr)
      return;

    char st[1000];

    while (fgets(st,1000,file) != nullptr)
    {
      // Lets the Reactor interrupt a long initial load when the server shuts down during init
      boost::this_thread::interruption_point();

      if (st[0] != '#')
      {
        char *p = strstr(st,"\n");
        if (p != nullptr)
          *p = '\0';

        auto *rec = new T::ContentInfo();
        rec->setCsv(st);
        mContentInfoList[0].addContentInfo(rec);
      }
    }
    (void)fclose(file);
    file = nullptr;
    mContentStorage_modificationTime = getFileModificationTime(filename);
  }
  catch (...)
  {
    if (file != nullptr)
      fclose(file);

    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: persist the in-memory state back to disk storage. */

void MemoryImplementation::saveData()
{
  FUNCTION_TRACE
  try
  {
    if (mContentSaveEnabled)
    {
      if ((time(nullptr)-mLastSaveTime) >= mContentSaveInterval)
      {
        mLastSaveTime = time(nullptr);

        if (mProducerCount != mProducerInfoList.getLength())
          mProducerInfoList.writeToFile(mContentDir + "/producers.csv");

        if (mGenerationCount != mGenerationInfoList.getLength())
        {
          std::string filename = mContentDir + "/generations.csv";
          mGenerationInfoList.writeToFile(filename);
        }

        if (mGeometryCount != mGeometryInfoList.getLength())
        {
          std::string filename = mContentDir + "/geometries.csv";
          mGeometryInfoList.writeToFile(filename);
        }

        if (mFileCount != mFileInfoList.getLength())
          mFileInfoList.writeToFile(mContentDir + "/files.csv");

        if (mContentCount != mContentInfoList[0].getLength())
          mContentInfoList[0].writeToFile(mContentDir + "/content.csv");

        mProducerCount = mProducerInfoList.getLength();
        mGenerationCount = mGenerationInfoList.getLength();
        mGeometryCount = mGeometryInfoList.getLength();
        mFileCount = mFileInfoList.getLength();
        mContentCount = mContentInfoList[0].getLength();
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: reconcile the in-memory producer list with the persisted storage. */

bool MemoryImplementation::syncProducerList()
{
  FUNCTION_TRACE
  try
  {
    if (!mContentSyncEnabled)
      return true;

    AutoWriteLock lock(&mModificationLock);

    uint len = mProducerInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ProducerInfo *info = mProducerInfoList.getProducerInfoByIndex(t);
      info->mFlags = info->mFlags & 0x7FFFFFFF;
    }

    char filename[2048];
    snprintf(filename,sizeof(filename),"%s/producers.csv",mContentDir.c_str());
    FILE *file = fopen(filename,"re");
    if (file == nullptr)
      return true;

    char st[1000];

    while (fgets(st,1000,file) != nullptr)
    {
      if (st[0] != '#')
      {
        char *p = strstr(st,"\n");
        if (p != nullptr)
          *p = '\0';

        auto *rec = new T::ProducerInfo();
        rec->setCsv(st);

        mMaxProducerId = std::max(rec->mProducerId, mMaxProducerId);

        T::ProducerInfo *info = mProducerInfoList.getProducerInfoById(rec->mProducerId);
        if (info != nullptr)
        {
          info->mFlags = info->mFlags | 0x80000000;
          delete rec;
        }
        else
        {
          rec->mFlags = rec->mFlags | 0x80000000;
          mProducerInfoList.addProducerInfo(rec);
          addEvent(EventType::PRODUCER_ADDED,rec->mProducerId,0,0,0);
        }
      }
    }
    (void)fclose(file);

    std::vector<T::ProducerId> idList;
    len = mProducerInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ProducerInfo *info = mProducerInfoList.getProducerInfoByIndex(t);
      if ((info->mFlags &  0x80000000) == 0)
      {
        // The producer is not in the csv-file anymore. We should delete it.
        idList.emplace_back(info->mProducerId);
      }
      info->mFlags = info->mFlags & 0x7FFFFFFF;
    }

    int count = 0;
    for (unsigned int & it : idList)
    {
      mProducerInfoList.deleteProducerInfoById(it);
      mGenerationInfoList.deleteGenerationInfoListByProducerId(it);
      mFileInfoListByName.deleteFileInfoByProducerId(it);
      mFileInfoList.deleteFileInfoByProducerId(it);
      count += mContentInfoList[0].markDeletedByProducerId(it);
      addEvent(EventType::PRODUCER_DELETED,it,0,0,0);
    }

    if (count > 0)
    {
      for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      {
        mContentInfoList[t].deleteMarkedContent();
      }
    }

    mProducerStorage_modificationTime = getFileModificationTime(filename);
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: add or mark the generation of one line of the generations csv-file. */

void MemoryImplementation::syncGenerationCsvLine(char *st)
{
  FUNCTION_TRACE
  try
  {
    char *p = strstr(st,"\n");
    if (p != nullptr)
      *p = '\0';

    auto *rec = new T::GenerationInfo();
    rec->setCsv(st);

    mMaxGenerationId = std::max(rec->mGenerationId, mMaxGenerationId);

    T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoById(rec->mGenerationId);
    if (info != nullptr)
    {
      info->mFlags = info->mFlags | 0x80000000;
      delete rec;
    }
    else
    {
      T::ProducerInfo *pInfo = mProducerInfoList.getProducerInfoById(rec->mProducerId);
      if (pInfo != nullptr)
      {
        rec->mFlags = rec->mFlags | 0x80000000;
        mGenerationInfoList.addGenerationInfo(rec);
        addEvent(EventType::GENERATION_ADDED,rec->mGenerationId,0,0,0);
      }
      else
      {
        // Invalid producer
        delete rec;
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete the generations that were not marked as found in the csv-file. */

void MemoryImplementation::deleteUnsyncedGenerations()
{
  FUNCTION_TRACE
  try
  {
    std::vector<T::GenerationId> idList;
    uint len = mGenerationInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoByIndex(t);
      if ((info->mFlags &  0x80000000) == 0)
      {
        // The generation is not in the csv-file anymore. We should delete it.
        idList.emplace_back(info->mGenerationId);
      }
      info->mFlags = info->mFlags & 0x7FFFFFFF;
    }

    int count = 0;
    for (unsigned long & it : idList)
    {
      mGenerationInfoList.deleteGenerationInfoById(it);
      mFileInfoListByName.deleteFileInfoByGenerationId(it);
      mFileInfoList.deleteFileInfoByGenerationId(it);
      count += mContentInfoList[0].markDeletedByGenerationId(it);
      addEvent(EventType::GENERATION_DELETED,it,0,0,0);
    }

    if (count > 0)
    {
      for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      {
        mContentInfoList[t].deleteMarkedContent();
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: reconcile the in-memory generation list with the persisted storage. */

bool MemoryImplementation::syncGenerationList()
{
  FUNCTION_TRACE
  try
  {
    if (!mContentSyncEnabled)
      return true;

    AutoWriteLock lock(&mModificationLock);

    uint len = mGenerationInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::GenerationInfo *info = mGenerationInfoList.getGenerationInfoByIndex(t);
      info->mFlags = info->mFlags & 0x7FFFFFFF;
    }

    char filename[2048];
    snprintf(filename,sizeof(filename),"%s/generations.csv",mContentDir.c_str());
    FILE *file = fopen(filename,"re");
    if (file == nullptr)
      return true;

    char st[1000];

    while (fgets(st,1000,file) != nullptr)
    {
      if (st[0] != '#')
      {
        syncGenerationCsvLine(st);
      }
    }
    (void)fclose(file);

    deleteUnsyncedGenerations();

    mGenerationStorage_modificationTime = getFileModificationTime(filename);
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: reconcile the in-memory geometry list with the persisted storage. */

bool MemoryImplementation::syncGeometryList()
{
  FUNCTION_TRACE
  try
  {
    if (!mContentSyncEnabled)
      return true;

    AutoWriteLock lock(&mModificationLock);

    uint len = mGeometryInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoByIndex(t);
      info->mFlags = info->mFlags & 0x7FFFFFFF;
    }

    char filename[2048];
    snprintf(filename,sizeof(filename),"%s/geometries.csv",mContentDir.c_str());
    FILE *file = fopen(filename,"re");
    if (file == nullptr)
      return true;

    char st[1000];

    while (fgets(st,1000,file) != nullptr)
    {
      if (st[0] != '#')
      {
        char *p = strstr(st,"\n");
        if (p != nullptr)
          *p = '\0';

        auto *rec = new T::GeometryInfo();
        rec->setCsv(st);

        T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoById(rec->mGenerationId,rec->mGeometryId,rec->mLevelId);
        if (info != nullptr)
        {
          info->mFlags = info->mFlags | 0x80000000;
          delete rec;
        }
        else
        {
          T::GenerationInfo *gInfo = mGenerationInfoList.getGenerationInfoById(rec->mGenerationId);
          if (gInfo != nullptr)
          {
            rec->mFlags = rec->mFlags | 0x80000000;
            mGeometryInfoList.addGeometryInfo(rec);
            addEvent(EventType::GEOMETRY_ADDED,rec->mGenerationId,rec->mGeometryId,rec->mLevelId,0);
          }
          else
          {
            // Invalid producer
            delete rec;
          }
        }
      }
    }
    (void)fclose(file);

    std::vector<T::GeometryInfo> idList;
    len = mGeometryInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::GeometryInfo *info = mGeometryInfoList.getGeometryInfoByIndex(t);
      if ((info->mFlags &  0x80000000) == 0)
      {
        // The generation is not in the csv-file anymore. We should delete it.
        idList.emplace_back(*info);
      }
      info->mFlags = info->mFlags & 0x7FFFFFFF;
    }

    for (auto& it : idList)
    {
      mGeometryInfoList.deleteGeometryInfoById(it.mGenerationId,it.mGeometryId,it.mLevelId);
      addEvent(EventType::GEOMETRY_DELETED,it.mGenerationId,it.mGeometryId,it.mLevelId,0);
    }

    mGeometryStorage_modificationTime = getFileModificationTime(filename);
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: add or mark the file of one line of the files csv-file. Returns false when too many events were added. */

bool MemoryImplementation::syncFileCsvLine(char *st,T::EventId startEventId,uint maxLen)
{
  FUNCTION_TRACE
  try
  {
    char *p = strstr(st,"\n");
    if (p != nullptr)
      *p = '\0';

    auto *rec = new T::FileInfo();
    rec->setCsv(st);

    mMaxFileId = std::max(rec->mFileId, mMaxFileId);

    T::FileInfo *info = mFileInfoList.getFileInfoById(rec->mFileId);
    if (info != nullptr)
    {
      info->mFlags = info->mFlags | 0x80000000;
      delete rec;
      return true;
    }

    T::GenerationInfo *gInfo = mGenerationInfoList.getGenerationInfoById(rec->mGenerationId);
    if (gInfo == nullptr)
    {
      // Invalid generation

      delete rec;
      return true;
    }

    rec->mFlags = rec->mFlags | 0x80000000;
    mFileInfoList.addFileInfo(rec);
    mFileInfoListByName.addFileInfo(rec);
    addEvent(EventType::FILE_ADDED,rec->mFileId,rec->mFileType,0,0);

    return (mMaxEventId - startEventId) <= maxLen;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete the files that were not marked as found in the csv-file. Returns false when too many events were added. */

bool MemoryImplementation::deleteUnsyncedFiles(T::EventId startEventId,uint maxLen)
{
  FUNCTION_TRACE
  try
  {
    std::vector<T::FileId> idList;
    std::vector<std::string> nameList;
    uint len = mFileInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::FileInfo *info = mFileInfoList.getFileInfoByIndex(t);
      if ((info->mFlags &  0x80000000) == 0)
      {
        // The file is not in the csv-file anymore. We should delete it.
        idList.emplace_back(info->mFileId);
        nameList.emplace_back(info->mName);
      }
      info->mFlags = info->mFlags & 0x7FFFFFFF;
    }

    for (auto& name : nameList)
      mFileInfoListByName.deleteFileInfoByName(name);

    int count = 0;
    bool complete = true;
    for (unsigned long & it : idList)
    {
      mFileInfoList.deleteFileInfoById(it);
      count += mContentInfoList[0].markDeletedByFileId(it);
      addEvent(EventType::FILE_DELETED,it,0,0,0);
      if ((mMaxEventId - startEventId) > maxLen)
      {
        complete = false;
        break;
      }
    }

    if (count > 0)
    {
      for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
      {
        mContentInfoList[t].deleteMarkedContent();
      }
    }
    return complete;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: reconcile the in-memory file list with the persisted storage. */

bool MemoryImplementation::syncFileList()
{
  FUNCTION_TRACE
  try
  {
    if (!mContentSyncEnabled)
      return true;

    AutoWriteLock lock(&mModificationLock);

    T::EventId startEventId = mMaxEventId;
    uint maxLen = 1000000000;
    if (mEventsEnabled)
      maxLen = 3*mEventInfoList.getMaxLength() / 4;

    uint len = mFileInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::FileInfo *info = mFileInfoList.getFileInfoByIndex(t);
      info->mFlags = info->mFlags & 0x7FFFFFFF;
    }

    char filename[2048];
    snprintf(filename,sizeof(filename),"%s/files.csv",mContentDir.c_str());
    FILE *file = fopen(filename,"re");
    if (file == nullptr)
      return true;

    char st[1000];

    while (fgets(st,1000,file) != nullptr)
    {
      if (st[0] != '#'  &&  !syncFileCsvLine(st,startEventId,maxLen))
      {
        (void)fclose(file);
        return false;
      }
    }
    (void)fclose(file);

    if (!deleteUnsyncedFiles(startEventId,maxLen))
      return false;

    mFileStorage_modificationTime = getFileModificationTime(filename);
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





// The mark of the content records that were found in the csv-file. ContentInfo::mFlags has 16 bits
// (the files, generations, geometries and producers have 32 bit flags and use the highest bit).

const ushort ContentFoundInFile = 0x8000;



/*! \brief Memory backend: add or mark the content of one line of the content csv-file. Added contents are also
           collected to contentToAdd. Returns false when too many events were added. */

bool MemoryImplementation::syncContentCsvLine(char *st,T::ContentInfoList& contentToAdd,T::EventId startEventId,uint maxLen)
{
  FUNCTION_TRACE
  try
  {
    char *p = strstr(st,"\n");
    if (p != nullptr)
      *p = '\0';

    auto *rec = new T::ContentInfo();
    rec->setCsv(st);

    T::ContentInfo *info = mContentInfoList[0].getContentInfoByFileIdAndMessageIndex(rec->mFileId,rec->mMessageIndex);
    if (info != nullptr)
    {
      info->mFlags = info->mFlags | ContentFoundInFile;
      delete rec;
      return true;
    }

    T::FileInfo *fInfo = mFileInfoList.getFileInfoById(rec->mFileId);
    if (fInfo == nullptr)
    {
      // Invalid file
      delete rec;
      return true;
    }

    rec->mFlags = rec->mFlags | ContentFoundInFile;
    contentToAdd.addContentInfo(rec);
    mContentInfoList[0].addContentInfo(rec);
    addEvent(EventType::CONTENT_ADDED,rec->mFileId,rec->mMessageIndex,0,0);
    return (mMaxEventId - startEventId) <= maxLen;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: delete the contents that were not marked as found in the csv-file. Returns false when too many events were added. */

bool MemoryImplementation::deleteUnsyncedContents(T::EventId startEventId,uint maxLen)
{
  FUNCTION_TRACE
  try
  {
    uint len = mContentInfoList[0].getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = mContentInfoList[0].getContentInfoByIndex(t);
      if ((info->mFlags &  ContentFoundInFile) == 0)
      {
        // The generation is not in the csv-file anymore. We should delete it.
        info->mFlags = info->mFlags | T::ContentInfo::Flags::DeletedContent;
        addEvent(EventType::CONTENT_DELETED,info->mFileId,info->mMessageIndex,0,0);
        if ((mMaxEventId - startEventId) > maxLen)
        {
          info->mFlags = info->mFlags & ~ContentFoundInFile;
          for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
          {
            mContentInfoList[t].deleteMarkedContent();
          }
          return false;
        }
      }
      info->mFlags = info->mFlags & ~ContentFoundInFile;
    }

    for (int t=CONTENT_LIST_COUNT-1; t>=0; t--)
    {
      mContentInfoList[t].deleteMarkedContent();
    }
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Memory backend: reconcile the in-memory content list with the persisted storage. */

bool MemoryImplementation::syncContentList()
{
  FUNCTION_TRACE
  try
  {
    if (!mContentSyncEnabled)
      return true;

    AutoWriteLock lock(&mModificationLock);

    T::EventId startEventId = mMaxEventId;
    uint maxLen = 1000000000;
    if (mEventsEnabled)
      maxLen = 3*mEventInfoList.getMaxLength() / 4;

    uint len = mContentInfoList[0].getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = mContentInfoList[0].getContentInfoByIndex(t);
      info->mFlags = info->mFlags & ~ContentFoundInFile;
    }

    T::ContentInfoList contentToAdd;
    contentToAdd.setReleaseObjects(false);

    char filename[2048];
    snprintf(filename,sizeof(filename),"%s/content.csv",mContentDir.c_str());
    FILE *file = fopen(filename,"re");
    if (file == nullptr)
      return true;

    char st[1000];

    while (fgets(st,1000,file) != nullptr)
    {
      if (st[0] != '#'  &&  !syncContentCsvLine(st,contentToAdd,startEventId,maxLen))
      {
        (void)fclose(file);

        // The records added so far are already in the first list: the next round does not add them again

        for (int t=1; t<CONTENT_LIST_COUNT; t++)
        {
          mContentInfoList[t].addContentInfoList(contentToAdd);
        }
        return false;
      }
    }
    (void)fclose(file);

    for (int t=1; t<CONTENT_LIST_COUNT; t++)
    {
      mContentInfoList[t].addContentInfoList(contentToAdd);
    }

    if (!deleteUnsyncedContents(startEventId,maxLen))
      return false;

    mContentStorage_modificationTime = getFileModificationTime(filename);
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




}
}
