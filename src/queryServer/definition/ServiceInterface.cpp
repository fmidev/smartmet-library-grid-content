#include "ServiceInterface.h"
#include "QueryConfigurator.h"
#include "../../dataServer/definition/ServiceResults.h"
#include <macgyver/Exception.h>
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/common/ShowFunction.h>
#include <macgyver/StringConversion.h>
#include <fmt/format.h>
#include <string>


#define FUNCTION_TRACE FUNCTION_TRACE_OFF


namespace SmartMet
{
namespace QueryServer
{


/*! \brief Query Server: Constructor. */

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





/*! \brief Query Server: Destructor. */

ServiceInterface::~ServiceInterface()
{
  FUNCTION_TRACE
  try
  {
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.printError();
  }
}





/*! \brief Query Server: Get debug log. */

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




/*! \brief Query Server: Get processing log. */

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





/*! \brief Query Server: Set debug log. */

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





/*! \brief Query Server: Get cache stats. */

void ServiceInterface::getCacheStats(Fmi::Cache::CacheStatistics& /*statistics*/) const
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





/*! \brief Query Server: Get state attributes. */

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




/*! \brief Query Server: Set processing log. */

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





/*! \brief Query Server: Set dem. */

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





/*! \brief Query Server: Set land cover. */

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





/*! \brief Query Server: Set enabled. */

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




/*! \brief Query Server: Is enabled. */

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





/*! \brief Query Server: Shutdown. */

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





/*! \brief Query Server: Execute query. */

int ServiceInterface::executeQuery(T::SessionId sessionId,Query& query)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    unsigned long long dataErrors = DataServer::getDataErrorCount();
    int result = _executeQuery(sessionId,query);
    UInt64 requestTime = getTime() - timeStart;

    // A remote query server reports its data server errors in the query: count them in this
    // thread too, so that the caller sees them as the errors of a local data server
    if ((query.mFlags & Query::Flags::DataServerError) != 0  &&  DataServer::getDataErrorCount() == dataErrors)
      DataServer::addDataError();

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,Query);result %d;time %f;",__FUNCTION__,sessionId,result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Get producer list. */

int ServiceInterface::getProducerList(T::SessionId sessionId,string_vec& producerList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getProducerList(sessionId,producerList);
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,producer[%lu]);result %d;time %f;",__FUNCTION__,sessionId,producerList.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Get values by grid point. */

int ServiceInterface::getValuesByGridPoint(T::SessionId sessionId,T::ContentInfoList& contentInfoList,T::CoordinateType coordinateType,double x,double y,short interpolationMethod,T::GridPointValueList& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getValuesByGridPoint(sessionId,contentInfoList,coordinateType,x,y,interpolationMethod,valueList);
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,ContentInfo[%u],%u,%f,%f,%d,GridPointValue[%u]);result %d;time %f;",__FUNCTION__,sessionId,contentInfoList.getLength(),coordinateType,x,y,interpolationMethod,valueList.getLength(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Get parameter value by point and time. */

int ServiceInterface::getParameterValueByPointAndTime(T::SessionId sessionId,const std::string& producer,const std::string& parameter,T::CoordinateType coordinateType,double x,double y,const std::string& timeString,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,T::ParamValue& value)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getParameterValueByPointAndTime(sessionId,producer,parameter,coordinateType,x,y,timeString,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,value);
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%s,%s,%u,%f,%f,%s,%d,%d,%d,%f);result %d;time %f;",__FUNCTION__,sessionId,producer.c_str(),parameter.c_str(),coordinateType,x,y,timeString.c_str(),areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,value,result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Get parameter values by point list and time. */

int ServiceInterface::getParameterValuesByPointListAndTime(T::SessionId sessionId,const std::string& producer,const std::string& parameter,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,const std::string& timeString,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,std::vector<T::ParamValue>& valueList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getParameterValuesByPointListAndTime(sessionId,producer,parameter,coordinateType,coordinates,timeString,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,valueList);
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%s,%s,%u,Coordinate[%lu],%s,%d,%d,%d,Value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,producer.c_str(),parameter.c_str(),coordinateType,coordinates.size(),timeString.c_str(),areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,valueList.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Get parameter values by point and time list. */

int ServiceInterface::getParameterValuesByPointAndTimeList(T::SessionId sessionId,const std::string& producer,const std::string& parameter,T::CoordinateType coordinateType,double x,double y,std::vector<std::string>& times,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getParameterValuesByPointAndTimeList(sessionId,producer,parameter,coordinateType,x,y,times,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,values);
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%s,%s,%u,%f,%f,Time[%lu],%d,%d,%d,Value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,producer.c_str(),parameter.c_str(),coordinateType,x,y,times.size(),areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Get parameter vertical value vector by point and time. */

int ServiceInterface::getParameterVerticalValueVectorByPointAndTime(T::SessionId sessionId,const std::string& producer,const std::string& parameter,T::CoordinateType coordinateType,double x,double y,const std::string& timeString,short areaInterpolationMethod,short timeInterpolationMethod,T::ParamValue_vec& values,std::vector<T::ParamLevel>& paramLevelList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getParameterVerticalValueVectorByPointAndTime(sessionId,producer,parameter,coordinateType,x,y,timeString,areaInterpolationMethod,timeInterpolationMethod,values,paramLevelList);
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%s,%s,%u,%f,%f,%s,%d,%d,ParamValue[%zu],ParamLevel[%zu]);result %d;time %f;",__FUNCTION__,sessionId,producer.c_str(),parameter.c_str(),coordinateType,x,y,timeString.c_str(),areaInterpolationMethod,timeInterpolationMethod,values.size(),paramLevelList.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Get parameter vertical value vector by point list and time. */

int ServiceInterface::getParameterVerticalValueVectorByPointListAndTime(T::SessionId sessionId,const std::string& producer,const std::string& parameter,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,const std::string& timeString,short areaInterpolationMethod,short timeInterpolationMethod,T::ParamValue_vec& values,std::vector<T::ParamLevel>& paramLevelList)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getParameterVerticalValueVectorByPointListAndTime(sessionId,producer,parameter,coordinateType,coordinates,timeString,areaInterpolationMethod,timeInterpolationMethod,values,paramLevelList);
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%s,%s,%u,Coordinate[%zu],%s,%d,%d,ParamValue[%zu],ParamLevel[%zu]);result %d;time %f;",__FUNCTION__,sessionId,producer.c_str(),parameter.c_str(),coordinateType,coordinates.size(),timeString.c_str(),areaInterpolationMethod,timeInterpolationMethod,values.size(),paramLevelList.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Query Server: Get parameter value vector by geometry and time. */

int ServiceInterface::getParameterValueVectorByGeometryAndTime(T::SessionId sessionId,const std::string& producer,const std::string& parameter,const std::string& timeString,T::AttributeList& attributeList,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return Result::SERVICE_DISABLED;

    UInt64 timeStart = getTime();
    int result = _getParameterValueVectorByGeometryAndTime(sessionId,producer,parameter,timeString,attributeList,values);
    UInt64 requestTime = getTime() - timeStart;

    PRINT_EVENT_LINE(mProcessingLog,"%s(%lu,%s,%s,%s,Attribute[%u],Value[%lu]);result %d;time %f;",__FUNCTION__,sessionId,producer.c_str(),parameter.c_str(),timeString.c_str(),attributeList.getLength(),values.size(),result,C_DOUBLE(requestTime) / 1000000);
    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Protected hook: execute query. */

int ServiceInterface::_executeQuery(T::SessionId /*sessionId*/,Query& /*query*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Query Server: Protected hook: get producer list. */

int ServiceInterface::_getProducerList(T::SessionId /*sessionId*/,string_vec& /*producerList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Query Server: Protected hook: get values by grid point. */

int ServiceInterface::_getValuesByGridPoint(T::SessionId /*sessionId*/,T::ContentInfoList& /*contentInfoList*/,T::CoordinateType /*coordinateType*/,double /*x*/,double /*y*/,short /*interpolationMethod*/,T::GridPointValueList& /*valueList*/)
{
  throw Fmi::Exception(BCP,"Implementation required!");
}





/*! \brief Query Server: Protected hook: get parameter value by point and time. */

int ServiceInterface::_getParameterValueByPointAndTime(T::SessionId sessionId,const std::string& producer,const std::string& parameter,T::CoordinateType coordinateType,double x,double y,const std::string& timeString,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,T::ParamValue& value)
{
  FUNCTION_TRACE
  try
  {
    T::AttributeList attributeList;

    // An exact time: "starttime" would be rounded up to the next full timestep (one hour by
    // default), so 10:20 returned the 11:00 value and no time interpolation was ever done
    attributeList.addAttribute("timelist",timeString);
    attributeList.addAttribute("producer",producer);
    attributeList.addAttribute("param",parameter);
    attributeList.addAttribute("areaInterpolationMethod",Fmi::to_string(areaInterpolationMethod));
    attributeList.addAttribute("timeInterpolationMethod",Fmi::to_string(timeInterpolationMethod));
    attributeList.addAttribute("levelInterpolationMethod",Fmi::to_string(levelInterpolationMethod));

    QueryConfigurator configurator;

    Query query;
    configurator.configure(query,attributeList);

    query.mCoordinateType = coordinateType;
    T::Coordinate_vec cc;
    cc.emplace_back(x,y);
    query.mAreaCoordinates.emplace_back(cc);

    int result = _executeQuery(sessionId,query);
    if (result != 0)
      return result;

    if (query.mQueryParameterList.size() == 1  &&  query.mQueryParameterList[0].mValueList.size() == 1  &&  query.mQueryParameterList[0].mValueList[0]->mValueList.getLength() == 1)
    {
      auto *valuePtr = query.mQueryParameterList[0].mValueList[0]->mValueList.getGridValuePtrByIndex(0);
      if (valuePtr != nullptr)
      {
        value = valuePtr->mValue;
        return 0;
      }
    }

    value = ParamValueMissing;
    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Protected hook: get parameter values by point list and time. */

int ServiceInterface::_getParameterValuesByPointListAndTime(T::SessionId sessionId,const std::string& producer,const std::string& parameter,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,const std::string& timeString,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,std::vector<T::ParamValue>& valueList)
{
  FUNCTION_TRACE
  try
  {
    T::AttributeList attributeList;

    // An exact time: "starttime" would be rounded up to the next full timestep (one hour by
    // default), so 10:20 returned the 11:00 value and no time interpolation was ever done
    attributeList.addAttribute("timelist",timeString);
    attributeList.addAttribute("producer",producer);
    attributeList.addAttribute("param",parameter);
    attributeList.addAttribute("areaInterpolationMethod",Fmi::to_string(areaInterpolationMethod));
    attributeList.addAttribute("timeInterpolationMethod",Fmi::to_string(timeInterpolationMethod));
    attributeList.addAttribute("levelInterpolationMethod",Fmi::to_string(levelInterpolationMethod));

    QueryConfigurator configurator;

    Query query;
    configurator.configure(query,attributeList);

    query.mCoordinateType = coordinateType;
    query.mAreaCoordinates.emplace_back(coordinates);

    int result = _executeQuery(sessionId,query);
    if (result != 0)
      return result;

    if (query.mQueryParameterList.size() == 1  &&  query.mQueryParameterList[0].mValueList.size() == 1  &&  query.mQueryParameterList[0].mValueList[0]->mValueList.getLength() == coordinates.size())
    {
      uint len = query.mQueryParameterList[0].mValueList[0]->mValueList.getLength();
      for (uint t=0; t<len; t++)
      {
        auto *valuePtr = query.mQueryParameterList[0].mValueList[0]->mValueList.getGridValuePtrByIndex(t);
        if (valuePtr != nullptr)
          valueList.emplace_back(valuePtr->mValue);
        else
          valueList.emplace_back(ParamValueMissing);
      }
    }
    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Protected hook: get parameter values by point and time list. */

int ServiceInterface::_getParameterValuesByPointAndTimeList(T::SessionId sessionId,const std::string& producer,const std::string& parameter,T::CoordinateType coordinateType,double x,double y,std::vector<std::string>& times,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    T::AttributeList attributeList;

    std::string tmp;
    for (auto& time : times)
    {
      if (!tmp.empty())
        tmp += ",";

      tmp += time;
    }

    attributeList.addAttribute("timelist",tmp);
    attributeList.addAttribute("producer",producer);
    attributeList.addAttribute("param",parameter);
    attributeList.addAttribute("areaInterpolationMethod",Fmi::to_string(areaInterpolationMethod));
    attributeList.addAttribute("timeInterpolationMethod",Fmi::to_string(timeInterpolationMethod));
    attributeList.addAttribute("levelInterpolationMethod",Fmi::to_string(levelInterpolationMethod));

    QueryConfigurator configurator;

    Query query;
    configurator.configure(query,attributeList);
    query.mCoordinateType = coordinateType;

    T::Coordinate_vec cc;
    cc.emplace_back(x,y);
    query.mAreaCoordinates.emplace_back(cc);

    int result = _executeQuery(sessionId,query);
    if (result != 0)
      return result;

    uint len =  query.mForecastTimeList.size();
    if (query.mQueryParameterList.size() == 1  &&  query.mQueryParameterList[0].mValueList.size() == len)
    {
      for (auto& it : query.mQueryParameterList[0].mValueList)
      {
        auto *valuePtr = it->mValueList.getGridValuePtrByIndex(0);
        if (valuePtr != nullptr)
          values.emplace_back(valuePtr->mValue);
        else
          values.emplace_back(ParamValueMissing);
      }
    }
    else
    {
      for (uint t=0; t<len; t++)
      {
        values.emplace_back(ParamValueMissing);
      }
    }

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Protected hook: get parameter vertical value vector by point and time. */

int ServiceInterface::_getParameterVerticalValueVectorByPointAndTime(T::SessionId sessionId,const std::string& producer,const std::string& parameter,T::CoordinateType coordinateType,double x,double y,const std::string& timeString,short areaInterpolationMethod,short timeInterpolationMethod,T::ParamValue_vec& values,std::vector<T::ParamLevel>& paramLevelList)
{
  FUNCTION_TRACE
  try
  {
    T::AttributeList attributeList;

    // An exact time: "starttime" would be rounded up to the next full timestep (one hour by
    // default), so 10:20 returned the 11:00 value and no time interpolation was ever done
    attributeList.addAttribute("timelist",timeString);
    attributeList.addAttribute("producer",producer);
    attributeList.addAttribute("param",parameter);
    attributeList.addAttribute("areaInterpolationMethod",Fmi::to_string(areaInterpolationMethod));
    attributeList.addAttribute("timeInterpolationMethod",Fmi::to_string(timeInterpolationMethod));
    //attributeList.addAttribute("levelInterpolationMethod",Fmi::to_string(levelInterpolationMethod));

    QueryConfigurator configurator;

    Query query;
    configurator.configure(query,attributeList);

    query.mCoordinateType = coordinateType;
    T::Coordinate_vec cc;
    cc.emplace_back(x,y);
    query.mAreaCoordinates.emplace_back(cc);

    if (query.mQueryParameterList.size() == 1)
    {
      query.mQueryParameterList[0].mType = QueryParameter::Type::VerticalVector;
    }

    int result = _executeQuery(sessionId,query);
    if (result != 0)
      return result;

    if (query.mQueryParameterList.size() == 1 &&  query.mQueryParameterList[0].mValueList.size() == 1)
    {
      values = (*query.mQueryParameterList[0].mValueList[0]).mValueVector;
      paramLevelList = query.mQueryParameterList[0].mParameterLevels;
      return 0;
    }

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Query Server: Protected hook: get parameter vertical value vector by point list and time. */

int ServiceInterface::_getParameterVerticalValueVectorByPointListAndTime(T::SessionId sessionId,const std::string& producer,const std::string& parameter,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,const std::string& timeString,short areaInterpolationMethod,short timeInterpolationMethod,T::ParamValue_vec& values,std::vector<T::ParamLevel>& paramLevelList)
{
  FUNCTION_TRACE
  try
  {
    T::AttributeList attributeList;

    // An exact time: "starttime" would be rounded up to the next full timestep (one hour by
    // default), so 10:20 returned the 11:00 value and no time interpolation was ever done
    attributeList.addAttribute("timelist",timeString);
    attributeList.addAttribute("producer",producer);
    attributeList.addAttribute("param",parameter);
    attributeList.addAttribute("areaInterpolationMethod",Fmi::to_string(areaInterpolationMethod));
    attributeList.addAttribute("timeInterpolationMethod",Fmi::to_string(timeInterpolationMethod));
    //attributeList.addAttribute("levelInterpolationMethod",Fmi::to_string(levelInterpolationMethod));

    QueryConfigurator configurator;

    Query query;
    configurator.configure(query,attributeList);

    query.mCoordinateType = coordinateType;
    query.mAreaCoordinates.emplace_back(coordinates);

    if (query.mQueryParameterList.size() == 1)
    {
      query.mQueryParameterList[0].mType = QueryParameter::Type::VerticalVector;
    }

    int result = _executeQuery(sessionId,query);
    if (result != 0)
      return result;

    if (query.mQueryParameterList.size() == 1 &&  query.mQueryParameterList[0].mValueList.size() == 1)
    {
      values = (*query.mQueryParameterList[0].mValueList[0]).mValueVector;
      paramLevelList = query.mQueryParameterList[0].mParameterLevels;
      return 0;
    }

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Query Server: Protected hook: get parameter value vector by geometry and time. */

int ServiceInterface::_getParameterValueVectorByGeometryAndTime(T::SessionId sessionId,const std::string& producer,const std::string& parameter,const std::string& timeString,T::AttributeList& attributeList,T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    T::AttributeList qAttributeList;

    // An exact time: "starttime" would be rounded up to the next full timestep (one hour by
    // default), so 10:20 returned the 11:00 value and no time interpolation was ever done
    qAttributeList.addAttribute("timelist",timeString);
    qAttributeList.addAttribute("producer",producer);
    qAttributeList.addAttribute("param",parameter);

    QueryConfigurator configurator;

    Query query;
    configurator.configure(query,qAttributeList);

    if (query.mQueryParameterList.size() == 1)
    {
      query.mQueryParameterList[0].mType = QueryParameter::Type::Vector;
      query.mQueryParameterList[0].mLocationType = QueryParameter::LocationType::Geometry;
    }

    uint len = attributeList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::Attribute *attr = attributeList.getAttributeByIndex(t);
      if (attr != nullptr)
        query.mAttributeList.addAttribute(attr->mName,attr->mValue);
    }


    int result = _executeQuery(sessionId,query);
    if (result != 0)
      return result;


    if (query.mQueryParameterList.size() == 1  &&  query.mQueryParameterList[0].mValueList.size() == 1)
    {
      values = (*query.mQueryParameterList[0].mValueList[0]).mValueVector;
    }

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}

}
}

