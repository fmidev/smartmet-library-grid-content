#include "ServiceInterface.h"
#include <grid-files/common/CacheStatsCounters.h>
#include <macgyver/Exception.h>
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/common/ShowFunction.h>
#include <grid-files/grib1/GridDefinition.h>
#include <grid-files/grib2/GridDefinition.h>
#include <grid-files/grid/Message.h>
#include <memory>


#define FUNCTION_TRACE FUNCTION_TRACE_OFF



namespace SmartMet
{
namespace DataServer
{


/*! \brief Constructor: initializes a ServiceInterface instance. */

ServiceInterface::ServiceInterface()
{
  FUNCTION_TRACE
  try
  {
    mEnabled = true;
    mDebugLog = nullptr;
    mProcessingLog = nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Destructor. */

ServiceInterface::~ServiceInterface()
{
  FUNCTION_TRACE
  try
  {
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Public API: collects grid-file coordinate-cache statistics into the given map. */

void ServiceInterface::getCacheStats(Fmi::Cache::CacheStatistics& statistics) const
{
  FUNCTION_TRACE
  try
  {
    statistics.insert(std::make_pair("Grid-files::GRIB1_coordinate_latlon_cache", cacheStatsSnapshot(GRIB1::latlonCoordinateCache_stats)));
    statistics.insert(std::make_pair("Grid-files::GRIB1_coordinate_original_cache", cacheStatsSnapshot(GRIB1::originalCoordinateCache_stats)));
    statistics.insert(std::make_pair("Grid-files::GRIB1_coordinate_transform1_cache", cacheStatsSnapshot(GRIB1::transformCache1_stats)));
    statistics.insert(std::make_pair("Grid-files::GRIB1_coordinate_transform2_cache", cacheStatsSnapshot(GRIB1::transformCache2_stats)));
    statistics.insert(std::make_pair("Grid-files::GRIB1_coordinate_transform3_cache", cacheStatsSnapshot(GRIB1::transformCache3_stats)));
    statistics.insert(std::make_pair("Grid-files::GRIB2_coordinate_latlon_cache", cacheStatsSnapshot(GRIB2::latlonCoordinateCache_stats)));
    statistics.insert(std::make_pair("Grid-files::GRIB2_coordinate_original_cache", cacheStatsSnapshot(GRIB2::originalCoordinateCache_stats)));
    statistics.insert(std::make_pair("Grid-files::GRIB2_coordinate_transform1_cache", cacheStatsSnapshot(GRIB2::transformCache1_stats)));
    statistics.insert(std::make_pair("Grid-files::GRIB2_coordinate_transform2_cache", cacheStatsSnapshot(GRIB2::transformCache2_stats)));
    statistics.insert(std::make_pair("Grid-files::GRIB2_coordinate_transform3_cache", cacheStatsSnapshot(GRIB2::transformCache3_stats)));
    statistics.insert(std::make_pair("Grid-files::circle_point_cache", cacheStatsSnapshot(GRID::circlePointCache_stats)));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: adds current state attributes (log status, etc.) to the given attribute node. */

void ServiceInterface::getStateAttributes(std::shared_ptr<T::AttributeNode> parent)
{
  FUNCTION_TRACE
  try
  {
    if (mProcessingLog || mDebugLog)
    {
      auto cLogs = parent->addAttribute("Logs");
      if (mProcessingLog)
      {
        if (mProcessingLog->isEnabled())
          cLogs->addAttribute("Processing Log",mProcessingLog->getFileName());
        else
          cLogs->addAttribute("Processing Log","Disabled");
      }

      if (mDebugLog)
      {
        if (mDebugLog->isEnabled())
          cLogs->addAttribute("Debug Log",mDebugLog->getFileName());
        else
          cLogs->addAttribute("Debug Log","Disabled");
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Public API: returns the debug log instance. */

Log* ServiceInterface::getDebugLog()
{
  FUNCTION_TRACE
  try
  {
    return mDebugLog;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Public API: returns the processing log instance. */

Log* ServiceInterface::getProcessingLog()
{
  FUNCTION_TRACE
  try
  {
    return mProcessingLog;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: sets the processing log instance. */

void ServiceInterface::setProcessingLog(Log *processingLog)
{
  FUNCTION_TRACE
  try
  {
    mProcessingLog = processingLog;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: sets the debug log instance. */

void ServiceInterface::setDebugLog(Log *debugLog)
{
  FUNCTION_TRACE
  try
  {
    mDebugLog = debugLog;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: enables or disables the service. */

void ServiceInterface::setEnabled(bool enabled)
{
  FUNCTION_TRACE
  try
  {
    mEnabled = enabled;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Public API: returns whether the service is enabled. */

bool ServiceInterface::isEnabled()
{
  FUNCTION_TRACE
  try
  {
    return mEnabled;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: requests service shutdown. */

void ServiceInterface::shutdown()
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





/*! \brief Public API: sets the digital elevation model used for terrain-aware operations. */

void  ServiceInterface::setDem(std::shared_ptr<Fmi::DEM> /*dem*/)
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





/*! \brief Public API: sets the land cover dataset used for surface-aware operations. */

void ServiceInterface::setLandCover(std::shared_ptr<Fmi::LandCover> /*landCover*/)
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





/*! \brief Public API: returns grid coordinates for the given file and message in the specified coordinate type. */

int ServiceInterface::getGridCoordinates(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,T::GridCoordinates& coordinates)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridCoordinates(sessionId,fileId,messageIndex,coordinateType,coordinates);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,coordinateType,result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Public API: returns lat/lon coordinates for the grid described by the given geometry attributes. */

int ServiceInterface::getGridLatlonCoordinatesByGeometry(T::SessionId sessionId,T::AttributeList& attributeList,T::GridCoordinates& coordinates)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridLatlonCoordinatesByGeometry(sessionId,attributeList,coordinates);
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,GridCoordinates);result %d;time %f;",__FUNCTION__,sessionId,result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Public API: returns the grid data (header and values) for the given file and message. */

int ServiceInterface::getGridData(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::GridData& data)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridData(sessionId,fileId,messageIndex,data);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,data.mValues.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns the metadata attribute list for the given grid message. */

int ServiceInterface::getGridAttributeList(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridAttributeList(sessionId,fileId,messageIndex,attributeList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,Attribute[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,attributeList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns property settings for the given grid message. */

int ServiceInterface::getGridProperties(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::PropertySettingVec& propertyList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridProperties(sessionId,fileId,messageIndex,propertyList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,PropertySetting[%zu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,propertyList.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns the number of grid files known to the server. */

int ServiceInterface::getGridFileCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridFileCount(sessionId,count);
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%u);result %d;time %f;",__FUNCTION__,sessionId,count,result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns the raw bytes (and section offsets) of the requested grid message. */

int ServiceInterface::getGridMessageBytes(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,std::vector<uchar>& messageBytes,std::vector<uint>& messageSections)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridMessageBytes(sessionId,fileId,messageIndex,messageBytes,messageSections);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,byte[%lu],section[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,messageBytes.size(),messageSections.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns property values (e.g. DEM/land cover) at the given lat/lon coordinates. */

int ServiceInterface::getPropertyValuesByCoordinates(T::SessionId sessionId,const char *propertyName,T::Coordinate_vec& latlonCoordinates,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getPropertyValuesByCoordinates(sessionId,propertyName,latlonCoordinates,values);
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%s,Coordinates[%zu],Values[%zu]);result %d;time %f;",__FUNCTION__,sessionId,propertyName,latlonCoordinates.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns the interpolated grid value at a single point. */

int ServiceInterface::getGridValueByPoint(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueByPoint(sessionId,fileId,messageIndex,coordinateType,x,y,areaInterpolationMethod,modificationOperation,modificationParameters,value);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u,%f,%f,%d,%u,double[%zu],%f);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,coordinateType,x,y,areaInterpolationMethod,modificationOperation,modificationParameters.size(),value,result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns the value at a point interpolated between two levels. */

int ServiceInterface::getGridValueByLevelAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,int level1,T::FileId fileId2,T::MessageIndex messageIndex2,int level2,double newLevel,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueByLevelAndPoint(sessionId,fileId1,messageIndex1,level1,fileId2,messageIndex2,level2,newLevel,coordinateType,x,y,areaInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,value);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%d,%lu,%u,%d,%f,%u,%f,%f,%d,%d,%u,double[%zu],%f);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,level1,fileId2,messageIndex2,level2,newLevel,coordinateType,x,y,areaInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),value,result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns the value at a point interpolated between two time steps (string time). */

int ServiceInterface::getGridValueByTimeAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueByTimeAndPoint(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters,value);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,%u,%f,%f,%d,%d,%u,double[%zu],%f);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters.size(),value,result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns the value at a point interpolated between two time steps (time_t). */

int ServiceInterface::getGridValueByTimeAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueByTimeAndPoint(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters,value);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,%u,%f,%f,%d,%d,%u,double[%zu],%f);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters.size(),value,result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns the value at a point interpolated across time and level (string time). */

int ServiceInterface::getGridValueByTimeLevelAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,int level1,T::FileId fileId2,T::MessageIndex messageIndex2,int level2,T::FileId fileId3,T::MessageIndex messageIndex3,int level3,T::FileId fileId4,T::MessageIndex messageIndex4,int level4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueByTimeLevelAndPoint(sessionId,fileId1,messageIndex1,level1,fileId2,messageIndex2,level2,fileId3,messageIndex3,level3,fileId4,messageIndex4,level4,newTime,newLevel,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,value);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%d,%lu,%u,%d,%lu,%u,%d,%lu,%u,%d,%s,%f,%u,%f,%f,%d,%d,%d,%u,double[%zu],%f);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,level1,fileId2,messageIndex2,level2,fileId3,messageIndex3,level3,fileId4,messageIndex4,level4,newTime.c_str(),newLevel,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),value,result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns the value at a point interpolated across time and level (time_t). */

int ServiceInterface::getGridValueByTimeLevelAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,int level1,T::FileId fileId2,T::MessageIndex messageIndex2,int level2,T::FileId fileId3,T::MessageIndex messageIndex3,int level3,T::FileId fileId4,T::MessageIndex messageIndex4,int level4,time_t newTime,double newLevel,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueByTimeLevelAndPoint(sessionId,fileId1,messageIndex1,level1,fileId2,messageIndex2,level2,fileId3,messageIndex3,level3,fileId4,messageIndex4,level4,newTime,newLevel,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,value);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%d,%lu,%u,%d,%lu,%u,%d,%lu,%u,%d,%ld,%f,%u,%f,%f,%d,%d,%d,%u,double[%zu],%f);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,level1,fileId2,messageIndex2,level2,fileId3,messageIndex3,level3,fileId4,messageIndex4,level4,newTime,newLevel,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),value,result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns grid values within a circular area around (origoX,origoY). */

int ServiceInterface::getGridValueListByCircle(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double origoX,double origoY,double radius,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByCircle(sessionId,fileId,messageIndex,coordinateType,origoX,origoY,radius,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u,%f,%f,%f,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,coordinateType,origoX,origoY,radius,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns values within a circle, level-interpolated between two messages. */

int ServiceInterface::getGridValueListByLevelAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByLevelAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,origoX,origoY,radius,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,%u,%f,%f,%f,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,origoX,origoY,radius,levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns values within a circle, time-interpolated (string time). */

int ServiceInterface::getGridValueListByTimeAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,origoX,origoY,radius,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,%u,%f,%f,%f,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),coordinateType,origoX,origoY,radius,timeInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns values within a circle, time-interpolated (time_t). */

int ServiceInterface::getGridValueListByTimeAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,origoX,origoY,radius,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,%u,%f,%f,%f,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,origoX,origoY,radius,timeInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns values within a circle, time- and level-interpolated (string time). */

int ServiceInterface::getGridValueListByTimeLevelAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeLevelAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,origoX,origoY,radius,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,%u,%f,%f,%f,%d,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,coordinateType,origoX,origoY,radius,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns values within a circle, time- and level-interpolated (time_t). */

int ServiceInterface::getGridValueListByTimeLevelAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeLevelAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,origoX,origoY,radius,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,%u,%f,%f,%f,%d,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,origoX,origoY,radius,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns interpolated grid values at the given list of points. */

int ServiceInterface::getGridValueListByPointList(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByPointList(sessionId,fileId,messageIndex,coordinateType,pointList,areaInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u,Point[%lu],%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,coordinateType,pointList.size(),areaInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns values at a point list with level interpolation between two messages. */

int ServiceInterface::getGridValueListByLevelAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByLevelAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,pointList,areaInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,%u,Point[%lu],%d,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,pointList.size(),areaInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns values at a point list with time interpolation (string time). */

int ServiceInterface::getGridValueListByTimeAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,pointList,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,%u,Point[%lu],%d,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),coordinateType,pointList.size(),areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns values at a point list with time interpolation (time_t). */

int ServiceInterface::getGridValueListByTimeAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,pointList,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,%u,Point[%lu],%d,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,pointList.size(),areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Public API: returns values at a point list with time and level interpolation (string time). */

int ServiceInterface::getGridValueListByTimeLevelAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeLevelAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,pointList,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,%u,Point[%lu],%d,%d,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,coordinateType,pointList.size(),areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by time level and point list. */

int ServiceInterface::getGridValueListByTimeLevelAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeLevelAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,pointList,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,%u,Point[%lu],%d,%d,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,pointList.size(),areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by polygon. */

int ServiceInterface::getGridValueListByPolygon(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByPolygon(sessionId,fileId,messageIndex,coordinateType,polygonPoints,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u,Point[%lu],%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,coordinateType,polygonPoints.size(),modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by level and polygon. */

int ServiceInterface::getGridValueListByLevelAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByLevelAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,polygonPoints,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,%u,Point[%lu],%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,polygonPoints.size(),levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by time and polygon. */

int ServiceInterface::getGridValueListByTimeAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,polygonPoints,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,%u,Point[%lu],%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),coordinateType,polygonPoints.size(),timeInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by time and polygon. */

int ServiceInterface::getGridValueListByTimeAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,polygonPoints,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,%u,Point[%lu],%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,polygonPoints.size(),timeInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by time level and polygon. */

int ServiceInterface::getGridValueListByTimeLevelAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeLevelAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,polygonPoints,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,%u,Point[%lu],%d,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,coordinateType,polygonPoints.size(),timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by time level and polygon. */

int ServiceInterface::getGridValueListByTimeLevelAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeLevelAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,polygonPoints,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,%u,Point[%lu],%d,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,polygonPoints.size(),timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by polygon path. */

int ServiceInterface::getGridValueListByPolygonPath(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByPolygonPath(sessionId,fileId,messageIndex,coordinateType,polygonPath,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u,Polygon[%lu],%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,coordinateType,polygonPath.size(),modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by level and polygon path. */

int ServiceInterface::getGridValueListByLevelAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByLevelAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,polygonPath,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,%u,Polygon[%lu],%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,polygonPath.size(),levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by time and polygon path. */

int ServiceInterface::getGridValueListByTimeAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,polygonPath,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,%u,Polygon[%lu],%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),coordinateType,polygonPath.size(),timeInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by time and polygon path. */

int ServiceInterface::getGridValueListByTimeAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,polygonPath,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,%u,Polygon[%lu],%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,polygonPath.size(),timeInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by time level and polygon path. */

int ServiceInterface::getGridValueListByTimeLevelAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeLevelAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,polygonPath,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,%u,Polygon[%lu],%d,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,coordinateType,polygonPath.size(),timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by time level and polygon path. */

int ServiceInterface::getGridValueListByTimeLevelAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByTimeLevelAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,polygonPath,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,%u,Polygon[%lu],%d,%d,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,polygonPath.size(),timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value list by rectangle. */

int ServiceInterface::getGridValueListByRectangle(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double x1,double y1,double x2,double y2,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueListByRectangle(sessionId,fileId,messageIndex,coordinateType,x1,y1,x2,y2,modificationOperation,modificationParameters,valueList);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u,%f,%f,%f,%f,%u,double[%zu],GridValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,coordinateType,x1,y1,x2,y2,modificationOperation,modificationParameters.size(),valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector. */

int ServiceInterface::getGridValueVector(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVector(sessionId,fileId,messageIndex,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u,double[%zu],ParamValue[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by level. */

int ServiceInterface::getGridValueVectorByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,levelInterpolationMethod,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,%d,%u,double[%zu],ParamValue[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,levelInterpolationMethod,modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by time. */

int ServiceInterface::getGridValueVectorByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,timeInterpolationMethod,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,%d,%u,double[%zu],ParamValue[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),timeInterpolationMethod,modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by time. */

int ServiceInterface::getGridValueVectorByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,timeInterpolationMethod,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,%d,%u,double[%zu],ParamValue[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,timeInterpolationMethod,modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by coordinate list. */

int ServiceInterface::getGridValueVectorByCoordinateList(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByCoordinateList(sessionId,fileId,messageIndex,coordinateType,coordinates,areaInterpolationMethod,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u,Coordinates[%lu],%d,%u,double[%zu],ParamValue[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,coordinateType,coordinates.size(),areaInterpolationMethod,modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by level and coordinate list. */

int ServiceInterface::getGridValueVectorByLevelAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByLevelAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,%u,Coordinates[%lu],Attribute[%u],%u,double[%zu],ParamValue[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,coordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by time and coordinate list. */

int ServiceInterface::getGridValueVectorByTimeAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTimeAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,%u,Coordinates[%lu],Attribute[%u],%u,double[%zu],ParamValue[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),coordinateType,coordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Data Server: Get grid value vector by time and coordinate list. */

int ServiceInterface::getGridValueVectorByTimeAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTimeAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,%u,Coordinates[%lu],Attribute[%u],%u,double[%zu],ParamValue[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,coordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Data Server: Get grid value vector by geometry. */

int ServiceInterface::getGridValueVectorByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByGeometry(sessionId,fileId,messageIndex,attributeList,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,Attribute[%u],%u,double[%zu],ParamValue[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,attributeList.getLength(),modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by rectangle. */

int ServiceInterface::getGridValueVectorByRectangle(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,uint columns,uint rows,double x,double y,double xStep,double yStep,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByRectangle(sessionId,fileId,messageIndex,coordinateType,columns,rows,x,y,xStep,yStep,areaInterpolationMethod,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u,%u,%u,%f,%f,%f,%f,%d,%u,double[%zu],ParamValue[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,coordinateType,columns,rows,x,y,xStep,yStep,areaInterpolationMethod,modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by point. */

int ServiceInterface::getGridValueVectorByPoint(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double x,double y,uint vectorType,uint modificationOperation,double_vec& modificationParameters,double_vec& valueVector)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByPoint(sessionId,fileId,messageIndex,coordinateType,x,y,vectorType,modificationOperation,modificationParameters,valueVector);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u,%f,%f,%u,%u,double[%zu],value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,coordinateType,x,y,vectorType,modificationOperation,modificationParameters.size(),valueVector.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by level and geometry. */

int ServiceInterface::getGridValueVectorByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,attributeList,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,Attribute[%u],%u,double[%zu],value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,attributeList.getLength(),modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by time and geometry. */

int ServiceInterface::getGridValueVectorByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,Attribute[%u],%u,double[%zu],value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),attributeList.getLength(),modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by time and geometry. */

int ServiceInterface::getGridValueVectorByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,Attribute[%u],%u,double[%zu],value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList.getLength(),modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by time and level. */

int ServiceInterface::getGridValueVectorByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,%d,%d,%d,%u,double[%zu],value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by time and level. */

int ServiceInterface::getGridValueVectorByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,%d,%d,%d,%u,double[%zu],value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by time level and geometry. */

int ServiceInterface::getGridValueVectorByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,Attribute[%u],%u,double[%zu],value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,attributeList.getLength(),modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by time level and geometry. */

int ServiceInterface::getGridValueVectorByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,Attribute[%u],%u,double[%zu],value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList.getLength(),modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by time level and coordinate list. */

int ServiceInterface::getGridValueVectorByTimeLevelAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTimeLevelAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,%d,Coordinate[%lu],Attribute[%u],%u,double[%zu],value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,coordinateType,coordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid value vector by time level and coordinate list. */

int ServiceInterface::getGridValueVectorByTimeLevelAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridValueVectorByTimeLevelAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,%d,Coordinate[%lu],Attribute[%u],%u,double[%zu],value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,coordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands. */

int ServiceInterface::getGridIsobands(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobands(sessionId,fileId,messageIndex,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by geometry. */

int ServiceInterface::getGridIsobandsByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByGeometry(sessionId,fileId,messageIndex,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by grid. */

int ServiceInterface::getGridIsobandsByGrid(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByGrid(sessionId,fileId,messageIndex,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,ContourLowValue[%lu],ContourHighValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,contourLowValues.size(),contourHighValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by level. */

int ServiceInterface::getGridIsobandsByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by time. */

int ServiceInterface::getGridIsobandsByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by time. */

int ServiceInterface::getGridIsobandsByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by time and level. */

int ServiceInterface::getGridIsobandsByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by time and level. */

int ServiceInterface::getGridIsobandsByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by time level and geometry. */

int ServiceInterface::getGridIsobandsByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by time level and geometry. */

int ServiceInterface::getGridIsobandsByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by time level and grid. */

int ServiceInterface::getGridIsobandsByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,ContourLowValue[%lu],ContourHighValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,contourLowValues.size(),contourHighValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by time level and grid. */

int ServiceInterface::getGridIsobandsByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,ContourLowValue[%lu],ContourHighValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourLowValues.size(),contourHighValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by level and geometry. */

int ServiceInterface::getGridIsobandsByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by time and geometry. */

int ServiceInterface::getGridIsobandsByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by time and geometry. */

int ServiceInterface::getGridIsobandsByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,ContourLowValue[%lu],ContourHighValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues.size(),contourHighValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by level and grid. */

int ServiceInterface::getGridIsobandsByLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,ContourLowValue[%lu],ContourHighValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourLowValues.size(),contourHighValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isobands by time and grid. */

int ServiceInterface::getGridIsobandsByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,ContourLowValue[%lu],ContourHighValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),contourLowValues.size(),contourHighValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Get grid isobands by time and grid. */

int ServiceInterface::getGridIsobandsByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsobandsByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,ContourLowValue[%lu],ContourHighValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourLowValues.size(),contourHighValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Get grid isolines. */

int ServiceInterface::getGridIsolines(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolines(sessionId,fileId,messageIndex,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by geometry. */

int ServiceInterface::getGridIsolinesByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByGeometry(sessionId,fileId,messageIndex,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by grid. */

int ServiceInterface::getGridIsolinesByGrid(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByGrid(sessionId,fileId,messageIndex,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,ContourValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,contourValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by level. */

int ServiceInterface::getGridIsolinesByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time. */

int ServiceInterface::getGridIsolinesByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time. */

int ServiceInterface::getGridIsolinesByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by level and geometry. */

int ServiceInterface::getGridIsolinesByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time and geometry. */

int ServiceInterface::getGridIsolinesByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time and geometry. */

int ServiceInterface::getGridIsolinesByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by level and grid. */

int ServiceInterface::getGridIsolinesByLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,ContourValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,contourValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time and grid. */

int ServiceInterface::getGridIsolinesByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,ContourValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),contourValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time and grid. */

int ServiceInterface::getGridIsolinesByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,ContourValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,contourValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time and level. */

int ServiceInterface::getGridIsolinesByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time and level. */

int ServiceInterface::getGridIsolinesByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time level and geometry. */

int ServiceInterface::getGridIsolinesByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time level and geometry. */

int ServiceInterface::getGridIsolinesByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,ContourValue[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourValues.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time level and grid. */

int ServiceInterface::getGridIsolinesByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,ContourValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,contourValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid isolines by time level and grid. */

int ServiceInterface::getGridIsolinesByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridIsolinesByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,ContourValue[%lu],%u,%u,Coordinate[%lu],Attribute[%u],%u,double[%zu],ByteData[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,contourValues.size(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),contours.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Get grid streamlines. */

int ServiceInterface::getGridStreamlines(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlines(sessionId,fileId,messageIndex,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by geometry. */

int ServiceInterface::getGridStreamlinesByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByGeometry(sessionId,fileId,messageIndex,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by grid. */

int ServiceInterface::getGridStreamlinesByGrid(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByGrid(sessionId,fileId,messageIndex,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%u,%u,Coordinate[%zu],Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId,messageIndex,gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by level. */

int ServiceInterface::getGridStreamlinesByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Get grid streamlines by level and geometry. */

int ServiceInterface::getGridStreamlinesByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Get grid streamlines by level and grid. */

int ServiceInterface::getGridStreamlinesByLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%f,%u,%u,%zu,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Get grid streamlines by time. */

int ServiceInterface::getGridStreamlinesByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by time. */

int ServiceInterface::getGridStreamlinesByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by time and geometry. */

int ServiceInterface::getGridStreamlinesByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by time and geometry. */

int ServiceInterface::getGridStreamlinesByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by time and grid. */

int ServiceInterface::getGridStreamlinesByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%s,%u,%u,%zu,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime.c_str(),gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Get grid streamlines by time and grid. */

int ServiceInterface::getGridStreamlinesByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%ld,%u,%u,%zu,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by time and level. */

int ServiceInterface::getGridStreamlinesByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Get grid streamlines by time and level. */

int ServiceInterface::getGridStreamlinesByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by time level and geometry. */

int ServiceInterface::getGridStreamlinesByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by time level and geometry. */

int ServiceInterface::getGridStreamlinesByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by time level and grid. */

int ServiceInterface::getGridStreamlinesByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%s,%f,%u,%u,Coordinate[%zu],Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime.c_str(),newLevel,gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get grid streamlines by time level and grid. */

int ServiceInterface::getGridStreamlinesByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getGridStreamlinesByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);
    if (isDataErrorResult(result))
      addDataError();
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%lu,%u,%lu,%u,%lu,%u,%lu,%u,%ld,%f,%u,%u,Coordinate[%zu],Attribute[%u],%u,double[%zu],streamline[%lu]);result %d;time %f;",__FUNCTION__,sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,gridWidth,gridHeight,gridLatLonCoordinates.size(),attributeList.getLength(),modificationOperation,modificationParameters.size(),streamlines.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Get multiple grid values. */

int ServiceInterface::getMultipleGridValues(T::SessionId sessionId,uint modificationOperation,double_vec& modificationParameters,T::ValueRecordList& valueRecordList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getMultipleGridValues(sessionId,modificationOperation,modificationParameters,valueRecordList);
    if (isDataErrorResult(result))
      addDataError();

    // Each record has its own result
    uint len = valueRecordList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ValueRecord *rec = valueRecordList.getValueRecordByIndex(t);
      if (rec != nullptr  &&  isDataErrorResult(rec->mResult))
        addDataError();
    }
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%u,double[%zu],ValueRecord[%u]);result %d;time %f;",__FUNCTION__,sessionId,modificationOperation,modificationParameters.size(),valueRecordList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    addDataError();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





// Notice : If you known the geometryId of the current grid, then you can fetch coordinates
// much faster by using local definitions:
//
//    GRIB2::GridDef_ptr def = Identification::gridDef.getGrib2DefinitionByGeometryId(geometryId);
//    T::Coordinate_vec oridinalCoordinates = def->getGridCoordinates();
//    T::Coordinate_vec latLonCoordinates = def->getGridLatLonCoordinates();

/*! \brief Data Server: Protected hook: get grid coordinates. */

int ServiceInterface::_getGridCoordinates(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::CoordinateType /*coordinateType*/,T::GridCoordinates& /*coordinates*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid latlon coordinates by geometry. */

int ServiceInterface::_getGridLatlonCoordinatesByGeometry(T::SessionId /*sessionId*/,T::AttributeList& /*attributeList*/,T::GridCoordinates& /*coordinates*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid data. */

int ServiceInterface::_getGridData(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::GridData& /*data*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid attribute list. */

int ServiceInterface::_getGridAttributeList(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::AttributeList& /*attributeList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid properties. */

int ServiceInterface::_getGridProperties(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::PropertySettingVec& /*propertyList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid file count. */

int ServiceInterface::_getGridFileCount(T::SessionId /*sessionId*/,uint& /*count*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid message bytes. */

int ServiceInterface::_getGridMessageBytes(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,std::vector<uchar>& /*messageBytes*/,std::vector<uint>& /*messageSections*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get property values by coordinates. */

int ServiceInterface::_getPropertyValuesByCoordinates(T::SessionId /*sessionId*/,const char * /*propertyName*/,T::Coordinate_vec& /*latlonCoordinates*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value by point. */

int ServiceInterface::_getGridValueByPoint(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::CoordinateType /*coordinateType*/,double /*x*/,double /*y*/,short /*areaInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue& /*value*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value by level and point. */

int ServiceInterface::_getGridValueByLevelAndPoint(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,int /*level1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,int /*level2*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,double /*x*/,double /*y*/,short /*areaInterpolationMethod*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue& /*value*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value by time and point. */

int ServiceInterface::_getGridValueByTimeAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueByTimeAndPoint(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters,value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value by time and point. */

int ServiceInterface::_getGridValueByTimeAndPoint(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::CoordinateType /*coordinateType*/,double /*x*/,double /*y*/,short /*areaInterpolationMethod*/,short /*timeInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue& /*value*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value by time level and point. */

int ServiceInterface::_getGridValueByTimeLevelAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,int level1,T::FileId fileId2,T::MessageIndex messageIndex2,int level2,T::FileId fileId3,T::MessageIndex messageIndex3,int level3,T::FileId fileId4,T::MessageIndex messageIndex4,int level4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueByTimeLevelAndPoint(sessionId,fileId1,messageIndex1,level1,fileId2,messageIndex2,level2,fileId3,messageIndex3,level3,fileId4,messageIndex4,level4,newTimeUTC,newLevel,coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value by time level and point. */

int ServiceInterface::_getGridValueByTimeLevelAndPoint(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,int /*level1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,int /*level2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,int /*level3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,int /*level4*/,time_t /*newTime*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,double /*x*/,double /*y*/,short /*areaInterpolationMethod*/,short /*timeInterpolationMethod*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue& /*value*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by circle. */

int ServiceInterface::_getGridValueListByCircle(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::CoordinateType /*coordinateType*/,double /*origoX*/,double /*origoY*/,double /*radius*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by time and circle. */

int ServiceInterface::_getGridValueListByTimeAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueListByTimeAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,coordinateType,origoX,origoY,radius,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time and circle. */

int ServiceInterface::_getGridValueListByTimeAndCircle(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::CoordinateType /*coordinateType*/,double /*origoX*/,double /*origoY*/,double /*radius*/,short /*timeInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by level and circle. */

int ServiceInterface::_getGridValueListByLevelAndCircle(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,double /*origoX*/,double /*origoY*/,double /*radius*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by time level and circle. */

int ServiceInterface::_getGridValueListByTimeLevelAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueListByTimeLevelAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,coordinateType,origoX,origoY,radius,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time level and circle. */

int ServiceInterface::_getGridValueListByTimeLevelAndCircle(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,double /*origoX*/,double /*origoY*/,double /*radius*/,short /*timeInterpolationMethod*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by point list. */

int ServiceInterface::_getGridValueListByPointList(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*pointList*/,short /*areaInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by level and point list. */

int ServiceInterface::_getGridValueListByLevelAndPointList(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*pointList*/,short /*areaInterpolationMethod*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by time and point list. */

int ServiceInterface::_getGridValueListByTimeAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueListByTimeAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,coordinateType,pointList,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time and point list. */

int ServiceInterface::_getGridValueListByTimeAndPointList(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*pointList*/,short /*areaInterpolationMethod*/,short /*timeInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by time level and point list. */

int ServiceInterface::_getGridValueListByTimeLevelAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueListByTimeLevelAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,coordinateType,pointList,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time level and point list. */

int ServiceInterface::_getGridValueListByTimeLevelAndPointList(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*pointList*/,short /*areaInterpolationMethod*/,short /*timeInterpolationMethod*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by polygon. */

int ServiceInterface::_getGridValueListByPolygon(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*polygonPoints*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by level and polygon. */

int ServiceInterface::_getGridValueListByLevelAndPolygon(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*polygonPoints*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by time and polygon. */

int ServiceInterface::_getGridValueListByTimeAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueListByTimeAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,coordinateType,polygonPoints,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time and polygon. */

int ServiceInterface::_getGridValueListByTimeAndPolygon(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*polygonPoints*/,short /*timeInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by time level and polygon. */

int ServiceInterface::_getGridValueListByTimeLevelAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueListByTimeLevelAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,coordinateType,polygonPoints,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time level and polygon. */

int ServiceInterface::_getGridValueListByTimeLevelAndPolygon(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*polygonPoints*/,short /*timeInterpolationMethod*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by polygon path. */

int ServiceInterface::_getGridValueListByPolygonPath(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::CoordinateType /*coordinateType*/,std::vector<std::vector<T::Coordinate>>& /*polygonPath*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by level and polygon path. */

int ServiceInterface::_getGridValueListByLevelAndPolygonPath(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,std::vector<std::vector<T::Coordinate>>& /*polygonPath*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by time and polygon path. */

int ServiceInterface::_getGridValueListByTimeAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueListByTimeAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,coordinateType,polygonPath,timeInterpolationMethod,modificationOperation,modificationParameters,valueList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value list by time and polygon path. */

int ServiceInterface::_getGridValueListByTimeAndPolygonPath(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::CoordinateType /*coordinateType*/,std::vector<std::vector<T::Coordinate>>& /*polygonPath*/,short /*timeInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value list by time level and polygon path. */

int ServiceInterface::_getGridValueListByTimeLevelAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueListByTimeLevelAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,coordinateType,polygonPath,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,valueList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Protected hook: get grid value list by time level and polygon path. */

int ServiceInterface::_getGridValueListByTimeLevelAndPolygonPath(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,std::vector<std::vector<T::Coordinate>>& /*polygonPath*/,short /*timeInterpolationMethod*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get grid value list by rectangle. */

int ServiceInterface::_getGridValueListByRectangle(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::CoordinateType /*coordinateType*/,double /*x1*/,double /*y1*/,double /*x2*/,double /*y2*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::GridValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector. */

int ServiceInterface::_getGridValueVector(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by level. */

int ServiceInterface::_getGridValueVectorByLevel(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by time. */

int ServiceInterface::_getGridValueVectorByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueVectorByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,timeInterpolationMethod,modificationOperation,modificationParameters,values);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by time. */

int ServiceInterface::_getGridValueVectorByTime(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,short /*timeInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by level and coordinate list. */

int ServiceInterface::_getGridValueVectorByLevelAndCoordinateList(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*coordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by level and geometry. */

int ServiceInterface::_getGridValueVectorByLevelAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by time and geometry. */

int ServiceInterface::_getGridValueVectorByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueVectorByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,attributeList,modificationOperation,modificationParameters,values);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by time and geometry. */

int ServiceInterface::_getGridValueVectorByTimeAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by time level and geometry. */

int ServiceInterface::_getGridValueVectorByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueVectorByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,attributeList,modificationOperation,modificationParameters,values);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by time level and geometry. */

int ServiceInterface::_getGridValueVectorByTimeLevelAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by coordinate list. */

int ServiceInterface::_getGridValueVectorByCoordinateList(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*coordinates*/,short /*areaInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by time and coordinate list. */

int ServiceInterface::_getGridValueVectorByTimeAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueVectorByTimeAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Protected hook: get grid value vector by time and coordinate list. */

int ServiceInterface::_getGridValueVectorByTimeAndCoordinateList(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*coordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get grid value vector by geometry. */

int ServiceInterface::_getGridValueVectorByGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by rectangle. */

int ServiceInterface::_getGridValueVectorByRectangle(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::CoordinateType /*coordinateType*/,uint /*columns*/,uint /*rows*/,double /*x*/,double /*y*/,double /*xStep*/,double /*yStep*/,short /*areaInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by time and level. */

int ServiceInterface::_getGridValueVectorByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueVectorByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,modificationParameters,values);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by time and level. */

int ServiceInterface::_getGridValueVectorByTimeAndLevel(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,short /*areaInterpolationMethod*/,short /*timeInterpolationMethod*/,short /*levelInterpolationMethod*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by time level and coordinate list. */

int ServiceInterface::_getGridValueVectorByTimeLevelAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridValueVectorByTimeLevelAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,coordinateType,coordinates,attributeList,modificationOperation,modificationParameters,values);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid value vector by time level and coordinate list. */

int ServiceInterface::_getGridValueVectorByTimeLevelAndCoordinateList(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::CoordinateType /*coordinateType*/,std::vector<T::Coordinate>& /*coordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ParamValue_vec& /*values*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands. */

int ServiceInterface::_getGridIsobands(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands by geometry. */

int ServiceInterface::_getGridIsobandsByGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands by grid. */

int ServiceInterface::_getGridIsobandsByGrid(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines by level. */

int ServiceInterface::_getGridIsolinesByLevel(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::ParamValue_vec& /*contourValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands by level and geometry. */

int ServiceInterface::_getGridIsobandsByLevelAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands by time. */

int ServiceInterface::_getGridIsobandsByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsobandsByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by time. */

int ServiceInterface::_getGridIsobandsByTime(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands by time and geometry. */

int ServiceInterface::_getGridIsobandsByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsobandsByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by time and geometry. */

int ServiceInterface::_getGridIsobandsByTimeAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands by level and grid. */

int ServiceInterface::_getGridIsobandsByLevelAndGrid(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands by time and grid. */

int ServiceInterface::_getGridIsobandsByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsobandsByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by time and grid. */

int ServiceInterface::_getGridIsobandsByTimeAndGrid(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands by time and level. */

int ServiceInterface::_getGridIsobandsByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsobandsByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by time and level. */

int ServiceInterface::_getGridIsobandsByTimeAndLevel(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands by time level and geometry. */

int ServiceInterface::_getGridIsobandsByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsobandsByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,contourLowValues,contourHighValues,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by time level and geometry. */

int ServiceInterface::_getGridIsobandsByTimeLevelAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands by time level and grid. */

int ServiceInterface::_getGridIsobandsByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsobandsByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,contourLowValues,contourHighValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isobands by time level and grid. */

int ServiceInterface::_getGridIsobandsByTimeLevelAndGrid(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines. */

int ServiceInterface::_getGridIsolines(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::ParamValue_vec& /*contourValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines by geometry. */

int ServiceInterface::_getGridIsolinesByGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::ParamValue_vec& /*contourValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines by grid. */

int ServiceInterface::_getGridIsolinesByGrid(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::ParamValue_vec& /*contourValues*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isobands by level. */

int ServiceInterface::_getGridIsobandsByLevel(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::ParamValue_vec& /*contourLowValues*/,T::ParamValue_vec& /*contourHighValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines by time. */

int ServiceInterface::_getGridIsolinesByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsolinesByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,contourValues,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time. */

int ServiceInterface::_getGridIsolinesByTime(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::ParamValue_vec& /*contourValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines by level and geometry. */

int ServiceInterface::_getGridIsolinesByLevelAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::ParamValue_vec& /*contourValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines by time and geometry. */

int ServiceInterface::_getGridIsolinesByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsolinesByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,contourValues,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time and geometry. */

int ServiceInterface::_getGridIsolinesByTimeAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::ParamValue_vec& /*contourValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines by level and grid. */

int ServiceInterface::_getGridIsolinesByLevelAndGrid(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::ParamValue_vec& /*contourValues*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines by time and grid. */

int ServiceInterface::_getGridIsolinesByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsolinesByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time and grid. */

int ServiceInterface::_getGridIsolinesByTimeAndGrid(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::ParamValue_vec& /*contourValues*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines by time and level. */

int ServiceInterface::_getGridIsolinesByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsolinesByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time and level. */

int ServiceInterface::_getGridIsolinesByTimeAndLevel(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::ParamValue_vec& /*contourValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines by time level and geometry. */

int ServiceInterface::_getGridIsolinesByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsolinesByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,contourValues,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time level and geometry. */

int ServiceInterface::_getGridIsolinesByTimeLevelAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::ParamValue_vec& /*contourValues*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid isolines by time level and grid. */

int ServiceInterface::_getGridIsolinesByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridIsolinesByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,contourValues,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,contours);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Data Server: Protected hook: get grid isolines by time level and grid. */

int ServiceInterface::_getGridIsolinesByTimeLevelAndGrid(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::ParamValue_vec& /*contourValues*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*contours*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid streamlines. */

int ServiceInterface::_getGridStreamlines(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid streamlines by geometry. */

int ServiceInterface::_getGridStreamlinesByGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid streamlines by grid. */

int ServiceInterface::_getGridStreamlinesByGrid(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get grid streamlines by level. */

int ServiceInterface::_getGridStreamlinesByLevel(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get grid streamlines by level and geometry. */

int ServiceInterface::_getGridStreamlinesByLevelAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get grid streamlines by level and grid. */

int ServiceInterface::_getGridStreamlinesByLevelAndGrid(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,double /*newLevel*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get grid streamlines by time. */

int ServiceInterface::_getGridStreamlinesByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridStreamlinesByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,attributeList,modificationOperation,modificationParameters,streamlines);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Protected hook: get grid streamlines by time. */

int ServiceInterface::_getGridStreamlinesByTime(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get grid streamlines by time and geometry. */

int ServiceInterface::_getGridStreamlinesByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridStreamlinesByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,attributeList,modificationOperation,modificationParameters,streamlines);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Protected hook: get grid streamlines by time and geometry. */

int ServiceInterface::_getGridStreamlinesByTimeAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get grid streamlines by time and grid. */

int ServiceInterface::_getGridStreamlinesByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,const std::string& newTime,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridStreamlinesByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTimeUTC,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Protected hook: get grid streamlines by time and grid. */

int ServiceInterface::_getGridStreamlinesByTimeAndGrid(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,time_t /*newTime*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get grid streamlines by time and level. */

int ServiceInterface::_getGridStreamlinesByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridStreamlinesByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Protected hook: get grid streamlines by time and level. */

int ServiceInterface::_getGridStreamlinesByTimeAndLevel(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get grid streamlines by time level and geometry. */

int ServiceInterface::_getGridStreamlinesByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridStreamlinesByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,attributeList,modificationOperation,modificationParameters,streamlines);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Protected hook: get grid streamlines by time level and geometry. */

int ServiceInterface::_getGridStreamlinesByTimeLevelAndGeometry(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}




/*! \brief Data Server: Protected hook: get grid streamlines by time level and grid. */

int ServiceInterface::_getGridStreamlinesByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,const std::string& newTime,double newLevel,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    time_t newTimeUTC = utcTimeToTimeT(newTime);
    return _getGridStreamlinesByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTimeUTC,newLevel,gridWidth,gridHeight,gridLatLonCoordinates,attributeList,modificationOperation,modificationParameters,streamlines);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Data Server: Protected hook: get grid streamlines by time level and grid. */

int ServiceInterface::_getGridStreamlinesByTimeLevelAndGrid(T::SessionId /*sessionId*/,T::FileId /*fileId1*/,T::MessageIndex /*messageIndex1*/,T::FileId /*fileId2*/,T::MessageIndex /*messageIndex2*/,T::FileId /*fileId3*/,T::MessageIndex /*messageIndex3*/,T::FileId /*fileId4*/,T::MessageIndex /*messageIndex4*/,time_t /*newTime*/,double /*newLevel*/,uint /*gridWidth*/,uint /*gridHeight*/,std::vector<T::Coordinate>& /*gridLatLonCoordinates*/,T::AttributeList& /*attributeList*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ByteData_vec& /*streamlines*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get multiple grid values. */

int ServiceInterface::_getMultipleGridValues(T::SessionId /*sessionId*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,T::ValueRecordList& /*valueRecordList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Data Server: Protected hook: get grid value vector by point. */

int ServiceInterface::_getGridValueVectorByPoint(T::SessionId /*sessionId*/,T::FileId /*fileId*/,T::MessageIndex /*messageIndex*/,T::CoordinateType /*coordinateType*/,double /*x*/,double /*y*/,uint /*vectorType*/,uint /*modificationOperation*/,double_vec& /*modificationParameters*/,double_vec& /*valueVector*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}



}
}

