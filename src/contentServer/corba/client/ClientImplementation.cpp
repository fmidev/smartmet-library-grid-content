#include "ClientImplementation.h"
#include <grid-files/common/GeneralFunctions.h>
#include <macgyver/Exception.h>
#include <omniORB4/CORBA.h>
#include <cstdio>
#include "../convert/Converter.h"
#include "../../definition/ServiceInterface.h"
#include <fmt/format.h>
#include <string>

namespace SmartMet
{
namespace ContentServer
{
namespace Corba
{


#define CATCH_EXCEPTION \
  catch (CORBA::TRANSIENT&)\
  {\
    mLastErrorTime = time(nullptr);\
    Fmi::Exception exception(BCP, "Caught system exception TRANSIENT -- unable to connect the server!");\
    throw exception;\
  }\
  catch (CORBA::SystemException& ex)\
  {\
    mLastErrorTime = time(nullptr);\
    std::string msg = fmt::format("Caught a CORBA::{}\n", ex._name());\
    Fmi::Exception exception(BCP, msg);\
    throw exception;\
  }\
  catch (CORBA::Exception& ex)\
  {\
    mLastErrorTime = time(nullptr);\
    std::string msg = fmt::format("Exception CORBA::{}\n", ex._name());\
    Fmi::Exception exception(BCP, msg);\
    throw exception;\
  }\
  catch (omniORB::fatalException& fe)\
  {\
    mLastErrorTime = time(nullptr);\
    std::string msg = fmt::format("Caught omniORB::fatalException:{}\n", fe.errmsg());\
    Fmi::Exception exception(BCP, msg);\
    throw exception;\
  }\
  catch (...)\
  {\
    mLastErrorTime = time(nullptr);\
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);\
  }



/*! \brief Content Server: Constructor. */

ClientImplementation::ClientImplementation()
{
  try
  {
    mImplementationType = Implementation::CorbaClient;
    mId = 0;
    mInitialized = false;
    mLastAccessTime = 0;
    mLastErrorTime = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Content Server: Destructor. */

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





/*! \brief Content Server: Init. */

void ClientImplementation::init(const std::string& serviceIor)
{
  try
  {
    mSourceInfo = "corba";
    mServiceIor = serviceIor;

    int argc = 2;
    char *argv[] = { const_cast<char*>("-ORBgiopMaxMsgSize"), const_cast<char*>("500000000") };
    CORBA::ORB_var orb = CORBA::ORB_init(argc, argv);

    CORBA::Object_var obj;
    obj = orb->string_to_object(serviceIor.c_str());

    mService = ContentServer::Corba::ServiceInterface::_narrow(obj);

    if (CORBA::is_nil(mService))
    {
      Fmi::Exception exception(BCP, "Can't narrow reference to type ContentServer::Corba::ServiceInterace (or it was nil)!");
      throw exception;
    }

    omniORB::setClientCallTimeout(3600000);

    mId = stringToId(serviceIor.c_str(),100);
    mInitialized = true;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Get id. */

uint ClientImplementation::getId()
{
  try
  {
    return mId;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Content Server: Set id. */

void ClientImplementation::setId(uint id)
{
  try
  {
    mId = id;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Content Server: Get last access time. */

time_t ClientImplementation::getLastAccessTime()
{
  try
  {
    return mLastAccessTime;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Content Server: Set last access time. */

void ClientImplementation::setLastAccessTime(time_t accessTime)
{
  try
  {
    mLastAccessTime = accessTime;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Content Server: Get last error time. */

time_t ClientImplementation::getLastErrorTime()
{
  try
  {
    return mLastErrorTime;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Content Server: Set last error time. */

void ClientImplementation::setLastErrorTime(time_t errorTime)
{
  try
  {
    mLastErrorTime = errorTime;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Content Server: Protected hook: clear. */

int ClientImplementation::_clear(T::SessionId sessionId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->clear(sessionId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: reload. */

int ClientImplementation::_reload(T::SessionId sessionId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->reload(sessionId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content change time. */

int ClientImplementation::_getContentChangeTime(T::SessionId sessionId,time_t& changeTime)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    ::CORBA::LongLong corbaTime = 0;

    int result = mService->getContentChangeTime(sessionId, corbaTime);

    if (result == 0)
      changeTime = corbaTime;

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: add producer info. */

int ClientImplementation::_addProducerInfo(T::SessionId sessionId, T::ProducerInfo& producerInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ProducerInfo_var corbaProducerInfo = new C::ProducerInfo();
    ContentServer::Corba::Converter::convert(producerInfo, corbaProducerInfo);

    int result = mService->addProducerInfo(sessionId, corbaProducerInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaProducerInfo, producerInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete producer info by id. */

int ClientImplementation::_deleteProducerInfoById(T::SessionId sessionId, T::ProducerId producerId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteProducerInfoById(sessionId, producerId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete producer info by name. */

int ClientImplementation::_deleteProducerInfoByName(T::SessionId sessionId,const std::string& producerName)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteProducerInfoByName(sessionId, producerName.c_str());

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete producer info list by source id. */

int ClientImplementation::_deleteProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteProducerInfoListBySourceId(sessionId,sourceId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get producer info by id. */

int ClientImplementation::_getProducerInfoById(T::SessionId sessionId, T::ProducerId producerId, T::ProducerInfo& producerInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ProducerInfo_var corbaProducerInfo;

    int result = mService->getProducerInfoById(sessionId, producerId, corbaProducerInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaProducerInfo, producerInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get producer info by name. */

int ClientImplementation::_getProducerInfoByName(T::SessionId sessionId, const std::string& producerName, T::ProducerInfo& producerInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ProducerInfo_var corbaProducerInfo;

    int result = mService->getProducerInfoByName(sessionId, producerName.c_str(), corbaProducerInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaProducerInfo, producerInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get producer info list. */

int ClientImplementation::_getProducerInfoList(T::SessionId sessionId, T::ProducerInfoList& producerInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ProducerInfoList_var corbaProducerInfoList;

    int result = mService->getProducerInfoList(sessionId, corbaProducerInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaProducerInfoList, producerInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get producer info list by parameter. */

int ClientImplementation::_getProducerInfoListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ProducerInfoList& producerInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ProducerInfoList_var corbaProducerInfoList;

    int result = mService->getProducerInfoListByParameter(sessionId,(CORBA::Octet)parameterKeyType,parameterKey.c_str(),corbaProducerInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaProducerInfoList, producerInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get producer info list by source id. */

int ClientImplementation::_getProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::ProducerInfoList& producerInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ProducerInfoList_var corbaProducerInfoList;

    int result = mService->getProducerInfoListBySourceId(sessionId,sourceId,corbaProducerInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaProducerInfoList, producerInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get producer info count. */

int ClientImplementation::_getProducerInfoCount(T::SessionId sessionId,uint& count)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    ::CORBA::ULong corbaCount = 0;

    int result = mService->getProducerInfoCount(sessionId, corbaCount);

    if (result == 0)
      count = corbaCount;

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get producer name and geometry list. */

int ClientImplementation::_getProducerNameAndGeometryList(T::SessionId sessionId,std::set<std::string>& list)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::StringList_var corbaList;

    int result = mService->getProducerNameAndGeometryList(sessionId,corbaList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaList,list);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get producer parameter list. */

int ClientImplementation::_getProducerParameterList(T::SessionId sessionId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::StringList_var corbaList;

    int result = mService->getProducerParameterList(sessionId,(CORBA::Octet)sourceParameterKeyType,(CORBA::Octet)targetParameterKeyType,corbaList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaList,list);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get producer parameter list by producer id. */

int ClientImplementation::_getProducerParameterListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::StringList_var corbaList;

    int result = mService->getProducerParameterListByProducerId(sessionId,producerId,(CORBA::Octet)sourceParameterKeyType,(CORBA::Octet)targetParameterKeyType,corbaList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaList,list);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: set producer info. */

int ClientImplementation::_setProducerInfo(T::SessionId sessionId, T::ProducerInfo& producerInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ProducerInfo_var corbaProducerInfo = new C::ProducerInfo();
    ContentServer::Corba::Converter::convert(producerInfo, corbaProducerInfo);

    int result = mService->setProducerInfo(sessionId, corbaProducerInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: add generation info. */

int ClientImplementation::_addGenerationInfo(T::SessionId sessionId, T::GenerationInfo& generationInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationInfo_var corbaGenerationInfo = new C::GenerationInfo();
    ContentServer::Corba::Converter::convert(generationInfo, corbaGenerationInfo);

    int result = mService->addGenerationInfo(sessionId, corbaGenerationInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGenerationInfo, generationInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete generation info by id. */

int ClientImplementation::_deleteGenerationInfoById(T::SessionId sessionId, T::GenerationId generationId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteGenerationInfoById(sessionId, generationId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete generation info by name. */

int ClientImplementation::_deleteGenerationInfoByName(T::SessionId sessionId,const std::string& generationName)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteGenerationInfoByName(sessionId, generationName.c_str());

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete generation info list by id list. */

int ClientImplementation::_deleteGenerationInfoListByIdList(T::SessionId sessionId,std::set<T::GenerationId>& generationIdList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationIdList_var corbaGenerationIdList = new C::GenerationIdList();
    ContentServer::Corba::Converter::convert(generationIdList, corbaGenerationIdList);

    int result = mService->deleteGenerationInfoListByIdList(sessionId, corbaGenerationIdList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete generation info list by producer id. */

int ClientImplementation::_deleteGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteGenerationInfoListByProducerId(sessionId, producerId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete generation info list by producer name. */

int ClientImplementation::_deleteGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteGenerationInfoListByProducerName(sessionId, producerName.c_str());

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete generation info list by source id. */

int ClientImplementation::_deleteGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteGenerationInfoListBySourceId(sessionId, sourceId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get generation id geometry id and forecast time list. */

int ClientImplementation::_getGenerationIdGeometryIdAndForecastTimeList(T::SessionId sessionId,std::set<std::string>& list)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::StringList_var corbaList;

    int result = mService->getGenerationIdGeometryIdAndForecastTimeList(sessionId,corbaList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaList,list);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}




/*! \brief Content Server: Protected hook: get generation info by id. */

int ClientImplementation::_getGenerationInfoById(T::SessionId sessionId, T::GenerationId generationId, T::GenerationInfo& generationInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationInfo_var corbaGenerationInfo;

    int result = mService->getGenerationInfoById(sessionId, generationId, corbaGenerationInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGenerationInfo, generationInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get generation info by name. */

int ClientImplementation::_getGenerationInfoByName(T::SessionId sessionId,const std::string& generationName,T::GenerationInfo& generationInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationInfo_var corbaGenerationInfo;

    int result = mService->getGenerationInfoByName(sessionId, generationName.c_str(), corbaGenerationInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGenerationInfo, generationInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get generation info list. */

int ClientImplementation::_getGenerationInfoList(T::SessionId sessionId, T::GenerationInfoList& generationInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationInfoList_var corbaGenerationInfoList;

    int result = mService->getGenerationInfoList(sessionId, corbaGenerationInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGenerationInfoList, generationInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get generation info list by geometry id. */

int ClientImplementation::_getGenerationInfoListByGeometryId(T::SessionId sessionId,T::GeometryId geometryId,T::GenerationInfoList& generationInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationInfoList_var corbaGenerationInfoList;

    int result = mService->getGenerationInfoListByGeometryId(sessionId, geometryId, corbaGenerationInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGenerationInfoList, generationInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get generation info list by producer id. */

int ClientImplementation::_getGenerationInfoListByProducerId(T::SessionId sessionId, T::ProducerId producerId, T::GenerationInfoList& generationInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationInfoList_var corbaGenerationInfoList;

    int result = mService->getGenerationInfoListByProducerId(sessionId, producerId, corbaGenerationInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGenerationInfoList, generationInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get generation info list by producer name. */

int ClientImplementation::_getGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::GenerationInfoList& generationInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationInfoList_var corbaGenerationInfoList;

    int result = mService->getGenerationInfoListByProducerName(sessionId, producerName.c_str(), corbaGenerationInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGenerationInfoList, generationInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get generation info list by source id. */

int ClientImplementation::_getGenerationInfoListBySourceId(T::SessionId sessionId, T::SourceId sourceId, T::GenerationInfoList& generationInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationInfoList_var corbaGenerationInfoList;

    int result = mService->getGenerationInfoListBySourceId(sessionId, sourceId, corbaGenerationInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGenerationInfoList, generationInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get last generation info by producer id and status. */

int ClientImplementation::_getLastGenerationInfoByProducerIdAndStatus(T::SessionId sessionId,T::ProducerId producerId,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationInfo_var corbaGenerationInfo;

    int result = mService->getLastGenerationInfoByProducerIdAndStatus(sessionId, producerId, generationStatus, corbaGenerationInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGenerationInfo, generationInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get last generation info by producer name and status. */

int ClientImplementation::_getLastGenerationInfoByProducerNameAndStatus(T::SessionId sessionId,const std::string& producerName,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationInfo_var corbaGenerationInfo;

    int result = mService->getLastGenerationInfoByProducerNameAndStatus(sessionId, producerName.c_str(), generationStatus, corbaGenerationInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGenerationInfo, generationInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get generation info count. */

int ClientImplementation::_getGenerationInfoCount(T::SessionId sessionId,uint& count)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    ::CORBA::ULong corbaCount = 0;

    int result = mService->getGenerationInfoCount(sessionId, corbaCount);

    if (result == 0)
      count = corbaCount;

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: set generation info. */

int ClientImplementation::_setGenerationInfo(T::SessionId sessionId, T::GenerationInfo& generationInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GenerationInfo_var corbaGenerationInfo = new C::GenerationInfo();
    ContentServer::Corba::Converter::convert(generationInfo, corbaGenerationInfo);

    int result = mService->setGenerationInfo(sessionId, corbaGenerationInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: set generation info status by id. */

int ClientImplementation::_setGenerationInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,uchar status)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->setGenerationInfoStatusById(sessionId, generationId,  (CORBA::Octet)status);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: set generation info status by name. */

int ClientImplementation::_setGenerationInfoStatusByName(T::SessionId sessionId,const std::string& generationName,uchar status)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->setGenerationInfoStatusByName(sessionId, generationName.c_str(),  (CORBA::Octet)status);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: add geometry info. */

int ClientImplementation::_addGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GeometryInfo_var corbaGeometryInfo = new C::GeometryInfo();
    ContentServer::Corba::Converter::convert(geometryInfo, corbaGeometryInfo);

    int result = mService->addGeometryInfo(sessionId, corbaGeometryInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGeometryInfo, geometryInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete geometry info by id. */

int ClientImplementation::_deleteGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteGeometryInfoById(sessionId,generationId,geometryId,levelId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete geometry info list by generation id. */

int ClientImplementation::_deleteGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteGeometryInfoListByGenerationId(sessionId,generationId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete geometry info list by producer id. */

int ClientImplementation::_deleteGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteGeometryInfoListByProducerId(sessionId,producerId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete geometry info list by source id. */

int ClientImplementation::_deleteGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteGeometryInfoListBySourceId(sessionId,sourceId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get geometry info by id. */

int ClientImplementation::_getGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::GeometryInfo& geometryInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GeometryInfo_var corbaGeometryInfo;

    int result = mService->getGeometryInfoById(sessionId, generationId, geometryId, levelId, corbaGeometryInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGeometryInfo, geometryInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get geometry info list. */

int ClientImplementation::_getGeometryInfoList(T::SessionId sessionId,T::GeometryInfoList& geometryInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GeometryInfoList_var corbaGeometryInfoList;

    int result = mService->getGeometryInfoList(sessionId,corbaGeometryInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGeometryInfoList, geometryInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get geometry info list by generation id. */

int ClientImplementation::_getGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryInfoList& geometryInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GeometryInfoList_var corbaGeometryInfoList;

    int result = mService->getGeometryInfoListByGenerationId(sessionId,generationId,corbaGeometryInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGeometryInfoList, geometryInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get geometry info list by producer id. */

int ClientImplementation::_getGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GeometryInfoList& geometryInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GeometryInfoList_var corbaGeometryInfoList;

    int result = mService->getGeometryInfoListByProducerId(sessionId,producerId,corbaGeometryInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGeometryInfoList, geometryInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get geometry info list by source id. */

int ClientImplementation::_getGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GeometryInfoList& geometryInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GeometryInfoList_var corbaGeometryInfoList;

    int result = mService->getGeometryInfoListBySourceId(sessionId,sourceId,corbaGeometryInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGeometryInfoList, geometryInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get geometry info count. */

int ClientImplementation::_getGeometryInfoCount(T::SessionId sessionId,uint& count)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    ::CORBA::ULong corbaCount = 0;

    int result = mService->getGeometryInfoCount(sessionId, corbaCount);

    if (result == 0)
      count = corbaCount;

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}









/*! \brief Content Server: Protected hook: set geometry info. */

int ClientImplementation::_setGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GeometryInfo_var corbaGeometryInfo = new C::GeometryInfo();
    ContentServer::Corba::Converter::convert(geometryInfo, corbaGeometryInfo);

    int result = mService->setGeometryInfo(sessionId, corbaGeometryInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: set geometry info status by id. */

int ClientImplementation::_setGeometryInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,uchar status)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->setGeometryInfoStatusById(sessionId, generationId, geometryId, levelId, status);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: add file info. */

int ClientImplementation::_addFileInfo(T::SessionId sessionId, T::FileInfo& fileInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfo_var corbaFileInfo = new C::FileInfo();
    ContentServer::Corba::Converter::convert(fileInfo, corbaFileInfo);

    int result = mService->addFileInfo(sessionId, corbaFileInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaFileInfo, fileInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: add file info with content list. */

int ClientImplementation::_addFileInfoWithContentList(T::SessionId sessionId,T::FileInfo& fileInfo,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfo_var corbaFileInfo = new C::FileInfo();
    C::ContentInfoList_var corbaContentInfoList = new C::ContentInfoList();

    ContentServer::Corba::Converter::convert(fileInfo, corbaFileInfo);
    ContentServer::Corba::Converter::convert(contentInfoList, corbaContentInfoList);

    int result = mService->addFileInfoWithContentList(sessionId, corbaFileInfo, corbaContentInfoList);

    if (result == 0)
    {
      ContentServer::Corba::Converter::convert(corbaFileInfo, fileInfo);
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);
    }

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: add file info list with content. */

int ClientImplementation::_addFileInfoListWithContent(T::SessionId sessionId,uint requestFlags,std::vector<T::FileAndContent>& fileAndContentList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileContentList_var corbaFileContentList = new C::FileContentList();

    ContentServer::Corba::Converter::convert(fileAndContentList, corbaFileContentList);

    int result = mService->addFileInfoListWithContent(sessionId,requestFlags,corbaFileContentList);

    if (result == 0)
    {
      ContentServer::Corba::Converter::convert(corbaFileContentList, fileAndContentList);
    }

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete file info by id. */

int ClientImplementation::_deleteFileInfoById(T::SessionId sessionId, T::FileId fileId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteFileInfoById(sessionId, fileId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete file info by name. */

int ClientImplementation::_deleteFileInfoByName(T::SessionId sessionId,const std::string& filename)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteFileInfoByName(sessionId, filename.c_str());

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete file info list by producer id. */

int ClientImplementation::_deleteFileInfoListByProducerId(T::SessionId sessionId, T::ProducerId producerId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteFileInfoListByProducerId(sessionId, producerId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete file info list by producer name. */

int ClientImplementation::_deleteFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteFileInfoListByProducerName(sessionId, producerName.c_str());

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete file info list by generation id. */

int ClientImplementation::_deleteFileInfoListByGenerationId(T::SessionId sessionId, T::GenerationId generationId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteFileInfoListByGenerationId(sessionId, generationId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete file info list by generation id and forecast time. */

int ClientImplementation::_deleteFileInfoListByGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ForecastType forecastType,T::ForecastNumber forecastNumber,time_t forecastTime)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteFileInfoListByGenerationIdAndForecastTime(sessionId,generationId,geometryId,forecastType,forecastNumber,forecastTime);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete file info list by forecast time list. */

int ClientImplementation::_deleteFileInfoListByForecastTimeList(T::SessionId sessionId,std::vector<T::ForecastTime>& forecastTimeList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ForecastTimeInfoList_var corbaForecastTimeList = new C::ForecastTimeInfoList();

    ContentServer::Corba::Converter::convert(forecastTimeList, corbaForecastTimeList);

    int result = mService->deleteFileInfoListByForecastTimeList(sessionId,corbaForecastTimeList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete file info list by generation name. */

int ClientImplementation::_deleteFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteFileInfoListByGenerationName(sessionId, generationName.c_str());

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete file info list by source id. */

int ClientImplementation::_deleteFileInfoListBySourceId(T::SessionId sessionId, T::SourceId sourceId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteFileInfoListBySourceId(sessionId, sourceId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete file info list by file id list. */

int ClientImplementation::_deleteFileInfoListByFileIdList(T::SessionId sessionId,std::set<T::FileId>& fileIdList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileIdList_var corbaFileIdList = new C::FileIdList();
    ContentServer::Corba::Converter::convert(fileIdList, corbaFileIdList);

    int result = mService->deleteFileInfoListByFileIdList(sessionId, corbaFileIdList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}




/*! \brief Content Server: Protected hook: get file info by id. */

int ClientImplementation::_getFileInfoById(T::SessionId sessionId, T::FileId fileId, T::FileInfo& fileInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfo_var corbaFileInfo;

    int result = mService->getFileInfoById(sessionId, fileId, corbaFileInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaFileInfo, fileInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info by name. */

int ClientImplementation::_getFileInfoByName(T::SessionId sessionId,const std::string& filename,T::FileInfo& fileInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfo_var corbaFileInfo;

    int result = mService->getFileInfoByName(sessionId, filename.c_str(), corbaFileInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaFileInfo, fileInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info list. */

int ClientImplementation::_getFileInfoList(T::SessionId sessionId, T::FileId startFileId, int maxRecords, T::FileInfoList& fileInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfoList_var corbaFileInfoList;

    int result = mService->getFileInfoList(sessionId, startFileId, maxRecords, corbaFileInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaFileInfoList, fileInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info list by file id list. */

int ClientImplementation::_getFileInfoListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::FileInfoList& fileInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfoList_var corbaFileInfoList;
    C::FileIdList_var corbaFileIdList = new C::FileIdList();
    ContentServer::Corba::Converter::convert(fileIdList, corbaFileIdList);

    int result = mService->getFileInfoListByFileIdList(sessionId, corbaFileIdList, corbaFileInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaFileInfoList, fileInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info list by producer id. */

int ClientImplementation::_getFileInfoListByProducerId(T::SessionId sessionId, T::ProducerId producerId, T::FileId startFileId, int maxRecords, T::FileInfoList& fileInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfoList_var corbaFileInfoList;

    int result = mService->getFileInfoListByProducerId(sessionId, producerId, startFileId, maxRecords, corbaFileInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaFileInfoList, fileInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info list by producer name. */

int ClientImplementation::_getFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfoList_var corbaFileInfoList;

    int result = mService->getFileInfoListByProducerName(sessionId, producerName.c_str(), startFileId, maxRecords, corbaFileInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaFileInfoList, fileInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info list by generation id. */

int ClientImplementation::_getFileInfoListByGenerationId(T::SessionId sessionId, T::GenerationId generationId, T::FileId startFileId, int maxRecords, T::FileInfoList& fileInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfoList_var corbaFileInfoList;

    int result = mService->getFileInfoListByGenerationId(sessionId, generationId, startFileId, maxRecords, corbaFileInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaFileInfoList, fileInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info list by generation name. */

int ClientImplementation::_getFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfoList_var corbaFileInfoList;

    int result = mService->getFileInfoListByGenerationName(sessionId, generationName.c_str(), startFileId, maxRecords, corbaFileInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaFileInfoList, fileInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info list by source id. */

int ClientImplementation::_getFileInfoListBySourceId(T::SessionId sessionId, T::SourceId sourceId, T::FileId startFileId, int maxRecords, T::FileInfoList& fileInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfoList_var corbaFileInfoList;

    int result = mService->getFileInfoListBySourceId(sessionId, sourceId, startFileId, maxRecords, corbaFileInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaFileInfoList, fileInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info count. */

int ClientImplementation::_getFileInfoCount(T::SessionId sessionId,uint& count)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    ::CORBA::ULong corbaCount = 0;

    int result = mService->getFileInfoCount(sessionId,corbaCount);

    if (result == 0)
      count = corbaCount;

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info count by producer id. */

int ClientImplementation::_getFileInfoCountByProducerId(T::SessionId sessionId,T::ProducerId producerId,uint& count)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    ::CORBA::ULong corbaCount = 0;

    int result = mService->getFileInfoCountByProducerId(sessionId,producerId,corbaCount);

    if (result == 0)
      count = corbaCount;

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info count by generation id. */

int ClientImplementation::_getFileInfoCountByGenerationId(T::SessionId sessionId,T::GenerationId generationId,uint& count)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    ::CORBA::ULong corbaCount = 0;

    int result = mService->getFileInfoCountByGenerationId(sessionId,generationId,corbaCount);

    if (result == 0)
      count = corbaCount;

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get file info count by source id. */

int ClientImplementation::_getFileInfoCountBySourceId(T::SessionId sessionId,T::SourceId sourceId,uint& count)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    ::CORBA::ULong corbaCount = 0;

    int result = mService->getFileInfoCountBySourceId(sessionId,sourceId,corbaCount);

    if (result == 0)
      count = corbaCount;

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: set file info. */

int ClientImplementation::_setFileInfo(T::SessionId sessionId, T::FileInfo& fileInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::FileInfo_var corbaFileInfo = new C::FileInfo();
    ContentServer::Corba::Converter::convert(fileInfo, corbaFileInfo);

    int result = mService->setFileInfo(sessionId, corbaFileInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: add event info. */

int ClientImplementation::_addEventInfo(T::SessionId sessionId,T::EventInfo& eventInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::EventInfo_var corbaEventInfo = new C::EventInfo();
    ContentServer::Corba::Converter::convert(eventInfo, corbaEventInfo);

    int result = mService->addEventInfo(sessionId,corbaEventInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaEventInfo, eventInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get last event info. */

int ClientImplementation::_getLastEventInfo(T::SessionId sessionId,uint requestingServerId,T::EventInfo& eventInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    if (mLastErrorTime > mLastAccessTime)
    {
      mInitialized = false;
      init(mServiceIor);
    }

    C::EventInfo_var corbaEventInfo;

    int result = mService->getLastEventInfo(sessionId, requestingServerId, corbaEventInfo);

    // Without events only the start time is set (zero from an older server)
    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaEventInfo, eventInfo);
    else if (result == Result::DATA_NOT_FOUND)
      eventInfo.mServerTime = C_UINT(corbaEventInfo->serverTime);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get event info list. */

int ClientImplementation::_getEventInfoList(T::SessionId sessionId, uint requestingServerId, T::EventId startEventId, int maxRecords, T::EventInfoList& eventInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    if (mLastErrorTime > mLastAccessTime)
    {
      mInitialized = false;
      init(mServiceIor);
    }

    C::EventInfoList_var corbaEventInfoList;

    int result = mService->getEventInfoList(sessionId, requestingServerId, startEventId, maxRecords, corbaEventInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaEventInfoList, eventInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get event info count. */

int ClientImplementation::_getEventInfoCount(T::SessionId sessionId,uint& count)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    ::CORBA::ULong corbaCount = 0;

    int result = mService->getEventInfoCount(sessionId, corbaCount);

    if (result == 0)
      count = corbaCount;

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: add content info. */

int ClientImplementation::_addContentInfo(T::SessionId sessionId, T::ContentInfo& contentInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfo_var corbaContentInfo = new C::ContentInfo();
    ContentServer::Corba::Converter::convert(contentInfo, corbaContentInfo);

    int result = mService->addContentInfo(sessionId, corbaContentInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfo, contentInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: add content list. */

int ClientImplementation::_addContentList(T::SessionId sessionId, T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList = new C::ContentInfoList();
    ContentServer::Corba::Converter::convert(contentInfoList, corbaContentInfoList);

    int result = mService->addContentList(sessionId, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete content info. */

int ClientImplementation::_deleteContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteContentInfo(sessionId,fileId,messageIndex);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete content list by file id. */

int ClientImplementation::_deleteContentListByFileId(T::SessionId sessionId,T::FileId fileId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteContentListByFileId(sessionId, fileId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete content list by file name. */

int ClientImplementation::_deleteContentListByFileName(T::SessionId sessionId,const std::string& filename)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteContentListByFileName(sessionId, filename.c_str());

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete content list by producer id. */

int ClientImplementation::_deleteContentListByProducerId(T::SessionId sessionId, T::ProducerId producerId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteContentListByProducerId(sessionId, producerId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete content list by producer name. */

int ClientImplementation::_deleteContentListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteContentListByProducerName(sessionId, producerName.c_str());

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}




/*! \brief Content Server: Protected hook: delete content list by generation id. */

int ClientImplementation::_deleteContentListByGenerationId(T::SessionId sessionId, T::GenerationId generationId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteContentListByGenerationId(sessionId, generationId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete content list by generation name. */

int ClientImplementation::_deleteContentListByGenerationName(T::SessionId sessionId,const std::string& generationName)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteContentListByGenerationName(sessionId, generationName.c_str());

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: delete content list by source id. */

int ClientImplementation::_deleteContentListBySourceId(T::SessionId sessionId, T::SourceId sourceId)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    int result = mService->deleteContentListBySourceId(sessionId, sourceId);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content info. */

int ClientImplementation::_getContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ContentInfo& contentInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfo_var corbaContentInfo;

    int result = mService->getContentInfo(sessionId,fileId,messageIndex, corbaContentInfo);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfo, contentInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list. */

int ClientImplementation::_getContentList(T::SessionId sessionId, T::FileId startFileId, T::MessageIndex startMessageIndex, int maxRecords, T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentList(sessionId, startFileId, startMessageIndex, maxRecords, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by file id. */

int ClientImplementation::_getContentListByFileId(T::SessionId sessionId, T::FileId fileId, T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByFileId(sessionId, fileId, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by file id list. */

int ClientImplementation::_getContentListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;
    C::FileIdList_var corbaFileIdList = new C::FileIdList();
    ContentServer::Corba::Converter::convert(fileIdList, corbaFileIdList);

    int result = mService->getContentListByFileIdList(sessionId, corbaFileIdList, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by file name. */

int ClientImplementation::_getContentListByFileName(T::SessionId sessionId,const std::string& filename,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByFileName(sessionId, filename.c_str(), corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}




/*! \brief Content Server: Protected hook: get content list by producer id. */

int ClientImplementation::_getContentListByProducerId(T::SessionId sessionId, T::ProducerId producerId, T::FileId startFileId, T::MessageIndex startMessageIndex, int maxRecords, T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByProducerId(sessionId, producerId, startFileId, startMessageIndex, maxRecords, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by producer name. */

int ClientImplementation::_getContentListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByProducerName(sessionId, producerName.c_str(), startFileId, startMessageIndex, maxRecords, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}








/*! \brief Content Server: Protected hook: get content list by generation id. */

int ClientImplementation::_getContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByGenerationId(sessionId, generationId, startFileId, startMessageIndex, maxRecords, requestFlags,corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by generation name. */

int ClientImplementation::_getContentListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByGenerationName(sessionId, generationName.c_str(), startFileId, startMessageIndex, maxRecords, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by generation id and time range. */

int ClientImplementation::_getContentListByGenerationIdAndTimeRange(T::SessionId sessionId,T::GenerationId generationId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByGenerationIdAndTimeRange(sessionId, generationId, startTime, endTime, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by generation name and time range. */

int ClientImplementation::_getContentListByGenerationNameAndTimeRange(T::SessionId sessionId,const std::string& generationName,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByGenerationNameAndTimeRange(sessionId, generationName.c_str(), startTime, endTime, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by source id. */

int ClientImplementation::_getContentListBySourceId(T::SessionId sessionId, T::SourceId sourceId, T::FileId startFileId, T::MessageIndex startMessageIndex, int maxRecords, T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListBySourceId(sessionId, sourceId, startFileId, startMessageIndex, maxRecords, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by parameter. */

int ClientImplementation::_getContentListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByParameter(sessionId, (CORBA::Octet)parameterKeyType, parameterKey.c_str(),parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime, endTime, requestFlags,corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by parameter and generation id. */

int ClientImplementation::_getContentListByParameterAndGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByParameterAndGenerationId(sessionId,generationId,(CORBA::Octet)parameterKeyType, parameterKey.c_str(),parameterLevelId,minLevel,maxLevel, forecastType, forecastNumber, geometryId, startTime, endTime, requestFlags, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by parameter and generation name. */

int ClientImplementation::_getContentListByParameterAndGenerationName(T::SessionId sessionId,const std::string& generationName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByParameterAndGenerationName(sessionId,generationName.c_str(),(CORBA::Octet)parameterKeyType, parameterKey.c_str(),parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime, endTime, requestFlags, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}




/*! \brief Content Server: Protected hook: get content list by parameter and producer id. */

int ClientImplementation::_getContentListByParameterAndProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByParameterAndProducerId(sessionId,producerId,(CORBA::Octet)parameterKeyType, parameterKey.c_str(),parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime, endTime, requestFlags, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by parameter and producer name. */

int ClientImplementation::_getContentListByParameterAndProducerName(T::SessionId sessionId,const std::string& producerName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByParameterAndProducerName(sessionId,producerName.c_str(),(CORBA::Octet)parameterKeyType, parameterKey.c_str(),parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime, endTime, requestFlags, corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list by parameter generation id and forecast time. */

int ClientImplementation::_getContentListByParameterGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel level,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t forecastTime,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListByParameterGenerationIdAndForecastTime(sessionId,generationId,(CORBA::Octet)parameterKeyType, parameterKey.c_str(),parameterLevelId,level,forecastType,forecastNumber,geometryId,forecastTime,corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content list of invalid integrity. */

int ClientImplementation::_getContentListOfInvalidIntegrity(T::SessionId sessionId,T::ContentInfoList& contentInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentInfoList;

    int result = mService->getContentListOfInvalidIntegrity(sessionId,corbaContentInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentInfoList, contentInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content geometry id list by generation id. */

int ClientImplementation::_getContentGeometryIdListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<T::GeometryId>& geometryIdList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GeometryIdList_var corbaGeometryIdList;

    int result = mService->getContentGeometryIdListByGenerationId(sessionId,generationId,corbaGeometryIdList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaGeometryIdList,geometryIdList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}




/*! \brief Content Server: Protected hook: get content param list by generation id. */

int ClientImplementation::_getContentParamListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ContentInfoList& contentParamList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfoList_var corbaContentParamList;

    int result = mService->getContentParamListByGenerationId(sessionId,generationId,corbaContentParamList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentParamList,contentParamList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content param key list by generation id. */

int ClientImplementation::_getContentParamKeyListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::StringList_var corbaParamKeyList;

    int result = mService->getContentParamKeyListByGenerationId(sessionId,generationId,(unsigned char)parameterKeyType,corbaParamKeyList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaParamKeyList,paramKeyList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content param key list by generation and geometry id. */

int ClientImplementation::_getContentParamKeyListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::StringList_var corbaParamKeyList;

    int result = mService->getContentParamKeyListByGenerationAndGeometryId(sessionId,generationId,geometryId,(unsigned char)parameterKeyType,corbaParamKeyList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaParamKeyList,paramKeyList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content param key list by generation geometry and level id. */

int ClientImplementation::_getContentParamKeyListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::StringList_var corbaParamKeyList;

    int result = mService->getContentParamKeyListByGenerationGeometryAndLevelId(sessionId,generationId,geometryId,levelId,(unsigned char)parameterKeyType,corbaParamKeyList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaParamKeyList,paramKeyList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content time list by generation id. */

int ClientImplementation::_getContentTimeListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<std::string>& contentTimeList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::TimeStringList_var corbaContentTimeList;

    int result = mService->getContentTimeListByGenerationId(sessionId,generationId,corbaContentTimeList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentTimeList,contentTimeList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}




/*! \brief Content Server: Protected hook: get content time range by producer and generation id. */

int ClientImplementation::_getContentTimeRangeByProducerAndGenerationId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationId generationId,time_t& startTime,time_t& endTime)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::Timestamp corbaStartTime = 0;
    C::Timestamp corbaEndTime = 0;

    int result = mService->getContentTimeRangeByProducerAndGenerationId(sessionId,producerId,generationId,corbaStartTime,corbaEndTime);

    if (result == 0)
    {
      startTime = (time_t)corbaStartTime;
      endTime = (time_t)corbaEndTime;
    }

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}




/*! \brief Content Server: Protected hook: get content time range by generation id. */

int ClientImplementation::_getContentTimeRangeByGenerationId(T::SessionId sessionId,T::GenerationId generationId,time_t& startTime,time_t& endTime)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::Timestamp corbaStartTime = 0;
    C::Timestamp corbaEndTime = 0;

    int result = mService->getContentTimeRangeByGenerationId(sessionId,generationId,corbaStartTime,corbaEndTime);

    if (result == 0)
    {
      startTime = (time_t)corbaStartTime;
      endTime = (time_t)corbaEndTime;
    }

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}




/*! \brief Content Server: Protected hook: get content time list by generation and geometry id. */

int ClientImplementation::_getContentTimeListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::set<std::string>& contentTimeList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::TimeStringList_var corbaContentTimeList;

    int result = mService->getContentTimeListByGenerationAndGeometryId(sessionId,generationId,geometryId,corbaContentTimeList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentTimeList,contentTimeList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content level list by generation geometry and level id. */

int ClientImplementation::_getContentLevelListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::LevelList_var corbaLevelList;

    int result = mService->getContentLevelListByGenerationGeometryAndLevelId(sessionId,generationId,geometryId,levelId,corbaLevelList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaLevelList,contentLevelList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content level list by parameter generation geometry and level id. */

int ClientImplementation::_getContentLevelListByParameterGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::string parameterKey,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::LevelList_var corbaLevelList;

    int result = mService->getContentLevelListByParameterGenerationGeometryAndLevelId(sessionId,generationId,geometryId,parameterKey.c_str(),levelId,corbaLevelList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaLevelList,contentLevelList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content time list by generation geometry and level id. */

int ClientImplementation::_getContentTimeListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<std::string>& contentTimeList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::TimeStringList_var corbaContentTimeList;

    int result = mService->getContentTimeListByGenerationGeometryAndLevelId(sessionId,generationId,geometryId,levelId,corbaContentTimeList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentTimeList,contentTimeList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content time list by producer id. */

int ClientImplementation::_getContentTimeListByProducerId(T::SessionId sessionId,T::ProducerId producerId,std::set<std::string>& contentTimeList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::TimeStringList_var corbaContentTimeList;

    int result = mService->getContentTimeListByProducerId(sessionId,producerId,corbaContentTimeList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaContentTimeList,contentTimeList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get content count. */

int ClientImplementation::_getContentCount(T::SessionId sessionId,uint& count)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::UInt32 corbaCount = 0;

    int result = mService->getContentCount(sessionId, corbaCount);

    if (result == 0)
      count = corbaCount;

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: set content info. */

int ClientImplementation::_setContentInfo(T::SessionId sessionId, T::ContentInfo& contentInfo)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::ContentInfo_var corbaContentInfo = new C::ContentInfo();
    ContentServer::Corba::Converter::convert(contentInfo, corbaContentInfo);

    int result = mService->setContentInfo(sessionId, corbaContentInfo);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get hash by producer id. */

int ClientImplementation::_getHashByProducerId(T::SessionId sessionId,T::ProducerId producerId,UInt64 & hash)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::Hash corbaHash = 0;

    int result = mService->getHashByProducerId(sessionId,producerId,corbaHash);

    if (result == 0)
      hash = corbaHash;

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Content Server: Protected hook: get level info list. */

int ClientImplementation::_getLevelInfoList(T::SessionId sessionId,T::LevelInfoList& levelInfoList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::LevelInfoList_var corbaLevelInfoList;

    int result = mService->getLevelInfoList(sessionId,corbaLevelInfoList);

    if (result == 0)
      ContentServer::Corba::Converter::convert(corbaLevelInfoList, levelInfoList);

    mLastAccessTime = time(nullptr);
    return result;
  }
  CATCH_EXCEPTION
}



}
}
}

