#include "ServiceImplementation.h"
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/common/ShowFunction.h>
#include <grid-files/grid/GridFile.h>
#include <grid-files/grid/ValueCache.h>
#include <grid-files/grib1/Message.h>
#include <grid-files/grib2/Message.h>
#include <grid-files/grid/MessageProcessing.h>
#include <grid-files/identification/GridDef.h>
#include <macgyver/Cancellation.h>
#include <macgyver/StringConversion.h>
#include <macgyver/ThreadName.h>
#include <boost/numeric/conversion/cast.hpp>
#include <boost/thread/thread.hpp>
#include <fmt/format.h>
#include <gis/DEM.h>
#include <gis/LandCover.h>
#include <grid-files/common/AttributeList.h>
#include <grid-files/common/AttributeNode.h>
#include <grid-files/common/AutoThreadLock.h>
#include <grid-files/common/Coordinate.h>
#include <grid-files/common/Log.h>
#include <grid-files/common/StringFactory.h>
#include <grid-files/grid/Message.h>
#include <grid-files/grid/ValueCache.h>
#include <macgyver/Exception.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <iterator>
#include <set>
#include <utility>
#include "../../contentServer/definition/ContentInfo.h"
#include "../../contentServer/definition/ContentInfoList.h"
#include "../../contentServer/definition/EventInfo.h"
#include "../../contentServer/definition/EventInfoList.h"
#include "../../contentServer/definition/FileInfo.h"
#include "../../contentServer/definition/FileInfoList.h"
#include "../../contentServer/definition/ServiceInterface.h"
#include "../../contentServer/definition/ServiceResults.h"
#include "../definition/GridCoordinates.h"
#include "../definition/GridData.h"
#include "../definition/ServiceInterface.h"
#include "../definition/ServiceResults.h"
#include "../definition/ValueRecord.h"
#include "../definition/ValueRecordList.h"
#include "GridFileManager.h"

#define FUNCTION_TRACE FUNCTION_TRACE_OFF

namespace SmartMet
{
namespace DataServer
{



namespace
{
void* ServiceImplementation_eventProcessingThread(void *arg)
{
  try
  {
    Fmi::set_thread_name("ds-event");
    auto *service = (ServiceImplementation*)arg;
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




void* ServiceImplementation_cacheProcessingThread(void *arg)
{
  try
  {
    Fmi::set_thread_name("ds-cache");
    auto *service = (ServiceImplementation*)arg;
    service->cacheProcessingThread();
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



/*! \brief Return the stored grid file if it can be accessed, mapping it to memory if needed. A file with errors
           gets a deletion time within a minute, and a file that will be deleted soon is not accessed anymore. */

GRID::GridFile_sptr usableGridFile(const GRID::GridFile_sptr& gridFile)
{
  if (gridFile->hasMessagePositionError() || gridFile->hasMemoryMapperError())
  {
    time_t deletionTime = gridFile->getDeletionTime();
    if (deletionTime == 0  ||  (time(nullptr) + 60) < deletionTime)
    {
      //printf("SET DELETION TIME  %s  %ld %ld\n",gridFile->getFileName().c_str(),deletionTime,time(nullptr) + 60);
      gridFile->setDeletionTime(time(nullptr) + 60);
    }

    return nullptr;
  }

  // addFile() does not check that the file exists (no stat per file in the updates). A local
  // file is checked on its first access, before it is mapped to memory: a missing file fails
  // the request and gets a deletion time as a file with errors.

  if (!gridFile->isMemoryMapped()  &&  gridFile->getProtocol() <= 1  &&  getFileSize(gridFile->getFileName().c_str()) < 0)
  {
    time_t deletionTime = gridFile->getDeletionTime();
    if (deletionTime == 0  ||  (time(nullptr) + 60) < deletionTime)
      gridFile->setDeletionTime(time(nullptr) + 60);

    return nullptr;
  }

  time_t deletionTime = gridFile->getDeletionTime();
  if (deletionTime == 0)
  {
    // The files that have not been accessed for a while are removed (see cleanupFiles()).
    gridFile->setAccessTime(time(nullptr));
    return gridFile;
  }

  if ((time(nullptr) + 180) > deletionTime)
  {
    // The grid file will be deleted soon. We should not access it anymore.
    return nullptr;
  }

  if (!gridFile->isMemoryMapped())
    gridFile->mapToMemory();

  gridFile->setAccessTime(time(nullptr));
  return gridFile;
}




/*! \brief Parse the event data of a FILE_ADDED event: the first line is the file and the rest are its contents. */

void parseFileEventData(const std::string& eventData,T::FileInfo& fileInfo,T::ContentInfoList& contentList)
{
  std::string bufStr(eventData);
  char *s = bufStr.data();

  while (s != nullptr)
  {
    char *p = strstr(s,"\n");
    if (p != nullptr)
    {
      *p = '\0';
      if (s == bufStr.data())
      {
        fileInfo.setCsv(s);
      }
      else
      {
        auto *contentInfo = new T::ContentInfo();
        contentInfo->setCsv(s);
        contentList.addContentInfo(contentInfo);
      }
      s = p + 1;
    }
    else
    {
      s = nullptr;
    }
  }
}

}  // namespace




/*! \brief Data Server: Constructor. */

ServiceImplementation::ServiceImplementation()
{
  FUNCTION_TRACE
  try
  {
    mEventProcessingThread = 0;  // joined in the destructor only if the thread was started
    mCacheProcessingThread = 0;  // joined in the destructor only if the thread was started
    mServerSessionId = 0;
    mServerId = 0;
    mContentServer = nullptr;

    mLastProcessedEventId = 0;
    mShutdownRequested = false;
    mFullUpdateRequired = false;
    mEventProcessingActive = false;
    mCacheProcessingActive = false;
    mContentServerStartTime = 0;
    mFileCleanup_age = 300;
    mMaxRectangleValues = 100000000;
    mFileCleanup_checkInterval = 60;
    mFileCleanup_time = 0;
    mDeletedFileCleanup_time = 0;
    mContentChangeTime = 0;
    mFileCache_enabled = false;
    mFileCache_fileCount = 0;

    mStartTime = time(nullptr);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Destructor. */

ServiceImplementation::~ServiceImplementation()
{
  FUNCTION_TRACE
  try
  {
    if (!mShutdownRequested)
      ServiceImplementation::shutdown();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Data Server: Init. */

void ServiceImplementation::init(T::SessionId serverSessionId,uint serverId,const std::string& serverName,const std::string& serverIor,const std::string& dataDir,ContentServer::ServiceInterface *contentServer)
{
  FUNCTION_TRACE
  try
  {
    if (contentServer == nullptr)
      throw Fmi::Exception(BCP,"The 'contentServer' parameter points to nullptr!");

    mServerId = serverId;
    mServerSessionId = serverSessionId;
    mServerName = serverName;
    mServerIor = serverIor;
    mDataDir = dataDir;
    mContentServer = contentServer;
    mFullUpdateRequired = true;

    mGridFileManager.init(mServerSessionId,contentServer);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get state attributes. */

void ServiceImplementation::getStateAttributes(std::shared_ptr<T::AttributeNode> parent)
{
  FUNCTION_TRACE
  try
  {
    auto storage = parent->addAttribute("Storage");
    storage->addAttribute("Directory",mDataDir);

    auto fileCache = parent->addAttribute("File Cache");
    if (mFileCache_enabled)
    {
      fileCache->addAttribute("Enabled","True");
      fileCache->addAttribute("Directory",mFileCache_directory);
      fileCache->addAttribute("Files",mFileCache_fileCount);
    }
    else
      fileCache->addAttribute("Enabled","False");


    auto fManager = parent->addAttribute("File Manager");
    mGridFileManager.getStateAttributes(fManager);

    auto gridCache = parent->addAttribute("Grid Cache");
    SmartMet::GRID::valueCache.getStateAttributes(gridCache);

    ServiceInterface::getStateAttributes(parent);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Set file cache. */

void ServiceImplementation::setFileCache(bool enabled,const char *directory)
{
  FUNCTION_TRACE
  try
  {
    mFileCache_enabled = enabled;
    mFileCache_directory = directory;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Shutdown. */

void ServiceImplementation::shutdown()
{
  FUNCTION_TRACE
  try
  {
    PRINT_DATA(mDebugLog,"*** SHUTDOWN ***\n");
    mShutdownRequested = true;
    if (mEventProcessingThread != 0)
    {
      pthread_join(mEventProcessingThread, nullptr);
      mEventProcessingThread = 0;
    }
    if (mCacheProcessingThread != 0)
    {
      pthread_join(mCacheProcessingThread, nullptr);
      mCacheProcessingThread = 0;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Set land cover. */

void ServiceImplementation::setLandCover(std::shared_ptr<Fmi::LandCover> landCover)
{
  try
  {
    mLandCover = landCover;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP, "Operation failed!", nullptr);
    throw exception;
  }
}





/*! \brief Data Server: Set dem. */

void ServiceImplementation::setDem(std::shared_ptr<Fmi::DEM> dem)
{
  try
  {
    mDem = dem;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP, "Operation failed!", nullptr);
    throw exception;
  }
}





/*! \brief Data Server: Is session valid. */

bool ServiceImplementation::isSessionValid(T::SessionId /*sessionId*/)
{
  FUNCTION_TRACE
  try
  {
    return !mShutdownRequested;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Set how long (seconds) missing event ids are waited for before a full update (see
           checkEventGap). */

void ServiceImplementation::setEventGapWaitTime(uint waitTimeInSec)
{
  mEventGapWaitTime = waitTimeInSec;
}





/*! \brief Data Server: Set the maximum number of values (columns x rows) of a rectangle request
           (default 10^8). Larger requests return TOO_MANY_VALUES. */

void ServiceImplementation::setMaxRectangleValues(std::size_t maxValues)
{
  FUNCTION_TRACE
  try
  {
    mMaxRectangleValues = maxValues;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Set cleanup. */

void ServiceImplementation::setCleanup(time_t age,time_t checkInterval)
{
  FUNCTION_TRACE
  try
  {
    mFileCleanup_age = age;
    mFileCleanup_checkInterval = checkInterval;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Start event processing. */

void ServiceImplementation::startEventProcessing()
{
  FUNCTION_TRACE
  try
  {
    pthread_create(&mEventProcessingThread,nullptr,ServiceImplementation_eventProcessingThread,this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Start cache processing. */

void ServiceImplementation::startCacheProcessing()
{
  FUNCTION_TRACE
  try
  {
    if (mFileCache_enabled)
      pthread_create(&mCacheProcessingThread,nullptr,ServiceImplementation_cacheProcessingThread,this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get the data server that serves the given file.

    Forwarding requests to other data servers is not implemented: this data
    server has no registry of other servers, so there is never one to return.
    The callers therefore answer FILE_NOT_FOUND for files this server does not
    have. The method used to query the file information from the content
    server first, which cost a content server call for every missing file
    without affecting the result.
*/

ServiceInterface* ServiceImplementation::getDataServerByFileId(T::FileId /* fileId */)
{
  FUNCTION_TRACE
  try
  {
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid file. */

GRID::GridFile_sptr ServiceImplementation::getGridFile(T::FileId fileId)
{
  FUNCTION_TRACE
  try
  {
    GRID::GridFile_sptr gridFile = mGridFileManager.getFileByIdNoMapping(fileId);
    if (gridFile)
      return usableGridFile(gridFile);

    // If the grid file is not found from the grid storage but it is registered
    // to the contentServer then we should try to add it to the grid storage.

    T::FileInfo fileInfo;

    if (mContentServer->getFileInfoById(mServerSessionId,fileId,fileInfo) == 0)
    {
      if (fileInfo.mDeletionTime != 0)
      {
        if ((time(nullptr) + 180) > fileInfo.mDeletionTime)
        {
          // The grid file will be deleted soon. We should not access it anymore.
          return nullptr;
        }
      }

      // The file name is relative to the data directory as in addFile()
      std::string filename = fileInfo.mName;
      if (!mDataDir.empty()  &&  mDataDir != "/")
        filename = mDataDir + "/" + fileInfo.mName;

      if (fileInfo.mProtocol > 1 || getFileSize(filename.c_str()) > 0)
      {
        T::ContentInfoList contentList;
        if (mContentServer->getContentListByFileId(mServerSessionId,fileId,contentList) == 0  &&  contentList.getLength() > 0)
        {
          addFile(fileInfo,contentList);
          gridFile = mGridFileManager.getFileByIdNoMapping(fileId);
          if (!gridFile)
            return nullptr;

          if (!gridFile->isMemoryMapped())
            gridFile->mapToMemory();

          gridFile->setAccessTime(time(nullptr));
        }
      }
    }
    return gridFile;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Set the value and the result of the value record from the grid message. An exception
           is logged and reported as UNEXPECTED_EXCEPTION. */

void ServiceImplementation::getValueRecordValue(GRID::Message& message,T::ValueRecord& rec,uint modificationOperation,double_vec& modificationParameters)
{
  try
  {
    switch (rec.mCoordinateType)
    {
      case T::CoordinateTypeValue::UNKNOWN:
      case T::CoordinateTypeValue::LATLON_COORDINATES:
        rec.mValue = message.getGridValueByLatLonCoordinate(rec.mY,rec.mX,rec.mAreaInterpolationMethod,modificationOperation,modificationParameters);
        rec.mResult = 0;
        break;

      case T::CoordinateTypeValue::GRID_COORDINATES:
        rec.mValue = message.getGridValueByGridPoint_byInterpolation(rec.mX,rec.mY,rec.mAreaInterpolationMethod,modificationOperation,modificationParameters);
        rec.mResult = 0;
        break;

      case T::CoordinateTypeValue::ORIGINAL_COORDINATES:
        // TODO: Implementation required
        rec.mResult = Result::NOT_IMPLEMENTED;
        break;
      default:
        break;
    }
  }
  catch (...)
  {
    Fmi::rethrow_if_cancelled();
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("FileId",Fmi::to_string(rec.mFileId));
    exception.addParameter("MessageIndex",Fmi::to_string(rec.mMessageIndex));
    rec.mResult = Result::UNEXPECTED_EXCEPTION;
    std::string st = exception.getStackTrace();
    PRINT_DATA(mDebugLog,"%s",st.c_str());
  }
}





/*! \brief Data Server: Protected hook: get multiple grid values. */

int ServiceImplementation::_getMultipleGridValues(T::SessionId sessionId,uint modificationOperation,double_vec& modificationParameters,T::ValueRecordList& valueRecordList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    uint sz = valueRecordList.getLength();
    for (uint t=0; t<sz; t++)
    {
      T::ValueRecord *rec = valueRecordList.getValueRecordByIndex(t);
      if (rec != nullptr)
      {
        GRID::GridFile_sptr gridFile = getGridFile(rec->mFileId);
        if (gridFile)
        {
          GRID::Message *message = gridFile->getMessageByIndex(rec->mMessageIndex);
          if (message)
          {
            getValueRecordValue(*message,*rec,modificationOperation,modificationParameters);
          }
          else
          {
            rec->mResult = Result::MESSAGE_NOT_FOUND;
          }
        }
        else
        {
          rec->mResult = Result::FILE_NOT_FOUND;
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





/*! \brief Data Server: Protected hook: get grid coordinates. */

int ServiceImplementation::_getGridCoordinates(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,T::GridCoordinates& coordinates)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    GRID::GridFile_sptr gridFile = getGridFile(fileId);
    if (!gridFile)
    {
      ServiceInterface *dataServer = getDataServerByFileId(fileId);
      if (dataServer)
        return dataServer->getGridCoordinates(sessionId,fileId,messageIndex,coordinateType,coordinates);

      return Result::FILE_NOT_FOUND;
    }

    GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
    if (message == nullptr)
      return Result::MESSAGE_NOT_FOUND;

    coordinates.mProjection = message->getGridProjection();
    message->getGridProjectionAttributes("",coordinates.mProjectionAttributes);
    coordinates.mColumns = message->getGridColumnCount();
    coordinates.mRows = message->getGridRowCount();
    coordinates.mReverseXDirection = message->reverseXDirection();
    coordinates.mReverseYDirection = message->reverseYDirection();
    coordinates.mCoordinateType = coordinateType;

    switch (coordinateType)
    {
      case T::CoordinateTypeValue::UNKNOWN:
      case T::CoordinateTypeValue::LATLON_COORDINATES:
        coordinates.mCoordinateList = *message->getGridLatLonCoordinates();
        break;

      case T::CoordinateTypeValue::GRID_COORDINATES:
        coordinates.mCoordinateList.clear();
        for (uint y=0; y<coordinates.mRows; y++)
        {
          for (uint x=0; x<coordinates.mColumns; x++)
          {
            coordinates.mCoordinateList.emplace_back(x,y);
          }
        }
        break;

      case T::CoordinateTypeValue::ORIGINAL_COORDINATES:
        coordinates.mCoordinateList = *message->getGridOriginalCoordinates();
        break;
      default:
        break;
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid data. */

int ServiceImplementation::_getGridData(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::GridData& data)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    GRID::GridFile_sptr gridFile = getGridFile(fileId);
    if (!gridFile)
    {
      ServiceInterface *dataServer = getDataServerByFileId(fileId);
      if (dataServer)
        return dataServer->getGridData(sessionId,fileId,messageIndex,data);

      return Result::FILE_NOT_FOUND;
    }

    GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
    if (message == nullptr)
      return Result::DATA_NOT_FOUND;

    data.mServerId = mServerId;
    data.mProducerId = gridFile->getProducerId();
    data.mGenerationId = gridFile->getGenerationId();
    data.mFileId = gridFile->getFileId();
    data.mFileType = gridFile->getFileType();
    // The data directory is removed from the name only if it was added to it (see addFile()).

    std::string fname = gridFile->getFileName();
    if (fname.substr(0,1) == "/"  &&  !mDataDir.empty()  &&  mDataDir != "/"  &&  fname.compare(0,mDataDir.length()+1,mDataDir + "/") == 0)
      data.mFileName = fname.substr(mDataDir.length()+1);
    else
      data.mFileName = fname;
    data.mMessageIndex = messageIndex;
    data.mForecastTime = message->getForecastTime();
    data.mGribParameterId = std::to_string(message->getGribParameterId());
    //data.mGrib1ParameterLevelId = message->getGrib1ParameterLevelId();
    //data.mGrib2ParameterLevelId = message->getGrib2ParameterLevelId();
    data.mGribParameterName = message->getGribParameterName();
    data.mFmiParameterId = std::to_string(message->getFmiParameterId());
    data.mFmiParameterLevelId = message->getFmiParameterLevelId();
    data.mFmiParameterName = message->getFmiParameterName();
    data.mNewbaseParameterId = std::to_string(message->getNewbaseParameterId());
    data.mNewbaseParameterName = message->getNewbaseParameterName();
    data.mParameterLevel = message->getGridParameterLevel();
    data.mGeometryId = message->getGridGeometryId();
    data.mReverseXDirection = message->reverseXDirection();
    data.mReverseYDirection = message->reverseYDirection();
    data.mProjection = message->getGridProjection();
    data.mColumns = message->getGridColumnCount();
    data.mRows = message->getGridRowCount();
    data.mForecastType = message->getForecastType();
    data.mForecastNumber = message->getForecastNumber();
    message->getGridProjectionAttributes("",data.mProjectionAttributes);

    message->getGridValueVector(data.mValues);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid file count. */

int ServiceImplementation::_getGridFileCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    count = mGridFileManager.getFileCount();
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid message bytes. */

int ServiceImplementation::_getGridMessageBytes(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,std::vector<uchar>& messageBytes,std::vector<uint>& messageSections)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    GRID::GridFile_sptr gridFile = getGridFile(fileId);
    if (!gridFile)
    {
      ServiceInterface *dataServer = getDataServerByFileId(fileId);
      if (dataServer)
        return dataServer->getGridMessageBytes(sessionId,fileId,messageIndex,messageBytes,messageSections);

      return Result::FILE_NOT_FOUND;
    }

    GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
    if (message == nullptr)
      return Result::DATA_NOT_FOUND;

    auto *fileStartAddr = (uchar*)gridFile->getMemoryPtr();
    if (fileStartAddr == nullptr)
      return Result::DATA_NOT_FOUND;

    Int64  fileSize = gridFile->getSize();
    uchar *fileEndAddr = fileStartAddr + fileSize;

    T::FilePosition messagePosition = message->getFilePosition();
    uint messageSize = message->getMessageSize();

    uchar *messageStartAddr = fileStartAddr + messagePosition;
    uchar *messageEndAddr = messageStartAddr + messageSize;

    if (messageStartAddr >= fileStartAddr  &&  messageEndAddr <= fileEndAddr)
    {

      messageBytes.clear();
      messageBytes.reserve(messageSize);
      std::copy(messageStartAddr,messageEndAddr,std::back_inserter(messageBytes));

      std::set<T::FilePosition> positions;
      message->getSectionPositions(positions);

      for (unsigned long position : positions)
      {
        messageSections.emplace_back(position - messagePosition);
      }
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get property values by coordinates. */

int ServiceImplementation::_getPropertyValuesByCoordinates(T::SessionId sessionId,const char *propertyName,T::Coordinate_vec& latlonCoordinates,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (strcasecmp(propertyName,"dem") == 0 && mDem)
    {
      values.reserve(latlonCoordinates.size());
      for (auto& latlonCoordinate : latlonCoordinates)
      {
        auto val = mDem->elevation(latlonCoordinate.x(),latlonCoordinate.y());
        values.push_back(val);
      }
      return Result::OK;
    }

    if (strcasecmp(propertyName,"covertype") == 0 && mLandCover)
    {
      values.reserve(latlonCoordinates.size());
      for (auto& latlonCoordinate : latlonCoordinates)
      {
        auto val = mLandCover->coverType(latlonCoordinate.x(),latlonCoordinate.y());
        values.push_back(val);
      }
      return Result::OK;
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid attribute list. */

int ServiceImplementation::_getGridAttributeList(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    GRID::GridFile_sptr gridFile = getGridFile(fileId);
    if (!gridFile)
    {
      ServiceInterface *dataServer = getDataServerByFileId(fileId);
      if (dataServer)
        return dataServer->getGridAttributeList(sessionId,fileId,messageIndex,attributeList);

      return Result::FILE_NOT_FOUND;
    }

    GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
    if (message == nullptr)
      return Result::DATA_NOT_FOUND;

    message->getAttributeList(std::string(""),attributeList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid properties. */

int ServiceImplementation::_getGridProperties(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::PropertySettingVec& propertyList)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    GRID::GridFile_sptr gridFile = getGridFile(fileId);
    if (!gridFile)
    {
      ServiceInterface *dataServer = getDataServerByFileId(fileId);
      if (dataServer)
        return dataServer->getGridProperties(sessionId,fileId,messageIndex,propertyList);

      return Result::FILE_NOT_FOUND;
    }

    GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
    if (message == nullptr)
      return Result::DATA_NOT_FOUND;

    message->getProperties(propertyList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Protected hook: get grid value by point. */

int ServiceImplementation::_getGridValueByPoint(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (!gridFile)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridValueByPoint(sessionId,fileId,messageIndex,coordinateType,x,y,areaInterpolationMethod,modificationOperation,modificationParameters,value);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridValueByPoint(coordinateType,x,y,areaInterpolationMethod,modificationOperation,modificationParameters,value);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value by level and point. */

int ServiceImplementation::_getGridValueByLevelAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,int level1,T::FileId fileId2,T::MessageIndex messageIndex2,int level2,double newLevel,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (!gridFile1)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueByLevelAndPoint(sessionId,fileId1,messageIndex1,level1,fileId2,messageIndex2,level2,newLevel,coordinateType,x,y,areaInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,value);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueByLevelAndPoint(*message1,*message2,level1,level2,newLevel,coordinateType,x,y,areaInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,value);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value by time and point. */

int ServiceImplementation::_getGridValueByTimeAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (!gridFile1)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueByTimeAndPoint(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters,value);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueByTimeAndPoint(*message1,*message2,newTime,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters,value);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value by time level and point. */

int ServiceImplementation::_getGridValueByTimeLevelAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,int level1,T::FileId fileId2,T::MessageIndex messageIndex2,int level2,T::FileId fileId3,T::MessageIndex messageIndex3,int level3,T::FileId fileId4,T::MessageIndex messageIndex4,int level4,time_t newTime,double newLevel,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueByTimeLevelAndPoint(sessionId,fileId1,messageIndex1,level1,fileId2,messageIndex2,level2,fileId3,messageIndex3,level3,fileId4,messageIndex4,level4,newTime,newLevel,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,value);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueByTimeLevelAndPoint(*message1,level1,*message2,level2,*message3,level3,*message4,level4,newTime,newLevel,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,value);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Protected hook: get grid value vector. */

int ServiceImplementation::_getGridValueVector(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridValueVector(sessionId,fileId,messageIndex,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridValueVectorWithCaching(modificationOperation,modificationParameters,values);
      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by level. */

int ServiceImplementation::_getGridValueVectorByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueVectorByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,levelInterpolationMethod,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueVectorByLevel(*message1,*message2,newLevel,levelInterpolationMethod,modificationOperation,modificationParameters,values);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by time. */

int ServiceImplementation::_getGridValueVectorByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueVectorByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,timeInterpolationMethod,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueVectorByTime(*message1,*message2,newTime,timeInterpolationMethod,modificationOperation,modificationParameters,values);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by level and geometry. */

int ServiceImplementation::_getGridValueVectorByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueVectorByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,attributeList,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      // If the requester obviously wants the original grid (the data CRS with no target
      // grid size, cell resolution, bounding box or center given), add the geometryId
      // into the request. This lets the data be fetched by a direct copy of the original
      // message data instead of sampling the grid point by point, which is much faster.

      const char *crsStr = attributeList.getAttributeValue("grid.crs");
      if (crsStr != nullptr &&  strcasecmp(crsStr,"data") == 0)
      {
        const char *geometryIdStr = attributeList.getAttributeValue("grid.geometryId");
        if (geometryIdStr == nullptr)
        {
          const char *gridWidthStr = attributeList.getAttributeValue("grid.width");
          const char *gridHeightStr = attributeList.getAttributeValue("grid.height");
          const char *llboxStr = attributeList.getAttributeValue("grid.llbox");
          const char *gridSizeStr = attributeList.getAttributeValue("grid.size");
          const char *centerStr = attributeList.getAttributeValue("grid.center");
          const char *cellWidthStr = attributeList.getAttributeValue("grid.cell.width");
          const char *cellHeightStr = attributeList.getAttributeValue("grid.cell.height");

          // A target cell resolution (grid.cell.width/height) means the data must be
          // resampled, so such requests are left to the generic path.

          if (gridWidthStr == nullptr && gridHeightStr == nullptr && llboxStr == nullptr && centerStr == nullptr  &&
              cellWidthStr == nullptr && cellHeightStr == nullptr  &&
              (gridSizeStr == nullptr ||  toInt32(gridSizeStr) == 1))
          {
            attributeList.addAttribute("grid.geometryId",std::to_string(message1->getGridGeometryId()));
          }
        }
      }

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueVectorByLevelAndGeometry(*message1,*message2,newLevel,attributeList,modificationOperation,modificationParameters,values);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by time and geometry. */

int ServiceImplementation::_getGridValueVectorByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueVectorByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      // If the requester obviously wants the original grid (the data CRS with no target
      // grid size, cell resolution, bounding box or center given), add the geometryId
      // into the request. This lets the data be fetched by a direct copy of the original
      // message data instead of sampling the grid point by point, which is much faster.

      const char *crsStr = attributeList.getAttributeValue("grid.crs");
      if (crsStr != nullptr &&  strcasecmp(crsStr,"data") == 0)
      {
        const char *geometryIdStr = attributeList.getAttributeValue("grid.geometryId");
        if (geometryIdStr == nullptr)
        {
          const char *gridWidthStr = attributeList.getAttributeValue("grid.width");
          const char *gridHeightStr = attributeList.getAttributeValue("grid.height");
          const char *llboxStr = attributeList.getAttributeValue("grid.llbox");
          const char *gridSizeStr = attributeList.getAttributeValue("grid.size");
          const char *centerStr = attributeList.getAttributeValue("grid.center");
          const char *cellWidthStr = attributeList.getAttributeValue("grid.cell.width");
          const char *cellHeightStr = attributeList.getAttributeValue("grid.cell.height");

          // A target cell resolution (grid.cell.width/height) means the data must be
          // resampled, so such requests are left to the generic path.

          if (gridWidthStr == nullptr && gridHeightStr == nullptr && llboxStr == nullptr && centerStr == nullptr  &&
              cellWidthStr == nullptr && cellHeightStr == nullptr  &&
              (gridSizeStr == nullptr ||  toInt32(gridSizeStr) == 1))
          {
            attributeList.addAttribute("grid.geometryId",std::to_string(message1->getGridGeometryId()));
          }
        }
      }

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueVectorByTimeAndGeometry(*message1,*message2,newTime,attributeList,modificationOperation,modificationParameters,values);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by coordinate list. */

int ServiceImplementation::_getGridValueVectorByCoordinateList(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridValueVectorByCoordinateList(sessionId,fileId,messageIndex,coordinateType,coordinates,areaInterpolationMethod,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridValueVectorByCoordinateList(coordinateType,coordinates,areaInterpolationMethod,modificationOperation,modificationParameters,values);
      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by level and coordinate list. */

int ServiceImplementation::_getGridValueVectorByLevelAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueVectorByLevelAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueVectorByLevelAndCoordinateList(*message1,*message2,newLevel,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by time and coordinate list. */

int ServiceImplementation::_getGridValueVectorByTimeAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueVectorByTimeAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueVectorByTimeAndCoordinateList(*message1,*message2,newTime,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by time and level. */

int ServiceImplementation::_getGridValueVectorByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueVectorByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueVectorByTimeAndLevel(*message1,*message2,*message3,*message4,newTime,newLevel,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,values);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by time level and geometry. */

int ServiceImplementation::_getGridValueVectorByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueVectorByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      // If the requester obviously wants the original grid (the data CRS with no target
      // grid size, cell resolution, bounding box or center given), add the geometryId
      // into the request. This lets the data be fetched by a direct copy of the original
      // message data instead of sampling the grid point by point, which is much faster.

      const char *crsStr = attributeList.getAttributeValue("grid.crs");
      if (crsStr != nullptr &&  strcasecmp(crsStr,"data") == 0)
      {
        const char *geometryIdStr = attributeList.getAttributeValue("grid.geometryId");
        if (geometryIdStr == nullptr)
        {
          const char *gridWidthStr = attributeList.getAttributeValue("grid.width");
          const char *gridHeightStr = attributeList.getAttributeValue("grid.height");
          const char *llboxStr = attributeList.getAttributeValue("grid.llbox");
          const char *gridSizeStr = attributeList.getAttributeValue("grid.size");
          const char *centerStr = attributeList.getAttributeValue("grid.center");
          const char *cellWidthStr = attributeList.getAttributeValue("grid.cell.width");
          const char *cellHeightStr = attributeList.getAttributeValue("grid.cell.height");

          // A target cell resolution (grid.cell.width/height) means the data must be
          // resampled, so such requests are left to the generic path.

          if (gridWidthStr == nullptr && gridHeightStr == nullptr && llboxStr == nullptr && centerStr == nullptr  &&
              cellWidthStr == nullptr && cellHeightStr == nullptr  &&
              (gridSizeStr == nullptr ||  toInt32(gridSizeStr) == 1))
          {
            attributeList.addAttribute("grid.geometryId",std::to_string(message1->getGridGeometryId()));
          }
        }
      }

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueVectorByTimeLevelAndGeometry(*message1,*message2,*message3,*message4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,values);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by time level and coordinate list. */

int ServiceImplementation::_getGridValueVectorByTimeLevelAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueVectorByTimeLevelAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueVectorByTimeLevelAndCoordinateList(*message1,*message2,*message3,*message4,newTime,newLevel,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by geometry. */

int ServiceImplementation::_getGridValueVectorByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridValueVectorByGeometry(sessionId,fileId,messageIndex,attributeList,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      // If the requester obviously wants the original grid (the data CRS with no target
      // grid size, cell resolution, bounding box or center given), add the geometryId
      // into the request. This lets the data be fetched by a direct copy of the original
      // message data instead of sampling the grid point by point, which is much faster.

      const char *crsStr = attributeList.getAttributeValue("grid.crs");
      if (crsStr != nullptr &&  strcasecmp(crsStr,"data") == 0)
      {
        const char *geometryIdStr = attributeList.getAttributeValue("grid.geometryId");
        if (geometryIdStr == nullptr)
        {
          const char *gridWidthStr = attributeList.getAttributeValue("grid.width");
          const char *gridHeightStr = attributeList.getAttributeValue("grid.height");
          const char *llboxStr = attributeList.getAttributeValue("grid.llbox");
          const char *gridSizeStr = attributeList.getAttributeValue("grid.size");
          const char *centerStr = attributeList.getAttributeValue("grid.center");
          const char *cellWidthStr = attributeList.getAttributeValue("grid.cell.width");
          const char *cellHeightStr = attributeList.getAttributeValue("grid.cell.height");

          // A target cell resolution (grid.cell.width/height) means the data must be
          // resampled, so such requests are left to the generic path.

          if (gridWidthStr == nullptr && gridHeightStr == nullptr && llboxStr == nullptr && centerStr == nullptr  &&
              cellWidthStr == nullptr && cellHeightStr == nullptr  &&
              (gridSizeStr == nullptr ||  toInt32(gridSizeStr) == 1))
          {
            attributeList.addAttribute("grid.geometryId",std::to_string(message->getGridGeometryId()));
          }
        }
      }

      message->getGridValueVectorByGeometry(attributeList,modificationOperation,modificationParameters,values);
      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Identify the cached values of the message (see the header). */

bool ServiceImplementation::getValueCacheKey(T::FileId fileId,T::MessageIndex messageIndex,uint& key,UInt64& stamp)
{
  try
  {
    key = 0;
    stamp = 0;

    GRID::GridFile_sptr gridFile = getGridFile(fileId);
    if (gridFile == nullptr)
      return false;

    GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
    if (message == nullptr)
      return false;

    if (const auto *msg = dynamic_cast<const GRIB2::Message*>(message))
      key = msg->getValueCacheKey();
    else if (const auto *msg = dynamic_cast<const GRIB1::Message*>(message))
      key = msg->getValueCacheKey();

    if (key == 0  ||  !GRID::valueCache.getValuesStamp(key,stamp))
    {
      key = 0;
      stamp = 0;
      return false;
    }
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid latlon coordinates by geometry. */

int ServiceImplementation::_getGridLatlonCoordinatesByGeometry(T::SessionId sessionId,T::AttributeList& attributeList,T::GridCoordinates& coordinates)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      uint width = 0;
      uint height = 0;
      T::Coordinate_svec latLonCoordinates;
      Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributeList,latLonCoordinates,width,height);

      if (!latLonCoordinates || latLonCoordinates->empty())
        return Result::DATA_NOT_FOUND;

      coordinates.mCoordinateList = *latLonCoordinates;
      coordinates.mColumns = width;
      coordinates.mRows = height;
      coordinates.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
      if (coordinates.mCoordinateList[0].y() > coordinates.mCoordinateList[coordinates.mCoordinateList.size()-1].y())
        coordinates.mReverseYDirection = true;

      attributeList.setAttribute("grid.width",Fmi::to_string(width));
      attributeList.setAttribute("grid.height",Fmi::to_string(height));
      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by circle. */

int ServiceImplementation::_getGridValueListByCircle(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double origoX,double origoY,double radius,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridValueListByCircle(sessionId,fileId,messageIndex,coordinateType,origoX,origoY,radius,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridValueListByCircle(coordinateType,origoX,origoY,radius,modificationOperation,modificationParameters,valueList);
      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time and circle. */

int ServiceImplementation::_getGridValueListByTimeAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByTimeAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,origoX,origoY,radius,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByTimeAndCircle(*message1,*message2,newTime,coordinateType,origoX,origoY,radius,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
      Fmi::rethrow_if_cancelled();
      Fmi::Exception exception(BCP,"Operation failed!",nullptr);
      exception.addParameter("FileId1",Fmi::to_string(fileId1));
      exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
      exception.addParameter("FileId2",Fmi::to_string(fileId2));
      exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
      std::string st = exception.getStackTrace();
      PRINT_DATA(mDebugLog,"%s",st.c_str());
      return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by level and circle. */

int ServiceImplementation::_getGridValueListByLevelAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByLevelAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,origoX,origoY,radius,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByLevelAndCircle(*message1,*message2,newLevel,coordinateType,origoX,origoY,radius,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
      Fmi::rethrow_if_cancelled();
      Fmi::Exception exception(BCP,"Operation failed!",nullptr);
      exception.addParameter("FileId1",Fmi::to_string(fileId1));
      exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
      exception.addParameter("FileId2",Fmi::to_string(fileId2));
      exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
      std::string st = exception.getStackTrace();
      PRINT_DATA(mDebugLog,"%s",st.c_str());
      return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time level and circle. */

int ServiceImplementation::_getGridValueListByTimeLevelAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByTimeLevelAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,origoX,origoY,radius,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByTimeLevelAndCircle(*message1,*message2,*message3,*message4,newTime,newLevel,coordinateType,origoX,origoY,radius,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by rectangle. */

int ServiceImplementation::_getGridValueVectorByRectangle(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,uint columns,uint rows,double x,double y,double xStep,double yStep,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      if (static_cast<std::size_t>(columns) * rows > mMaxRectangleValues)
        return Result::TOO_MANY_VALUES;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridValueVectorByRectangle(sessionId,fileId,messageIndex,coordinateType,columns,rows,x,y,xStep,yStep,areaInterpolationMethod,modificationOperation,modificationParameters,values);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      switch (coordinateType)
      {
        case T::CoordinateTypeValue::UNKNOWN:
        case T::CoordinateTypeValue::LATLON_COORDINATES:
          for (uint r=0; r < rows; r++)
          {
            Fmi::check_cancelled();
            double xx = x;
            for (uint c=0; c < columns; c++)
            {
              T::ParamValue value = message->getGridValueByLatLonCoordinate(y,xx,areaInterpolationMethod,modificationOperation,modificationParameters);
              values.emplace_back(value);
              xx = xx + xStep;
            }
            y = y + yStep;
          }
          return Result::OK;

        case T::CoordinateTypeValue::GRID_COORDINATES:
          for (uint r=0; r < rows; r++)
          {
            Fmi::check_cancelled();
            double xx = x;
            for (uint c=0; c < columns; c++)
            {
              T::ParamValue value = message->getGridValueByGridPoint_byInterpolation(xx,y,areaInterpolationMethod,modificationOperation,modificationParameters);
              values.emplace_back(value);
              xx = xx + xStep;
            }
            y = y + yStep;
          }
          return Result::OK;

        case T::CoordinateTypeValue::ORIGINAL_COORDINATES:
          // TODO: Implementation required
          return Result::NOT_IMPLEMENTED;
        default:
          break;
      }
      return Result::UNKNOW_COORDINATE_TYPE;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by point list. */

int ServiceImplementation::_getGridValueListByPointList(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridValueListByPointList(sessionId,fileId,messageIndex,coordinateType,pointList,areaInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridValueListByPointList(coordinateType,pointList,areaInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       exception.printError();
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by level and point list. */

int ServiceImplementation::_getGridValueListByLevelAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByLevelAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,pointList,areaInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByLevelAndPointList(*message1,*message2,newLevel,coordinateType,pointList,areaInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time and point list. */

int ServiceImplementation::_getGridValueListByTimeAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByTimeAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,pointList,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByTimeAndPointList(*message1,*message2,newTime,coordinateType,pointList,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time level and point list. */

int ServiceImplementation::_getGridValueListByTimeLevelAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByTimeLevelAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,pointList,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByTimeLevelAndPointList(*message1,*message2,*message3,*message4,newTime,newLevel,coordinateType,pointList,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by polygon. */

int ServiceImplementation::_getGridValueListByPolygon(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridValueListByPolygon(sessionId,fileId,messageIndex,coordinateType,polygonPoints,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridValueListByPolygon(coordinateType,polygonPoints,modificationOperation,modificationParameters,valueList);
      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by level and polygon. */

int ServiceImplementation::_getGridValueListByLevelAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByLevelAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,polygonPoints,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByLevelAndPolygon(*message1,*message2,newLevel,coordinateType,polygonPoints,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time and polygon. */

int ServiceImplementation::_getGridValueListByTimeAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByTimeAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,polygonPoints,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByTimeAndPolygon(*message1,*message2,newTime,coordinateType,polygonPoints,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time level and polygon. */

int ServiceImplementation::_getGridValueListByTimeLevelAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByTimeLevelAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,polygonPoints,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByTimeLevelAndPolygon(*message1,*message2,*message3,*message4,newTime,newLevel,coordinateType,polygonPoints,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by polygon path. */

int ServiceImplementation::_getGridValueListByPolygonPath(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridValueListByPolygonPath(sessionId,fileId,messageIndex,coordinateType,polygonPath,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridValueListByPolygonPath(coordinateType,polygonPath,modificationOperation,modificationParameters,valueList);
      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time and polygon path. */

int ServiceImplementation::_getGridValueListByTimeAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByTimeAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,polygonPath,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByTimeAndPolygonPath(*message1,*message2,newTime,coordinateType,polygonPath,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by level and polygon path. */

int ServiceImplementation::_getGridValueListByLevelAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByLevelAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,polygonPath,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByLevelAndPolygonPath(*message1,*message2,newLevel,coordinateType,polygonPath,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Data Server: Protected hook: get grid value list by time level and polygon path. */

int ServiceImplementation::_getGridValueListByTimeLevelAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridValueListByTimeLevelAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,polygonPath,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridValueListByTimeLevelAndPolygonPath(*message1,*message2,*message3,*message4,newTime,newLevel,coordinateType,polygonPath,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by rectangle. */

int ServiceImplementation::_getGridValueListByRectangle(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double x1,double y1,double x2,double y2,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridValueListByRectangle(sessionId,fileId,messageIndex,coordinateType,x1,y1,x2,y2,modificationOperation,modificationParameters,valueList);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      bool gridRectangle = false;
      message->getGridValueListByRectangle(coordinateType,x1,y1,x2,y2,gridRectangle,modificationOperation,modificationParameters,valueList);
      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by point. */

int ServiceImplementation::_getGridValueVectorByPoint(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double x,double y,uint vectorType,uint modificationOperation,double_vec& modificationParameters,double_vec& valueVector)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridValueVectorByPoint(sessionId,fileId,messageIndex,coordinateType,x,y,vectorType,modificationOperation,modificationParameters,valueVector);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridValueVectorByPoint(coordinateType,x,y,vectorType,modificationOperation,modificationParameters,valueVector);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands. */

int ServiceImplementation::_getGridIsobands(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridIsobands(sessionId,fileId,messageIndex,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridIsobands(contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by geometry. */

int ServiceImplementation::_getGridIsobandsByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridIsobandsByGeometry(sessionId,fileId,messageIndex,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridIsobandsByGeometry(contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by grid. */

int ServiceImplementation::_getGridIsobandsByGrid(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridIsobandsByGrid(sessionId,fileId,messageIndex,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridIsobandsByGrid(contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by level. */

int ServiceImplementation::_getGridIsobandsByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsobandsByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsobandsByLevel(*message1,*message2,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by time. */

int ServiceImplementation::_getGridIsobandsByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsobandsByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsobandsByTime(*message1,*message2,newTime,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by level and geometry. */

int ServiceImplementation::_getGridIsobandsByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsobandsByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsobandsByLevelAndGeometry(*message1,*message2,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Data Server: Protected hook: get grid isobands by time and geometry. */

int ServiceImplementation::_getGridIsobandsByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsobandsByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsobandsByTimeAndGeometry(*message1,*message2,newTime,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by level and grid. */

int ServiceImplementation::_getGridIsobandsByLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsobandsByLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      if (gridLatLonCoordinates.empty() ||  gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_NUMBER_OF_COORDINATES;

      if (gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_DIMENSIONS;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsobandsByLevelAndGrid(*message1,*message2,newLevel,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by time and grid. */

int ServiceImplementation::_getGridIsobandsByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsobandsByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      if (gridLatLonCoordinates.empty() ||  gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_NUMBER_OF_COORDINATES;

      if (gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_DIMENSIONS;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsobandsByTimeAndGrid(*message1,*message2,newTime,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by time and level. */

int ServiceImplementation::_getGridIsobandsByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsobandsByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsobandsByTimeAndLevel(*message1,*message2,*message3,*message4,newTime,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by time level and geometry. */

int ServiceImplementation::_getGridIsobandsByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsobandsByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsobandsByTimeLevelAndGeometry(*message1,*message2,*message3,*message4,newTime,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by time level and grid. */

int ServiceImplementation::_getGridIsobandsByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsobandsByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      if (gridLatLonCoordinates.empty() ||  gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_NUMBER_OF_COORDINATES;

      if (gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_DIMENSIONS;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsobandsByTimeLevelAndGrid(*message1,*message2,*message3,*message4,newTime,newLevel,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time and level. */

int ServiceImplementation::_getGridIsolinesByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsolinesByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsolinesByTimeAndLevel(*message1,*message2,*message3,*message4,newTime,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time level and geometry. */

int ServiceImplementation::_getGridIsolinesByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsolinesByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsolinesByTimeLevelAndGeometry(*message1,*message2,*message3,*message4,newTime,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines. */

int ServiceImplementation::_getGridIsolines(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridIsolines(sessionId,fileId,messageIndex,contourValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridIsolines(contourValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by geometry. */

int ServiceImplementation::_getGridIsolinesByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridIsolinesByGeometry(sessionId,fileId,messageIndex,contourValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridIsolinesByGeometry(contourValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by grid. */

int ServiceImplementation::_getGridIsolinesByGrid(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridIsolinesByGrid(sessionId,fileId,messageIndex,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridIsolinesByGrid(contourValues,gridWidth,gridHeight,gridLatLonCoordinates,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by level. */

int ServiceImplementation::_getGridIsolinesByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsolinesByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsolinesByLevel(*message1,*message2,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time. */

int ServiceImplementation::_getGridIsolinesByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsolinesByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsolinesByTime(*message1,*message2,newTime,contourValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by level and geometry. */

int ServiceImplementation::_getGridIsolinesByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsolinesByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsolinesByLevelAndGeometry(*message1,*message2,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time and geometry. */

int ServiceImplementation::_getGridIsolinesByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsolinesByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsolinesByTimeAndGeometry(*message1,*message2,newTime,contourValues,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by level and grid. */

int ServiceImplementation::_getGridIsolinesByLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsolinesByLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      if (gridLatLonCoordinates.empty() ||  gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_NUMBER_OF_COORDINATES;

      if (gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_DIMENSIONS;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsolinesByLevelAndGrid(*message1,*message2,newLevel,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time and grid. */

int ServiceImplementation::_getGridIsolinesByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsolinesByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      if (gridLatLonCoordinates.empty() ||  gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_NUMBER_OF_COORDINATES;

      if (gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_DIMENSIONS;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsolinesByTimeAndGrid(*message1,*message2,newTime,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time level and grid. */

int ServiceImplementation::_getGridIsolinesByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridIsolinesByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4, messageIndex4,newTime,newLevel,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      if (gridLatLonCoordinates.empty() ||  gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_NUMBER_OF_COORDINATES;

      if (gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_DIMENSIONS;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridIsolinesByTimeLevelAndGrid(*message1,*message2,*message3,*message4,newTime,newLevel,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid streamlines. */

int ServiceImplementation::_getGridStreamlines(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridStreamlines(sessionId,fileId,messageIndex,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridStreamlines(attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid streamlines by geometry. */

int ServiceImplementation::_getGridStreamlinesByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridStreamlinesByGeometry(sessionId,fileId,messageIndex,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridStreamlinesByGeometry(attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Protected hook: get grid streamlines by grid. */

int ServiceImplementation::_getGridStreamlinesByGrid(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile = getGridFile(fileId);
      if (gridFile == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId);
        if (dataServer)
          return dataServer->getGridStreamlinesByGrid(sessionId,fileId,messageIndex,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message = gridFile->getMessageByIndex(messageIndex);
      if (message == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      message->getGridStreamlinesByGrid(gridWidth,gridHeight,gridLatLonCoordinates,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId",Fmi::to_string(fileId));
       exception.addParameter("MessageIndex",Fmi::to_string(messageIndex));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid streamlines by level. */

int ServiceImplementation::_getGridStreamlinesByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridStreamlinesByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridStreamlinesByLevel(*message1,*message2,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid streamlines by level and geometry. */

int ServiceImplementation::_getGridStreamlinesByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridStreamlinesByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridStreamlinesByLevelAndGeometry(*message1,*message2,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid streamlines by level and grid. */

int ServiceImplementation::_getGridStreamlinesByLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridStreamlinesByLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      if (gridLatLonCoordinates.empty() ||  gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_NUMBER_OF_COORDINATES;

      if (gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_DIMENSIONS;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridStreamlinesByLevelAndGrid(*message1,*message2,newLevel,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid streamlines by time. */

int ServiceImplementation::_getGridStreamlinesByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridStreamlinesByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridStreamlinesByTime(*message1,*message2,newTime,attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid streamlines by time and geometry. */

int ServiceImplementation::_getGridStreamlinesByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridStreamlinesByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridStreamlinesByTimeAndGeometry(*message1,*message2,newTime,attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}









/*! \brief Data Server: Protected hook: get grid streamlines by time and grid. */

int ServiceImplementation::_getGridStreamlinesByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridStreamlinesByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      if (gridLatLonCoordinates.empty() ||  gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_NUMBER_OF_COORDINATES;

      if (gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_DIMENSIONS;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridStreamlinesByTimeAndGrid(*message1,*message2,newTime,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex1));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}







/*! \brief Data Server: Protected hook: get grid streamlines by time and level. */

int ServiceImplementation::_getGridStreamlinesByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridStreamlinesByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridStreamlinesByTimeAndLevel(*message1,*message2,*message3,*message4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid streamlines by time level and geometry. */

int ServiceImplementation::_getGridStreamlinesByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridStreamlinesByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridStreamlinesByTimeLevelAndGeometry(*message1,*message2,*message3,*message4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid streamlines by time level and grid. */

int ServiceImplementation::_getGridStreamlinesByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    try
    {
      if (!isSessionValid(sessionId))
        return Result::INVALID_SESSION;

      GRID::GridFile_sptr gridFile1 = getGridFile(fileId1);
      if (gridFile1 == nullptr)
      {
        ServiceInterface *dataServer = getDataServerByFileId(fileId1);
        if (dataServer)
          return dataServer->getGridStreamlinesByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);

        return Result::FILE_NOT_FOUND;
      }

      GRID::Message *message1 = gridFile1->getMessageByIndex(messageIndex1);
      if (message1 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile2 = getGridFile(fileId2);
      if (gridFile2 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message2 = gridFile2->getMessageByIndex(messageIndex2);
      if (message2 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile3 = getGridFile(fileId3);
      if (gridFile3 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message3 = gridFile3->getMessageByIndex(messageIndex3);
      if (message3 == nullptr)
        return Result::MESSAGE_NOT_FOUND;

      GRID::GridFile_sptr gridFile4 = getGridFile(fileId4);
      if (gridFile4 == nullptr)
        return Result::FILE_NOT_FOUND;

      GRID::Message *message4 = gridFile4->getMessageByIndex(messageIndex4);
      if (message4 == nullptr)
        return Result::MESSAGE_NOT_FOUND;


      if (gridLatLonCoordinates.empty() ||  gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_NUMBER_OF_COORDINATES;

      if (gridWidth == 0 || gridHeight == 0)
        return Result::INVALID_DIMENSIONS;

      GRID::MessageProcessing messageProcessing;
      messageProcessing.getGridStreamlinesByTimeLevelAndGrid(*message1,*message2,*message3,*message4,newTime,newLevel,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);

      return Result::OK;
    }
    catch (...)
    {
       Fmi::rethrow_if_cancelled();
       Fmi::Exception exception(BCP,"Operation failed!",nullptr);
       exception.addParameter("FileId1",Fmi::to_string(fileId1));
       exception.addParameter("MessageIndex1",Fmi::to_string(messageIndex1));
       exception.addParameter("FileId2",Fmi::to_string(fileId2));
       exception.addParameter("MessageIndex2",Fmi::to_string(messageIndex2));
       exception.addParameter("FileId3",Fmi::to_string(fileId3));
       exception.addParameter("MessageIndex3",Fmi::to_string(messageIndex3));
       exception.addParameter("FileId4",Fmi::to_string(fileId4));
       exception.addParameter("MessageIndex4",Fmi::to_string(messageIndex4));
       std::string st = exception.getStackTrace();
       PRINT_DATA(mDebugLog,"%s",st.c_str());
       return Result::UNEXPECTED_EXCEPTION;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Read content list. */

void ServiceImplementation::readContentList(T::ContentInfoList& contentList)
{
  FUNCTION_TRACE
  try
  {
    T::FileId startFileId = 0;
    T::MessageIndex startMessageIndex = 0;
    uint len = 50000;
    uint counter = 0;
    while (len > 0)
    {
      T::ContentInfoList contentInfoList;

      int result = mContentServer->getContentList(mServerSessionId,startFileId,startMessageIndex,50000,contentInfoList);
      if (result != 0)
      {
        Fmi::Exception exception(BCP,"Cannot read the content list from the content storage!");
        exception.addParameter("ServiceResult",ContentServer::getResultString(result));
        throw exception;
      }

      len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *contentInfo = contentInfoList.getContentInfoByIndex(t);
        startFileId = contentInfo->mFileId;
        startMessageIndex = contentInfo->mMessageIndex + 1;
        contentList.addContentInfo(contentInfo->duplicate());
        counter++;
        if ((counter % 10000) == 0)
          PRINT_DATA(mDebugLog,"* Caching content information : %u\n",counter);
      }
    }
    PRINT_DATA(mDebugLog,"* Caching content information : %u\n",counter);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Add file. */

void ServiceImplementation::addFile(T::FileInfo& fileInfo,T::ContentInfoList& contentList)
{
  FUNCTION_TRACE
  try
  {
    if (mShutdownRequested)
      return;

    AutoThreadLock lock(&mThreadLock);

    time_t checkTime = time(nullptr);
    std::string filename;
    if (!mDataDir.empty()  &&  mDataDir != "/")
      filename = mDataDir + "/" + fileInfo.mName;
    else
      filename = fileInfo.mName;

    // A grid file with the same id is replaced by a new one built from the given (current)
    // content records: the file was added again after a delete, often with the same name, or
    // updated, and the positions of its messages may have changed. The old grid file must not be
    // used with the new records, nor the new records with its mapping. Requests in flight keep
    // the old object (and its mapping) alive through their shared pointers.

    mGridFileManager.deleteFileById(fileInfo.mFileId);

    auto *gridFile = new GRID::GridFile();
    gridFile->setFileName(filename);
    gridFile->setFileId(fileInfo.mFileId);
    gridFile->setProducerId(fileInfo.mProducerId);
    gridFile->setGenerationId(fileInfo.mGenerationId);
    gridFile->setSourceId(fileInfo.mSourceId);
    gridFile->setDeletionTime(fileInfo.mDeletionTime);
    gridFile->setProtocol(fileInfo.mProtocol);
    gridFile->setServerType(fileInfo.mServerType);
    gridFile->setServer(fileInfo.mServer);
    gridFile->setSize(fileInfo.mSize);

    if (fileInfo.mFlags & T::FileInfo::Flags::LocalCacheRecommended)
      gridFile->setFlags(GRID::GridFile::Flags::LocalCacheExpected);

    /*
    T::ProducerInfo producerInfo;
    T::GenerationInfo generationInfo;

    if (mVirtualContentEnabled)
    {
      mContentServer->getProducerInfoById(mServerSessionId,fileInfo.mProducerId,producerInfo);
      mContentServer->getGenerationInfoById(mServerSessionId,fileInfo.mGenerationId,generationInfo);
    }
    */


    uint cLen = contentList.getLength();

    if (gridFile->getNumberOfMessages() < cLen)
    {
      for (uint t=0; t<cLen; t++)
      {
        if (mShutdownRequested)
        {
          delete gridFile;
          return;
        }

        T::ContentInfo *info = contentList.getContentInfoByIndex(t);

        GRID::MessageInfo mInfo{};
        mInfo.mFileMemoryPtr = nullptr;
        mInfo.mFilePosition = info->mFilePosition;
        mInfo.mMessageType = info->mFileType;
        mInfo.mMessageSize = info->mMessageSize;
        mInfo.mProducerId = info->mProducerId;
        mInfo.mGenerationId = info->mGenerationId;
        mInfo.mFmiParameterId = info->mFmiParameterId;
        mInfo.mFmiParameterName = stringFactory.create(info->getFmiParameterName());
        mInfo.mFmiParameterLevelId = info->mFmiParameterLevelId;
        mInfo.mParameterLevel = info->mParameterLevel;
        mInfo.mForecastTime = info->mForecastTimeUTC;
        mInfo.mForecastType = info->mForecastType;
        mInfo.mForecastNumber = info->mForecastNumber;
        mInfo.mGeometryId = info->mGeometryId;

        gridFile->newMessage(info->mMessageIndex,mInfo);
      }
    }

    if (gridFile->getModificationTime() == 0)
    {
      // The grid file does not exist.
      delete gridFile;
      return;
    }

    gridFile->setAccessTime(checkTime);
    gridFile->setCheckTime(checkTime);
    mGridFileManager.addFile(gridFile);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("FileId",Fmi::to_string(fileInfo.mFileId));
    exception.addParameter("Filename",mDataDir + "/" + fileInfo.mName);
    throw exception;
  }
}





/*! \brief Data Server: Add the grid file of the full update with its contents (from the full content list, or
           from the content server when the list is empty and the content server is a cache). */

void ServiceImplementation::addFullUpdateFile(T::FileInfo& fileInfo,T::ContentInfoList& fullContentList,uint& counter)
{
  FUNCTION_TRACE
  try
  {
    T::ContentInfoList contentList;
    if (mContentServer->getImplementationType() != ContentServer::Implementation::Cache || fullContentList.getLength() > 0)
      fullContentList.getContentInfoListByFileId(fileInfo.mFileId,contentList);
    else
      mContentServer->getContentListByFileId(mServerSessionId,fileInfo.mFileId,contentList);

    if (contentList.getLength() > 0)
    {
      addFile(fileInfo,contentList);
      counter++;
      if ((counter % 10000) == 0)
        PRINT_DATA(mDebugLog,"* Adding grid files : %u\n",counter);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Add the grid files of a file list of the full update, advancing startFileId past them.
           Failures are logged. Returns false if a shutdown was requested. */

bool ServiceImplementation::addFullUpdateFiles(T::FileInfoList& fileInfoList,T::ContentInfoList& fullContentList,T::FileId& startFileId,uint& counter)
{
  FUNCTION_TRACE
  try
  {
    uint len = fileInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      if (mShutdownRequested)
        return false;

      try
      {
        T::FileInfo *fileInfo = fileInfoList.getFileInfoByIndex(t);
        if (fileInfo->mFileId >= startFileId)
          startFileId = fileInfo->mFileId + 1;

        addFullUpdateFile(*fileInfo,fullContentList,counter);
      }
      catch (...)
      {
        Fmi::Exception exception(BCP,"Operation failed!",nullptr);
        std::string st = exception.getStackTrace();
        PRINT_DATA(mDebugLog,"%s",st.c_str());
      }
    }
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Full update. */

void ServiceImplementation::fullUpdate()
{
  FUNCTION_TRACE
  try
  {
    PRINT_DATA(mDebugLog,"****************** FULL UPDATE START *********************\n");

    // The last event is asked before the content is read: the content added while the content list is read
    // is not necessarily in the list, so its events must be processed after the update (processing the event
    // of a content that is in the list is harmless).

    T::EventInfo eventInfo;

    int result  = mContentServer->getLastEventInfo(mServerSessionId,mServerId,eventInfo);

    T::ContentInfoList fullContentList;
    readContentList(fullContentList);
    fullContentList.sort(T::ContentInfo::ComparisonMethod::file_message);

    if (result == Result::OK)
    {
      mLastProcessedEventId = eventInfo.mEventId;
      mContentServerStartTime = eventInfo.mServerTime;
    }
    else
    if (result == Result::DATA_NOT_FOUND)
    {
      // No events yet: all of the next ones are new. After a restart or a reload of the content
      // server (for example after a switch to another Redis) the ids can start below the old ones.
      mLastProcessedEventId = 0;
      if (eventInfo.mServerTime > 0)
        mContentServerStartTime = eventInfo.mServerTime;
    }

    mEventGap = ContentServer::EventGapState();

    // Removing all file mappings
    mGridFileManager.clear();

    uint counter = 0;
    time_t checkTime = time(nullptr);
    T::FileId startFileId = 0;
    uint len = 50000;
    while (len > 0)
    {
      if (mShutdownRequested)
        return;

      T::FileInfoList fileInfoList;
      int result = mContentServer->getFileInfoList(mServerSessionId,startFileId,50000,fileInfoList);
      if (result != 0)
      {
        PRINT_DATA(mDebugLog,"%s:%d: Cannot get the file list from the content server!",__FILE__,__LINE__);
        PRINT_DATA(mDebugLog,"-- %d : %s\n",result,ContentServer::getResultString(result).c_str());
        return;
      }

      len = fileInfoList.getLength();
      if (!addFullUpdateFiles(fileInfoList,fullContentList,startFileId,counter))
        return;
    }

    PRINT_DATA(mDebugLog,"* Adding grid files : %u\n",counter);

    mGridFileManager.deleteFilesByCheckTime(checkTime);

    mFullUpdateRequired = false;

    PRINT_DATA(mDebugLog,"******************* FULL UPDATE END **********************\n");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event clear. */

void ServiceImplementation::event_clear(T::EventInfo& /*eventInfo*/)
{
  FUNCTION_TRACE
  try
  {
    PRINT_DATA(mDebugLog,"*** Clear event : All content files deleted ****\n");
    mGridFileManager.clear();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event storage clear. */

void ServiceImplementation::event_storageClear(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    mGridFileManager.deleteFilesByStorageId(eventInfo.mId1);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event content server reload. */

void ServiceImplementation::event_contentServerReload(T::EventInfo& /*eventInfo*/)
{
  FUNCTION_TRACE
  try
  {
    mFullUpdateRequired = true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event producer added. */

void ServiceImplementation::event_producerAdded(T::EventInfo& /*eventInfo*/)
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





/*! \brief Data Server: Event producer deleted. */

void ServiceImplementation::event_producerDeleted(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    mGridFileManager.deleteFilesByProducerId(eventInfo.mId1);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event producer updated. */

void ServiceImplementation::event_producerUpdated(T::EventInfo& /*eventInfo*/)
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





/*! \brief Data Server: Event producer list deleted by source id. */

void ServiceImplementation::event_producerListDeletedBySourceId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    mGridFileManager.deleteFilesBySourceId(eventInfo.mId1);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event generation added. */

void ServiceImplementation::event_generationAdded(T::EventInfo& /*eventInfo*/)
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





/*! \brief Data Server: Event generation deleted. */

void ServiceImplementation::event_generationDeleted(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    mGridFileManager.deleteFilesByGenerationId(eventInfo.mId1);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event generation updated. */

void ServiceImplementation::event_generationUpdated(T::EventInfo& /*eventInfo*/)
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





/*! \brief Data Server: Event generation status changed. */

void ServiceImplementation::event_generationStatusChanged(T::EventInfo& /*eventInfo*/)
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





/*! \brief Data Server: Event generation list deleted by producer id. */

void ServiceImplementation::event_generationListDeletedByProducerId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    mGridFileManager.deleteFilesByProducerId(eventInfo.mId1);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event generation list deleted by source id. */

void ServiceImplementation::event_generationListDeletedBySourceId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    mGridFileManager.deleteFilesBySourceId(eventInfo.mId1);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get the file and its content list from the content server. Failures are logged and return false. */

bool ServiceImplementation::getFileAndContentList(T::FileId fileId,T::FileInfo& fileInfo,T::ContentInfoList& contentList)
{
  FUNCTION_TRACE
  try
  {
    int result = mContentServer->getFileInfoById(mServerSessionId,fileId,fileInfo);
    if (result != 0)
    {
      PRINT_DATA(mDebugLog,"%s:%d: Cannot get the file info (fileId=%lu) from the content server\n",__FILE__,__LINE__,fileId);
      PRINT_DATA(mDebugLog,"-- %d : %s\n",result,ContentServer::getResultString(result).c_str());
      return false;
    }

    result = mContentServer->getContentListByFileId(mServerSessionId,fileInfo.mFileId,contentList);
    if (result != 0)
    {
      PRINT_DATA(mDebugLog,"%s:%d: Cannot get the content list (fileId=%lu) from the content server!\n",__FILE__,__LINE__,fileInfo.mFileId);
      PRINT_DATA(mDebugLog,"-- %d : %s\n",result,ContentServer::getResultString(result).c_str());
      return false;
    }
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event file added. */

void ServiceImplementation::event_fileAdded(T::EventInfo& eventInfo,T::EventInfo * /*nextEventInfo*/)
{
  //FUNCTION_TRACE
  try
  {
    //printf("event_fileAdded %u %u\n",eventInfo.mId1,eventInfo.mId2);
    //eventInfo.print(std::cout,0,0);

    uint len = eventInfo.mEventData.length();
    T::FileInfo fileInfo;
    T::ContentInfoList contentList;

    if (len > 0)
      parseFileEventData(eventInfo.mEventData,fileInfo,contentList);
    else
    if (!getFileAndContentList(eventInfo.mId1,fileInfo,contentList))
      return;

    //fileInfo.print(std::cout,0,0);
    if (contentList.getLength() == 0)
    {
      PRINT_DATA(mDebugLog,"%s:%d: Content list is empty (fileId=%lu)!\n",__FILE__,__LINE__,fileInfo.mFileId);
      return;
    }

    addFile(fileInfo,contentList);

    uint cnt = mGridFileManager.getFileCount();
    if ((cnt % 1000) == 0)
      PRINT_DATA(mDebugLog,"** file added %u\n",cnt);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Data Server: Event file deleted. */

void ServiceImplementation::event_fileDeleted(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    auto storageFile = mGridFileManager.getFileByIdNoMapping(eventInfo.mId1);
    if (storageFile)
      storageFile->setDeletionTime(time(nullptr) + 300);

    // mGridFileManager.deleteFileById(eventInfo.mId1);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event file updated. */

void ServiceImplementation::event_fileUpdated(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    // The file was registered again, usually because it has changed: the positions of its
    // messages may have changed too. The grid file is built again from the current content
    // records (addFile replaces the old one), whatever the registered modification time says.

    T::FileInfo fileInfo;
    T::ContentInfoList contentList;
    if (!getFileAndContentList(eventInfo.mId1,fileInfo,contentList))
    {
      mGridFileManager.deleteFileById(eventInfo.mId1);
      return;
    }

    if (contentList.getLength() == 0)
    {
      // The content comes with its own events (or the file is loaded when it is asked for)
      mGridFileManager.deleteFileById(eventInfo.mId1);
      return;
    }

    addFile(fileInfo,contentList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event file list deleted by producer id. */

void ServiceImplementation::event_fileListDeletedByProducerId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    mGridFileManager.deleteFilesByProducerId(eventInfo.mId1);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event file list deleted by generation id. */

void ServiceImplementation::event_fileListDeletedByGenerationId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    mGridFileManager.deleteFilesByGenerationId(eventInfo.mId1);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Data Server: Event file list deleted by source id. */

void ServiceImplementation::event_fileListDeletedBySourceId(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    mGridFileManager.deleteFilesBySourceId(eventInfo.mId1);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event content list deleted by file id. */

void ServiceImplementation::event_contentListDeletedByFileId(T::EventInfo& /*eventInfo*/)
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





/*! \brief Data Server: Event content list deleted by producer id. */

void ServiceImplementation::event_contentListDeletedByProducerId(T::EventInfo& /*eventInfo*/)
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





/*! \brief Data Server: Event content list deleted by generation id. */

void ServiceImplementation::event_contentListDeletedByGenerationId(T::EventInfo& /*eventInfo*/)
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




/*! \brief Data Server: Event content list deleted by source id. */

void ServiceImplementation::event_contentListDeletedBySourceId(T::EventInfo& /*eventInfo*/)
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





/*! \brief Data Server: Event content added. */

void ServiceImplementation::event_contentAdded(T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    //printf("event_contentAdded %u %u\n",eventInfo.mId1,eventInfo.mId2);
    //eventInfo.print(std::cout,0,0);

    T::ContentInfo contentInfo;
    if (eventInfo.mEventData > " ")
      contentInfo.setCsv(eventInfo.mEventData);
    else
    {
      if (mContentServer->getContentInfo(mServerSessionId,eventInfo.mId1,eventInfo.mId2,contentInfo) != Result::OK)
      {
        //printf("--- no found\n");
        return;
      }
    }

    GRID::GridFile_sptr storageFile = mGridFileManager.getFileByIdNoMapping(eventInfo.mId1);

    GRID::GridFile *gridFile = nullptr;
    if (storageFile)
    {
      gridFile = storageFile.get();
      try
      {
        GRID::MessageInfo mInfo{};

        mInfo.mFileMemoryPtr = nullptr;
        mInfo.mFilePosition = contentInfo.mFilePosition;
        mInfo.mMessageType = contentInfo.mFileType;
        mInfo.mMessageSize = contentInfo.mMessageSize;
        mInfo.mProducerId = contentInfo.mProducerId;
        mInfo.mGenerationId = contentInfo.mGenerationId;
        mInfo.mFmiParameterId = contentInfo.mFmiParameterId;
        mInfo.mFmiParameterName = stringFactory.create(contentInfo.getFmiParameterName());
        mInfo.mFmiParameterLevelId = contentInfo.mFmiParameterLevelId;
        mInfo.mParameterLevel = contentInfo.mParameterLevel;
        mInfo.mForecastTime = contentInfo.mForecastTimeUTC;
        mInfo.mForecastType = contentInfo.mForecastType;
        mInfo.mForecastNumber = contentInfo.mForecastNumber;
        mInfo.mGeometryId = contentInfo.mGeometryId;

        gridFile->newMessage(contentInfo.mMessageIndex,mInfo);
      }
      catch (...)
      {
        Fmi::Exception exception(BCP,"Operation failed!",nullptr);
        exception.printError();
      }
    }
    else
    {
      //printf("--- storage file not found\n");
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event content updated. */

void ServiceImplementation::event_contentUpdated(T::EventInfo& /*eventInfo*/)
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





/*! \brief Data Server: Event content deleted. */

void ServiceImplementation::event_contentDeleted(T::EventInfo& /*eventInfo*/)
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





/*! \brief Data Server: Process event. */

void ServiceImplementation::processEvent(T::EventInfo& eventInfo,T::EventInfo *nextEventInfo)
{
  //FUNCTION_TRACE
  try
  {
    //eventInfo.print(std::cout,0,0);
    switch (eventInfo.mType)
    {
      case ContentServer::EventType::UNKNOWN:
        break;

      case ContentServer::EventType::CLEAR:
        event_clear(eventInfo);
        break;

      case ContentServer::EventType::STORAGE_CLEAR:
        event_storageClear(eventInfo);
        break;

      case ContentServer::EventType::CONTENT_SERVER_RELOAD:
        event_contentServerReload(eventInfo);
        break;

      case ContentServer::EventType::PRODUCER_ADDED:
        event_producerAdded(eventInfo);
        break;

      case ContentServer::EventType::PRODUCER_DELETED:
        event_producerDeleted(eventInfo);
        break;

      case ContentServer::EventType::PRODUCER_UPDATED:
        event_producerUpdated(eventInfo);
        break;

      case ContentServer::EventType::PRODUCER_LIST_DELETED_BY_SOURCE_ID:
        event_producerListDeletedBySourceId(eventInfo);
        break;

      case ContentServer::EventType::GENERATION_ADDED:
        event_generationAdded(eventInfo);
        break;

      case ContentServer::EventType::GENERATION_DELETED:
        event_generationDeleted(eventInfo);
        break;

      case ContentServer::EventType::GENERATION_UPDATED:
        event_generationUpdated(eventInfo);
        break;

      case ContentServer::EventType::GENERATION_STATUS_CHANGED:
        event_generationStatusChanged(eventInfo);
        break;

      case ContentServer::EventType::GENERATION_LIST_DELETED_BY_PRODUCER_ID:
        event_generationListDeletedByProducerId(eventInfo);
        break;

      case ContentServer::EventType::GENERATION_LIST_DELETED_BY_SOURCE_ID:
        event_generationListDeletedBySourceId(eventInfo);
        break;

      case ContentServer::EventType::FILE_ADDED:
        event_fileAdded(eventInfo,nextEventInfo);
        break;

      case ContentServer::EventType::FILE_DELETED:
        event_fileDeleted(eventInfo);
        break;

      case ContentServer::EventType::FILE_UPDATED:
        event_fileUpdated(eventInfo);
        break;

      case ContentServer::EventType::FILE_LIST_DELETED_BY_PRODUCER_ID:
        event_fileListDeletedByProducerId(eventInfo);
        break;

      case ContentServer::EventType::FILE_LIST_DELETED_BY_GENERATION_ID:
        event_fileListDeletedByGenerationId(eventInfo);
        break;

      case ContentServer::EventType::FILE_LIST_DELETED_BY_SOURCE_ID:
        event_fileListDeletedBySourceId(eventInfo);
        break;

      case ContentServer::EventType::CONTENT_LIST_DELETED_BY_FILE_ID:
        event_contentListDeletedByFileId(eventInfo);
        break;

      case ContentServer::EventType::CONTENT_LIST_DELETED_BY_PRODUCER_ID:
        event_contentListDeletedByProducerId(eventInfo);
        break;

      case ContentServer::EventType::CONTENT_LIST_DELETED_BY_GENERATION_ID:
        event_contentListDeletedByGenerationId(eventInfo);
        break;

      case ContentServer::EventType::CONTENT_LIST_DELETED_BY_SOURCE_ID:
        event_contentListDeletedBySourceId(eventInfo);
        break;

      case ContentServer::EventType::CONTENT_ADDED:
        event_contentAdded(eventInfo);
        break;

      case ContentServer::EventType::CONTENT_DELETED:
        event_contentDeleted(eventInfo);
        break;

      case ContentServer::EventType::CONTENT_UPDATED:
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




/*! \brief Data Server: Delete the grid files that have not been accessed for a while (checked at the configured
           interval) and the files whose deletion time has passed (checked every 30 seconds). */

void ServiceImplementation::cleanupFiles(time_t currentTime)
{
  FUNCTION_TRACE
  try
  {
    if (mFileCleanup_checkInterval > 0  && (currentTime - mFileCleanup_time) > mFileCleanup_checkInterval)
    {
      mFileCleanup_time = currentTime;
      mGridFileManager.deleteFilesByAccessTime(currentTime - mFileCleanup_age);
    }

    if ((currentTime - mDeletedFileCleanup_time) > 30)
    {
      mGridFileManager.deleteFilesByDeletionTime(currentTime-60);
      mDeletedFileCleanup_time = currentTime;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Fetch and process the events after the last processed event. */

void ServiceImplementation::processNewEvents()
{
  FUNCTION_TRACE
  try
  {
    uint len = 10000;
    while (len > 0)
    {
      // The last processed event is fetched too: it shows whether the content server still
      // retains the events after it (see checkEventGap)
      T::EventInfoList eventInfoList;
      int result = mContentServer->getEventInfoList(mServerSessionId,mServerId,std::max(mLastProcessedEventId,static_cast<T::EventId>(1)),10000,eventInfoList);
      if (result != 0)
      {
        PRINT_DATA(mDebugLog,"%s:%d: Cannot get the event info list from the content server!\n",__FILE__,__LINE__);
        PRINT_DATA(mDebugLog,"-- %d : %s\n",result,ContentServer::getResultString(result).c_str());
        return;
      }

      // The content server may have restarted or switched to another Redis while the events
      // were fetched: its events must not be applied to the files of the old one. The events
      // are applied only if the start time is still the one the files are from; the next round
      // makes the full update.
      T::EventInfo checkInfo;
      result = mContentServer->getLastEventInfo(mServerSessionId,mServerId,checkInfo);
      if (result != Result::OK  &&  result != Result::DATA_NOT_FOUND)
        return;
      if (mContentServerStartTime > 0  &&  checkInfo.mServerTime > mContentServerStartTime)
        return;

      // The events are applied in the order of their ids, also when they become visible in
      // another order (Redis with several writers, PostgreSQL transactions): a delete of a
      // faulty run must never be skipped or overtaken by the add of the corrected one. Only the
      // events before a missing one are applied, and the missing ones are waited for; if they
      // do not appear in time, or can no longer appear, everything is read again.
      if (ContentServer::checkEventGap(eventInfoList,mLastProcessedEventId,mEventGap,mEventGapWaitTime,time(nullptr)) == ContentServer::EventGapAction::Reload)
      {
        PRINT_DATA(mDebugLog,"#### Events %lu.. missing, full update required #######\n",mEventGap.mMissingEventId);
        fullUpdate();
        return;
      }

      // Zero after a gap: the missing events are waited for
      len = eventInfoList.getLength();

      T::EventInfo *it = eventInfoList.getFirstEvent();
      while (it != nullptr)
      {
        processEvent(*it,it->nextItem);
        mLastProcessedEventId = it->mEventId;
        it = it->nextItem;

        if (mShutdownRequested)
          return;
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Process events. */

void ServiceImplementation::processEvents()
{
  //FUNCTION_TRACE
  try
  {
    if (mShutdownRequested)
      return;

    cleanupFiles(time(nullptr));

    if (mFullUpdateRequired)
    {
      fullUpdate();
      return;
    }

    T::EventInfo eventInfo;
    int result = mContentServer->getLastEventInfo(mServerSessionId,mServerId,eventInfo);
    if (result == Result::DATA_NOT_FOUND)
    {
      // A zero start time is unknown (an older remote content server without events)
      if (eventInfo.mServerTime > 0)
      {
        if (mContentServerStartTime > 0 &&  eventInfo.mServerTime > mContentServerStartTime)
        {
          PRINT_DATA(mDebugLog, "#### Content server restart detected, full update required #######\n");
          fullUpdate();
        }
        mContentServerStartTime = eventInfo.mServerTime;
      }
      return;
    }


    if (result == Result::OK)
    {
      // A content server restarted while this server was running numbers its events from one
      // again. When it already has events, the restart is seen only from its newer start time:
      // the full update reads everything again and takes the new last event id.

      if (mContentServerStartTime > 0 &&  eventInfo.mServerTime > mContentServerStartTime)
      {
        PRINT_DATA(mDebugLog, "#### Content server restart detected, full update required #######\n");
        fullUpdate();
        mContentServerStartTime = eventInfo.mServerTime;
        return;
      }

      if (eventInfo.mEventId == mLastProcessedEventId)
      {
        // There are no events to process.
        return;
      }
    }
    else
    {
      // ERROR: getLastEventInfo
      return;
    }

    processNewEvents();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Event processing thread. */

void ServiceImplementation::eventProcessingThread()
{
  FUNCTION_TRACE
  try
  {
    while (!mShutdownRequested)
    {
      try
      {
        mEventProcessingActive = true;
        processEvents();
      }
      catch (...)
      {
        Fmi::Exception exception(BCP,"Operation failed!",nullptr);
        std::string st = exception.getStackTrace();
        PRINT_DATA(mDebugLog,"%s",st.c_str());
      }

      if (!mShutdownRequested)
        boost::this_thread::sleep(boost::posix_time::seconds(1));
    }

    mEventProcessingActive = false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




namespace
{
void getFileNameHash(const char *filename,std::string& hash)
{
  try
  {
    // The path is written into one file name: '/' becomes '_', and '_' and '%' are escaped so
    // that two paths never get the same name. A name too long for the file system is replaced
    // by a hash of the whole path and the end of the name.

    std::string name = "A";
    for (const char *n = filename; *n != '\0'; n++)
    {
      char ch = *n;
      if (ch == '/')
        name += '_';
      else
      if (ch == '_')
        name += "%5F";
      else
      if (ch == '%')
        name += "%25";
      else
        name += ch;
    }

    if (name.length() > 200)
    {
      // FNV-1a
      unsigned long long h = 14695981039346656037ULL;
      for (const char *n = filename; *n != '\0'; n++)
      {
        h ^= static_cast<unsigned char>(*n);
        h *= 1099511628211ULL;
      }
      name = fmt::format("B{:016x}",h) + name.substr(name.length() - 100);
    }

    hash = name;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}
}  // namespace





/*! \brief Data Server: Copy the source file into the cache file. The copy is written into a
           temporary file in the cache directory and renamed over the cache file: a cache file
           may be memory mapped by the grid files of an earlier version of the source file, and
           they must keep reading the old content (a write into a mapped file would change the
           data under their message positions, and a truncation would make them fail with
           SIGBUS). The copy gets the modification time of the source file. Returns true if the
           cache file is now a complete copy of the source file. */

bool ServiceImplementation::copyCacheFile(const char *sourceFile,const struct stat& sourceStat,const std::string& cacheFile,Int64 target_fsize)
{
  FUNCTION_TRACE
  std::string tmpFile = cacheFile + ".tmp" + std::to_string(getpid());
  try
  {
    Int64 source_fsize = sourceStat.st_size;
    PRINT_DATA(mDebugLog,"Copying a file into the local cache:\n");
    PRINT_DATA(mDebugLog,"- source : %s (size: %ld)\n",sourceFile,source_fsize);
    PRINT_DATA(mDebugLog,"- target : %s (size: %ld bytes)\n",cacheFile.c_str(),target_fsize);
    copyFile(sourceFile,tmpFile.c_str(),mShutdownRequested);
    Int64 tmp_fsize = getFileSize(tmpFile.c_str());
    if (source_fsize != tmp_fsize)
    {
      (void)remove(tmpFile.c_str());
      Fmi::Exception exception(BCP,"File copying to the local cache failed!",nullptr);
      exception.addParameter("source-file",sourceFile);
      exception.addParameter("source-file-size",std::to_string(source_fsize));
      exception.addParameter("target-file",cacheFile);
      exception.addParameter("target-file-size",std::to_string(tmp_fsize));
      exception.printError();
      return false;
    }

    const struct timespec times[2] = {sourceStat.st_atim,sourceStat.st_mtim};
    if (utimensat(AT_FDCWD,tmpFile.c_str(),times,0) != 0  ||  rename(tmpFile.c_str(),cacheFile.c_str()) != 0)
    {
      (void)remove(tmpFile.c_str());
      Fmi::Exception exception(BCP,"Cannot take the copy into use in the local cache!",nullptr);
      exception.addParameter("source-file",sourceFile);
      exception.addParameter("target-file",cacheFile);
      exception.addParameter("error",strerror(errno));
      exception.printError();
      return false;
    }
    return true;
  }
  catch (...)
  {
    (void)remove(tmpFile.c_str());
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Copy the grid file into the local cache unless a copy of the same size and modification time exists, and take the
           cache file into use when its size matches. */

void ServiceImplementation::copyToLocalCache(T::FileId fileId,const std::string& filename)
{
  FUNCTION_TRACE
  try
  {
    const char *sourceFile = filename.c_str();
    struct stat sourceStat{};
    if (stat(sourceFile,&sourceStat) != 0  ||  sourceStat.st_size <= 0)
      return;

    Int64 source_fsize = sourceStat.st_size;

    std::string hash;
    getFileNameHash(sourceFile,hash);
    std::string cacheFile = mFileCache_directory + "/" + hash;

    // The cache directory survives restarts, and a file may be replaced by a file of the same
    // size with an older modification time (cp -p, rsync -t). The copy gets the modification
    // time of the source file, and any difference in the size or the time copies it again.

    struct stat cacheStat{};
    Int64 target_fsize = -1;
    bool sameTime = false;
    if (stat(cacheFile.c_str(),&cacheStat) == 0)
    {
      target_fsize = cacheStat.st_size;
      sameTime = (cacheStat.st_mtim.tv_sec == sourceStat.st_mtim.tv_sec  &&  cacheStat.st_mtim.tv_nsec == sourceStat.st_mtim.tv_nsec);
    }

    bool ready = (source_fsize == target_fsize  &&  sameTime);
    if (!ready)
      ready = copyCacheFile(sourceFile,sourceStat,cacheFile,target_fsize);

    if (ready)
    {
      GRID::GridFile_sptr gridFile = mGridFileManager.getFileByIdNoMapping(fileId);
      if (gridFile)
      {
        PRINT_DATA(mDebugLog,"Using the local cache file:\n");
        PRINT_DATA(mDebugLog,"- cache-file : %s (size: %ld)\n",cacheFile.c_str(),target_fsize);
        gridFile->setFlags(gridFile->getFlags() | GRID::GridFile::Flags::LocalCacheReady);
        gridFile->setMappingFileName(cacheFile);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Cache files. */

void ServiceImplementation::cacheFiles(std::map<T::FileId,std::string>& filenames)
{
  FUNCTION_TRACE
  try
  {
    for (auto& filename : filenames)
    {
      if (mShutdownRequested)
        return;

      copyToLocalCache(filename.first,filename.second);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Remove old cache files. */

void ServiceImplementation::removeOldCacheFiles(std::map<T::FileId,std::string>& cachedFilenames)
{
  FUNCTION_TRACE
  try
  {
    // ### Counting hash value for the files that should be in the cache:

    std::set<std::string> hashList;
    for (auto& cachedFilename : cachedFilenames)
    {
      if (mShutdownRequested)
        return;

      const char *cacheFile = cachedFilename.second.c_str();
      std::string hash;
      getFileNameHash(cacheFile,hash);
      hashList.insert(hash);
    }

    // ### Reading actual files that are in the cache directory:

    std::set<std::string> dirList;
    std::vector<std::pair<std::string,std::string>> fileList;
    std::vector<std::string> filePatterns;

    getFileList(mFileCache_directory.c_str(),filePatterns,false,dirList,fileList);

    mFileCache_fileCount = fileList.size();

    // ### Removing files that should not be in the cache directory:

    for (auto& it : fileList)
    {
      if (mShutdownRequested)
        return;

      if (hashList.find(it.second) == hashList.end())
      {
        std::string filePath = mFileCache_directory + "/" + it.second;
        PRINT_DATA(mDebugLog,"Removing cached file: %s\n",filePath.c_str());
        (void)remove(filePath.c_str());
        mFileCache_fileCount--;
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Cache processing thread. */

void ServiceImplementation::cacheProcessingThread()
{
  FUNCTION_TRACE
  try
  {

    while (!mShutdownRequested)
    {
      try
      {
        for (uint t=0;t<20; t++)
        {
          if (!mShutdownRequested)
            boost::this_thread::sleep(boost::posix_time::seconds(1));
        }

        if (mShutdownRequested)
          return;

        // Load list of filenames that needs to be cached (i.e they are not yet cached)

        std::map<T::FileId,std::string> filenames;
        mGridFileManager.getFilesToBeCached(filenames);

        // Copy files to cache

        cacheFiles(filenames);

        // Load list of filenames that should be in the cache now.

        std::map<T::FileId,std::string> cachedFilenames;
        mGridFileManager.getFilesInCache(cachedFilenames);

        // Inform the content server about the files that are currently in the cache. The content
        // server does not switch its search structure before the required files are in the cache.

        std::set<T::FileId> fileIdList;
        for (auto& cachedFilename : cachedFilenames)
          fileIdList.insert(cachedFilename.first);

        mContentServer->updateCachedFiles(mServerSessionId,fileIdList);


        // Remove old files from the cache. We should let the server run for
        // awhile before we start to remove files from the cache. This is because
        // it might take awhile before server gets all necessary information related
        // to the current files.

        if (time(nullptr) > (mStartTime + 600))
        {
          removeOldCacheFiles(cachedFilenames);
        }
      }
      catch (...)
      {
        Fmi::Exception exception(BCP,"Cache processing failure!",nullptr);
        exception.printError();
      }
    }

    mCacheProcessingActive = false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




}
}

