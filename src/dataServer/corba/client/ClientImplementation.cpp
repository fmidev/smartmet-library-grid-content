#include "ClientImplementation.h"
#include <macgyver/Exception.h>
#include <omniORB4/CORBA.h>
#include <cstdio>
#include "../convert/Converter.h"
#include <fmt/format.h>
#include <string>


namespace SmartMet
{
namespace DataServer
{
namespace Corba
{

#define CATCH_EXCEPTION \
  catch (CORBA::TRANSIENT&)\
  {\
    Fmi::Exception exception(BCP, "Caught system exception TRANSIENT -- unable to connect the server!");\
    throw exception;\
  }\
  catch (CORBA::SystemException& ex)\
  {\
    std::string msg = fmt::format("Caught a CORBA::{}\n", ex._name());\
    Fmi::Exception exception(BCP, msg);\
    throw exception;\
  }\
  catch (CORBA::Exception& ex)\
  {\
    std::string msg = fmt::format("Exception CORBA::{}\n", ex._name());\
    Fmi::Exception exception(BCP, msg);\
    throw exception;\
  }\
  catch (omniORB::fatalException& fe)\
  {\
    std::string msg = fmt::format("Caught omniORB::fatalException:{}\n", fe.errmsg());\
    Fmi::Exception exception(BCP, msg);\
    throw exception;\
  }\
  catch (...)\
  {\
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);\
  }




/*! \brief Data Server: Constructor. */

ClientImplementation::ClientImplementation()
{
  try
  {
    mInitialized = false;
    mService = nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Data Server: Destructor. */

ClientImplementation::~ClientImplementation()
{
  try
  {
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Data Server: Init. */

void ClientImplementation::init(std::string serviceIor)
{
  try
  {
    mServiceIor = serviceIor;

    int argc = 2;
    char *argv[] = { const_cast<char*>("-ORBgiopMaxMsgSize"),const_cast<char*>("500000000") };
    CORBA::ORB_var orb = CORBA::ORB_init(argc,argv);

    CORBA::Object_var obj;
    obj = orb->string_to_object(serviceIor.c_str());

    mService = DataServer::Corba::ServiceInterface::_narrow(obj);

    if (CORBA::is_nil(mService))
    {
      Fmi::Exception exception(BCP,"Can't narrow reference to type DataServer::Corba::ServiceInterace (or it was nil)!");
      throw exception;
    }

    omniORB::setClientCallTimeout(3600000);

    mInitialized = true;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid coordinates. */

int ClientImplementation::_getGridCoordinates(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,T::GridCoordinates& coordinates)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::GridCoordinates_var corbaGridCoordinates;

    int result = mService->getGridCoordinates(sessionId,fileId,messageIndex,coordinateType,corbaGridCoordinates);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridCoordinates,coordinates);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid latlon coordinates by geometry. */

int ClientImplementation::_getGridLatlonCoordinatesByGeometry(T::SessionId sessionId,T::AttributeList& attributeList,T::GridCoordinates& coordinates)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::GridCoordinates_var corbaGridCoordinates;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);

    int result = mService->getGridLatlonCoordinatesByGeometry(sessionId,corbaAttributeList,corbaGridCoordinates);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaGridCoordinates,coordinates);
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid data. */

int ClientImplementation::_getGridData(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::GridData& data)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::GridData_var corbaGridData;

    int result = mService->getGridData(sessionId,fileId,messageIndex,corbaGridData);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridData,data);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid attribute list. */

int ClientImplementation::_getGridAttributeList(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::AttributeRecList_var corbaAttributeList;

    int result = mService->getGridAttributeList(sessionId,fileId,messageIndex,corbaAttributeList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid properties. */

int ClientImplementation::_getGridProperties(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::PropertySettingVec& propertyList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::PropertySettingList_var corbaPropertySettingList;

    int result = mService->getGridProperties(sessionId,fileId,messageIndex,corbaPropertySettingList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaPropertySettingList,propertyList);

    return result;
  }
  CATCH_EXCEPTION
}




/*! \brief Data Server: Protected hook: get grid file count. */

int ClientImplementation::_getGridFileCount(T::SessionId sessionId,uint& count)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::UInt32 corbaCount = 0;

    int result = mService->getGridFileCount(sessionId,corbaCount);

    if (result == 0)
      count = corbaCount;

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid message bytes. */

int ClientImplementation::_getGridMessageBytes(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,std::vector<uchar>& messageBytes,std::vector<uint>& messageSections)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteData_var corbaMessageBytes;
    C::UInt32List_var corbaMessageSections;


    int result = mService->getGridMessageBytes(sessionId,fileId,messageIndex,corbaMessageBytes,corbaMessageSections);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaMessageBytes,messageBytes);
      DataServer::Corba::Converter::convert(corbaMessageSections,messageSections);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get property values by coordinates. */

int ClientImplementation::_getPropertyValuesByCoordinates(T::SessionId sessionId,const char *propertyName,T::Coordinate_vec& latlonCoordinates,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();

    DataServer::Corba::Converter::convert(latlonCoordinates,corbaCoordinates);

    int result = mService->getPropertyValuesByCoordinates(sessionId,propertyName,corbaCoordinates,corbaValues);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaValues,values);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value by point. */

int ClientImplementation::_getGridValueByPoint(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    SmartMet::C::ParameterValue corbaValue = 0;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueByPoint(sessionId,fileId,messageIndex,(CORBA::Octet)coordinateType,x,y,(CORBA::Short)areaInterpolationMethod,modificationOperation,corbaModParams,corbaValue);

    if (result == 0)
      value = corbaValue;

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value by level and point. */

int ClientImplementation::_getGridValueByLevelAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,int level1,T::FileId fileId2,T::MessageIndex messageIndex2,int level2,double newLevel,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    SmartMet::C::ParameterValue corbaValue = 0;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueByLevelAndPoint(sessionId,fileId1,messageIndex1,level1,fileId2,messageIndex2,level2,newLevel,(CORBA::Octet)coordinateType,x,y,areaInterpolationMethod,levelInterpolationMethod,modificationOperation,corbaModParams,corbaValue);

    if (result == 0)
      value = corbaValue;

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value by time and point. */

int ClientImplementation::_getGridValueByTimeAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    SmartMet::C::ParameterValue corbaValue = 0;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueByTimeAndPoint(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,(CORBA::Octet)coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,corbaModParams,corbaValue);

    if (result == 0)
      value = corbaValue;

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value by time level and point. */

int ClientImplementation::_getGridValueByTimeLevelAndPoint(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,int level1,T::FileId fileId2,T::MessageIndex messageIndex2,int level2,T::FileId fileId3,T::MessageIndex messageIndex3,int level3,T::FileId fileId4,T::MessageIndex messageIndex4,int level4,time_t newTime,double newLevel,T::CoordinateType coordinateType,double x,double y,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue& value)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    SmartMet::C::ParameterValue corbaValue = 0;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueByTimeLevelAndPoint(sessionId,fileId1,messageIndex1,level1,fileId2,messageIndex2,level2,fileId3,messageIndex3,level3,fileId4,messageIndex4,level4,newTime,newLevel,(CORBA::Octet)coordinateType,x,y,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,corbaModParams,corbaValue);

    if (result == 0)
      value = corbaValue;

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by circle. */

int ClientImplementation::_getGridValueListByCircle(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double origoX,double origoY,double radius,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByCircle(sessionId,fileId,messageIndex,coordinateType,origoX,origoY,radius,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by level and circle. */

int ClientImplementation::_getGridValueListByLevelAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByLevelAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,origoX,origoY,radius,levelInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by time and circle. */

int ClientImplementation::_getGridValueListByTimeAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByTimeAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,origoX,origoY,radius,timeInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by time level and circle. */

int ClientImplementation::_getGridValueListByTimeLevelAndCircle(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,double origoX,double origoY,double radius,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByTimeLevelAndCircle(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,origoX,origoY,radius,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by point list. */

int ClientImplementation::_getGridValueListByPointList(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::CoordinateList_var corbaPointList = new C::CoordinateList();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(pointList,corbaPointList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByPointList(sessionId,fileId,messageIndex,coordinateType,corbaPointList,(::CORBA::Short)areaInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by level and point list. */

int ClientImplementation::_getGridValueListByLevelAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::CoordinateList_var corbaPointList = new C::CoordinateList();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(pointList,corbaPointList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByLevelAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,corbaPointList,areaInterpolationMethod,levelInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by time and point list. */

int ClientImplementation::_getGridValueListByTimeAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::CoordinateList_var corbaPointList = new C::CoordinateList();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(pointList,corbaPointList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByTimeAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,corbaPointList,areaInterpolationMethod,timeInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by time level and point list. */

int ClientImplementation::_getGridValueListByTimeLevelAndPointList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& pointList,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::CoordinateList_var corbaPointList = new C::CoordinateList();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(pointList,corbaPointList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByTimeLevelAndPointList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,corbaPointList,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by polygon. */

int ClientImplementation::_getGridValueListByPolygon(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::CoordinateList_var corbaPolygonPoints = new C::CoordinateList();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(polygonPoints,corbaPolygonPoints);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByPolygon(sessionId,fileId,messageIndex,coordinateType,corbaPolygonPoints,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by level and polygon. */

int ClientImplementation::_getGridValueListByLevelAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::CoordinateList_var corbaPolygonPoints = new C::CoordinateList();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(polygonPoints,corbaPolygonPoints);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByLevelAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,corbaPolygonPoints,levelInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by time and polygon. */

int ClientImplementation::_getGridValueListByTimeAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::CoordinateList_var corbaPolygonPoints = new C::CoordinateList();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(polygonPoints,corbaPolygonPoints);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByTimeAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,corbaPolygonPoints,timeInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by time level and polygon. */

int ClientImplementation::_getGridValueListByTimeLevelAndPolygon(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& polygonPoints,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::CoordinateList_var corbaPolygonPoints = new C::CoordinateList();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(polygonPoints,corbaPolygonPoints);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByTimeLevelAndPolygon(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,corbaPolygonPoints,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by polygon path. */

int ClientImplementation::_getGridValueListByPolygonPath(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::PolygonPath_var corbaPolygonPath = new C::PolygonPath();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(polygonPath,corbaPolygonPath);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByPolygonPath(sessionId,fileId,messageIndex,coordinateType,corbaPolygonPath,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by level and polygon path. */

int ClientImplementation::_getGridValueListByLevelAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::PolygonPath_var corbaPolygonPath = new C::PolygonPath();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(polygonPath,corbaPolygonPath);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByLevelAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,corbaPolygonPath,levelInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by time and polygon path. */

int ClientImplementation::_getGridValueListByTimeAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::PolygonPath_var corbaPolygonPath = new C::PolygonPath();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(polygonPath,corbaPolygonPath);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByTimeAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,corbaPolygonPath,timeInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by time level and polygon path. */

int ClientImplementation::_getGridValueListByTimeLevelAndPolygonPath(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<std::vector<T::Coordinate>>& polygonPath,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::PolygonPath_var corbaPolygonPath = new C::PolygonPath();
    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(polygonPath,corbaPolygonPath);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByTimeLevelAndPolygonPath(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,corbaPolygonPath,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value list by rectangle. */

int ClientImplementation::_getGridValueListByRectangle(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double x1,double y1,double x2,double y2,uint modificationOperation,double_vec& modificationParameters,T::GridValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::GridValueList_var corbaGridValueList;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueListByRectangle(sessionId,fileId,messageIndex,coordinateType,x1,y1,x2,y2,modificationOperation,corbaModParams,corbaGridValueList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaGridValueList,valueList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector. */

int ClientImplementation::_getGridValueVector(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVector(sessionId,fileId,messageIndex,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaValues,values);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by level. */

int ClientImplementation::_getGridValueVectorByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,levelInterpolationMethod,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaValues,values);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by time. */

int ClientImplementation::_getGridValueVectorByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,short timeInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,timeInterpolationMethod,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaValues,values);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by level and coordinate list. */

int ClientImplementation::_getGridValueVectorByLevelAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(coordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByLevelAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,coordinateType,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaValues,values);
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by time and coordinate list. */

int ClientImplementation::_getGridValueVectorByTimeAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(coordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByTimeAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,coordinateType,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaValues,values);
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by level and geometry. */

int ClientImplementation::_getGridValueVectorByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,corbaAttributeList,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaValues,values);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by time and geometry. */

int ClientImplementation::_getGridValueVectorByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,corbaAttributeList,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaValues,values);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by coordinate list. */

int ClientImplementation::_getGridValueVectorByCoordinateList(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(coordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByCoordinateList(sessionId,fileId,messageIndex,(::CORBA::Octet)coordinateType,corbaCoordinates,(::CORBA::Short)areaInterpolationMethod,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaValues,values);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by geometry. */

int ClientImplementation::_getGridValueVectorByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByGeometry(sessionId,fileId,messageIndex,corbaAttributeList,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaValues,values);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by rectangle. */

int ClientImplementation::_getGridValueVectorByRectangle(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,uint columns,uint rows,double x,double y,double xStep,double yStep,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByRectangle(sessionId,fileId,messageIndex,(CORBA::Octet)coordinateType,columns,rows,x,y,xStep,yStep,(CORBA::Short)areaInterpolationMethod,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaValues,values);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by point. */

int ClientImplementation::_getGridValueVectorByPoint(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::CoordinateType coordinateType,double x,double y,uint vectorType,uint modificationOperation,double_vec& modificationParameters,double_vec& valueVector)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::Float64List_var corbaValueVector;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByPoint(sessionId,fileId,messageIndex,coordinateType,x,y,vectorType,modificationOperation,corbaModParams,corbaValueVector);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaValueVector,valueVector);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by time and level. */

int ClientImplementation::_getGridValueVectorByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,short areaInterpolationMethod,short timeInterpolationMethod,short levelInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::Float64List_var corbaModParams = new C::Float64List();
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,areaInterpolationMethod,timeInterpolationMethod,levelInterpolationMethod,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaValues,values);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by time level and geometry. */

int ClientImplementation::_getGridValueVectorByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,corbaAttributeList,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaValues,values);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid value vector by time level and coordinate list. */

int ClientImplementation::_getGridValueVectorByTimeLevelAndCoordinateList(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::CoordinateType coordinateType,std::vector<T::Coordinate>& coordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaValues;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(coordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridValueVectorByTimeLevelAndCoordinateList(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,coordinateType,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaValues);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaValues,values);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands. */

int ClientImplementation::_getGridIsobands(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobands(sessionId,fileId,messageIndex,corbaContourLowValues,corbaContourHighValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands by geometry. */

int ClientImplementation::_getGridIsobandsByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobandsByGeometry(sessionId,fileId,messageIndex,corbaContourLowValues,corbaContourHighValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands by grid. */

int ClientImplementation::_getGridIsobandsByGrid(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobandsByGrid(sessionId,fileId,messageIndex,corbaContourLowValues,corbaContourHighValues,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands by level. */

int ClientImplementation::_getGridIsobandsByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobandsByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,corbaContourLowValues,corbaContourHighValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands by time. */

int ClientImplementation::_getGridIsobandsByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobandsByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,corbaContourLowValues,corbaContourHighValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands by level and geometry. */

int ClientImplementation::_getGridIsobandsByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobandsByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,corbaContourLowValues,corbaContourHighValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands by time and geometry. */

int ClientImplementation::_getGridIsobandsByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobandsByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,corbaContourLowValues,corbaContourHighValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands by level and grid. */

int ClientImplementation::_getGridIsobandsByLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobandsByLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,corbaContourLowValues,corbaContourHighValues,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands by time and grid. */

int ClientImplementation::_getGridIsobandsByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobandsByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,corbaContourLowValues,corbaContourHighValues,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands by time and level. */

int ClientImplementation::_getGridIsobandsByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobandsByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,corbaContourLowValues,corbaContourHighValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands by time level and geometry. */

int ClientImplementation::_getGridIsobandsByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobandsByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,corbaContourLowValues,corbaContourHighValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isobands by time level and grid. */

int ClientImplementation::_getGridIsobandsByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourLowValues,T::ParamValue_vec& contourHighValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourLowValues = new C::ParameterValueList();
    C::ParameterValueList_var corbaContourHighValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourLowValues,corbaContourLowValues);
    DataServer::Corba::Converter::convert(contourHighValues,corbaContourHighValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsobandsByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,corbaContourLowValues,corbaContourHighValues,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}




/*! \brief Data Server: Protected hook: get grid isolines by time and level. */

int ClientImplementation::_getGridIsolinesByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolinesByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,corbaContourValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isolines by time level and geometry. */

int ClientImplementation::_getGridIsolinesByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolinesByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,corbaContourValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isolines. */

int ClientImplementation::_getGridIsolines(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolines(sessionId,fileId,messageIndex,corbaContourValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isolines by geometry. */

int ClientImplementation::_getGridIsolinesByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolinesByGeometry(sessionId,fileId,messageIndex,corbaContourValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isolines by grid. */

int ClientImplementation::_getGridIsolinesByGrid(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolinesByGrid(sessionId,fileId,messageIndex,corbaContourValues,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isolines by level. */

int ClientImplementation::_getGridIsolinesByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolinesByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,corbaContourValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isolines by time. */

int ClientImplementation::_getGridIsolinesByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolinesByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,corbaContourValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isolines by level and geometry. */

int ClientImplementation::_getGridIsolinesByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolinesByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,corbaContourValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isolines by time and geometry. */

int ClientImplementation::_getGridIsolinesByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourValues,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolinesByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,corbaContourValues,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isolines by level and grid. */

int ClientImplementation::_getGridIsolinesByLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolinesByLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,corbaContourValues,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isolines by time and grid. */

int ClientImplementation::_getGridIsolinesByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolinesByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,corbaContourValues,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid isolines by time level and grid. */

int ClientImplementation::_getGridIsolinesByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::ParamValue_vec& contourValues,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& contours)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ParameterValueList_var corbaContourValues = new C::ParameterValueList();
    C::ByteDataSequence_var corbaContours;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(contourValues,corbaContourValues);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridIsolinesByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,corbaContourValues,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaContours);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaContours,contours);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines. */

int ClientImplementation::_getGridStreamlines(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlines(sessionId,fileId,messageIndex,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines by geometry. */

int ClientImplementation::_getGridStreamlinesByGeometry(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlinesByGeometry(sessionId,fileId,messageIndex,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines by grid. */

int ClientImplementation::_getGridStreamlinesByGrid(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();

    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlinesByGrid(sessionId,fileId,messageIndex,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines by level. */

int ClientImplementation::_getGridStreamlinesByLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlinesByLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines by level and geometry. */

int ClientImplementation::_getGridStreamlinesByLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlinesByLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines by level and grid. */

int ClientImplementation::_getGridStreamlinesByLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,double newLevel,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();

    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlinesByLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newLevel,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines by time. */

int ClientImplementation::_getGridStreamlinesByTime(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlinesByTime(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines by time and geometry. */

int ClientImplementation::_getGridStreamlinesByTimeAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlinesByTimeAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines by time and grid. */

int ClientImplementation::_getGridStreamlinesByTimeAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,time_t newTime,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();

    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlinesByTimeAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,newTime,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines by time and level. */

int ClientImplementation::_getGridStreamlinesByTimeAndLevel(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlinesByTimeAndLevel(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines by time level and geometry. */

int ClientImplementation::_getGridStreamlinesByTimeLevelAndGeometry(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlinesByTimeLevelAndGeometry(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get grid streamlines by time level and grid. */

int ClientImplementation::_getGridStreamlinesByTimeLevelAndGrid(T::SessionId sessionId,T::FileId fileId1,T::MessageIndex messageIndex1,T::FileId fileId2,T::MessageIndex messageIndex2,T::FileId fileId3,T::MessageIndex messageIndex3,T::FileId fileId4,T::MessageIndex messageIndex4,time_t newTime,double newLevel,uint gridWidth,uint gridHeight,std::vector<T::Coordinate>& gridLatLonCoordinates,T::AttributeList& attributeList,uint modificationOperation,double_vec& modificationParameters,T::ByteData_vec& streamlines)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ByteDataSequence_var corbaStreamLines;
    C::AttributeRecList_var corbaAttributeList = new C::AttributeRecList();
    C::Float64List_var corbaModParams = new C::Float64List();
    C::CoordinateList_var corbaCoordinates = new C::CoordinateList();

    DataServer::Corba::Converter::convert(gridLatLonCoordinates,corbaCoordinates);
    DataServer::Corba::Converter::convert(attributeList,corbaAttributeList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getGridStreamlinesByTimeLevelAndGrid(sessionId,fileId1,messageIndex1,fileId2,messageIndex2,fileId3,messageIndex3,fileId4,messageIndex4,newTime,newLevel,gridWidth,gridHeight,corbaCoordinates,corbaAttributeList,modificationOperation,corbaModParams,corbaStreamLines);

    if (result == 0)
    {
      DataServer::Corba::Converter::convert(corbaAttributeList,attributeList);
      DataServer::Corba::Converter::convert(corbaStreamLines,streamlines);
    }

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Data Server: Protected hook: get multiple grid values. */

int ClientImplementation::_getMultipleGridValues(T::SessionId sessionId,uint modificationOperation,double_vec& modificationParameters,T::ValueRecordList& valueRecordList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The client is not initialized!");

    C::ValueRecordList_var corbaValueRecordList = new C::ValueRecordList();
    C::Float64List_var corbaModParams = new C::Float64List();

    DataServer::Corba::Converter::convert(valueRecordList,corbaValueRecordList);
    DataServer::Corba::Converter::convert(modificationParameters, corbaModParams);

    int result = mService->getMultipleGridValues(sessionId,modificationOperation,corbaModParams,corbaValueRecordList);

    if (result == 0)
      DataServer::Corba::Converter::convert(corbaValueRecordList,valueRecordList);

    return result;
  }
  CATCH_EXCEPTION
}





}
}
}
