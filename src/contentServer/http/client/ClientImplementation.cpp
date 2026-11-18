#include "ClientImplementation.h"
#include <macgyver/Exception.h>
#include <grid-files/common/GeneralFunctions.h>
#include <cstdio>
#include <memory>
#include <set>
#include <vector>
#include "../../definition/ContentInfo.h"
#include "../../definition/ContentInfoList.h"
#include "../../definition/EventInfo.h"
#include "../../definition/EventInfoList.h"
#include "../../definition/FileAndContent.h"
#include "../../definition/FileInfo.h"
#include "../../definition/FileInfoList.h"
#include "../../definition/ForecastTime.h"
#include "../../definition/GenerationInfo.h"
#include "../../definition/GenerationInfoList.h"
#include "../../definition/GeometryInfo.h"
#include "../../definition/GeometryInfoList.h"
#include "../../definition/LevelInfo.h"
#include "../../definition/LevelInfoList.h"
#include "../../definition/ProducerInfo.h"
#include "../../definition/ProducerInfoList.h"
#include "../../definition/ServiceInterface.h"
#include "../../definition/ServiceResults.h"
#include "../common/RequestMessage.h"
#include "../common/ResponseMessage.h"
#include <fmt/format.h>
#include <string>



namespace SmartMet
{
namespace ContentServer
{
namespace HTTP
{




/*! \brief Content Server: Constructor. */

ClientImplementation::ClientImplementation()
{
  try
  {
    mImplementationType = Implementation::HttpClient;
    curl_global_init(CURL_GLOBAL_ALL);
    curl = curl_easy_init();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Destructor. */

ClientImplementation::~ClientImplementation()
{
  try
  {
    if (curl != nullptr)
      curl_easy_cleanup(curl);

    curl_global_cleanup();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Content Server: Init. */

void ClientImplementation::init(std::string url)
{
  try
  {
    mUrl = url;
    mSourceInfo = url;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: clear. */

int ClientImplementation::_clear(T::SessionId sessionId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","clear");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: reload. */

int ClientImplementation::_reload(T::SessionId sessionId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","reload");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Content Server: Protected hook: get content change time. */

int ClientImplementation::_getContentChangeTime(T::SessionId sessionId,time_t& changeTime)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getContentChangeTime");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      changeTime = response.getLineValueByKey("changeTime");
    else
      changeTime = 0;

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Content Server: Protected hook: add producer info. */

int ClientImplementation::_addProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","addProducerInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("producerInfo",producerInfo.getCsv());

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      producerInfo.setCsv(response.getLineByKey("producerInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete producer info by id. */

int ClientImplementation::_deleteProducerInfoById(T::SessionId sessionId,T::ProducerId producerId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteProducerInfoById");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete producer info by name. */

int ClientImplementation::_deleteProducerInfoByName(T::SessionId sessionId,const std::string& producerName)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteProducerInfoByName");
    request.addLine("sessionId",sessionId);
    request.addLine("producerName",producerName);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete producer info list by source id. */

int ClientImplementation::_deleteProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteProducerInfoListBySourceId");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceId",sourceId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get producer info by id. */

int ClientImplementation::_getProducerInfoById(T::SessionId sessionId,T::ProducerId producerId,T::ProducerInfo& producerInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getProducerInfoById");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      producerInfo.setCsv(response.getLineByKey("producerInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get producer info by name. */

int ClientImplementation::_getProducerInfoByName(T::SessionId sessionId,const std::string& producerName,T::ProducerInfo& producerInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getProducerInfoByName");
    request.addLine("sessionId",sessionId);
    request.addLine("producerName",producerName);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      producerInfo.setCsv(response.getLineByKey("producerInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get producer info list. */

int ClientImplementation::_getProducerInfoList(T::SessionId sessionId,T::ProducerInfoList& producerInfoList)
{
  try
  {
    producerInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getProducerInfoList");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("producerInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ProducerInfo();
        info->setCsv(lines[t]);
        producerInfoList.addProducerInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get producer info list by parameter. */

int ClientImplementation::_getProducerInfoListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ProducerInfoList& producerInfoList)
{
  try
  {
    producerInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getProducerInfoListByParameter");
    request.addLine("sessionId",sessionId);
    request.addLine("parameterKeyType",parameterKeyType);
    request.addLine("parameterKey",parameterKey);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("producerInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ProducerInfo();
        info->setCsv(lines[t]);
        producerInfoList.addProducerInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get producer info list by source id. */

int ClientImplementation::_getProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::ProducerInfoList& producerInfoList)
{
  try
  {
    producerInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getProducerInfoListBySourceId");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceId",sourceId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("producerInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ProducerInfo();
        info->setCsv(lines[t]);
        producerInfoList.addProducerInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get producer info count. */

int ClientImplementation::_getProducerInfoCount(T::SessionId sessionId,uint& count)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getProducerInfoCount");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      count = response.getLineValueByKey("count");
    else
      count = 0;

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get producer name and geometry list. */

int ClientImplementation::_getProducerNameAndGeometryList(T::SessionId sessionId,std::set<std::string>& list)
{
  try
  {
    list.clear();

    T::RequestMessage request;

    request.addLine("method","getProducerNameAndGeometryList");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("line",lines);
      for (uint t=0; t<len; t++)
      {
        list.insert(lines[t]);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get producer parameter list. */

int ClientImplementation::_getProducerParameterList(T::SessionId sessionId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list)
{
  try
  {
    list.clear();

    T::RequestMessage request;

    request.addLine("method","getProducerParameterList");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceParameterKeyType",sourceParameterKeyType);
    request.addLine("targetParameterKeyType",targetParameterKeyType);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("line",lines);
      for (uint t=0; t<len; t++)
      {
        list.insert(lines[t]);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get producer parameter list by producer id. */

int ClientImplementation::_getProducerParameterListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list)
{
  try
  {
    list.clear();

    T::RequestMessage request;

    request.addLine("method","getProducerParameterListByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);
    request.addLine("sourceParameterKeyType",sourceParameterKeyType);
    request.addLine("targetParameterKeyType",targetParameterKeyType);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("line",lines);
      for (uint t=0; t<len; t++)
      {
        list.insert(lines[t]);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: set producer info. */

int ClientImplementation::_setProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","setProducerInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("producerInfo",producerInfo.getCsv());

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: add generation info. */

int ClientImplementation::_addGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","addGenerationInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("generationInfo",generationInfo.getCsv());

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      generationInfo.setCsv(response.getLineByKey("generationInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete generation info by id. */

int ClientImplementation::_deleteGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteGenerationInfoById");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete generation info by name. */

int ClientImplementation::_deleteGenerationInfoByName(T::SessionId sessionId,const std::string& generationName)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteGenerationInfoByName");
    request.addLine("sessionId",sessionId);
    request.addLine("generationName",generationName);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete generation info list by id list. */

int ClientImplementation::_deleteGenerationInfoListByIdList(T::SessionId sessionId,std::set<T::GenerationId>& generationIdList)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteGenerationInfoListByIdList");
    request.addLine("sessionId",sessionId);

    for (unsigned long it : generationIdList)
      request.addLine("generationId",it);


    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
 }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete generation info list by producer id. */

int ClientImplementation::_deleteGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteGenerationInfoListByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete generation info list by producer name. */

int ClientImplementation::_deleteGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteGenerationInfoListByProducerName");
    request.addLine("sessionId",sessionId);
    request.addLine("producerName",producerName);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete generation info list by source id. */

int ClientImplementation::_deleteGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteGenerationInfoListBySourceId");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceId",sourceId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get generation id geometry id and forecast time list. */

int ClientImplementation::_getGenerationIdGeometryIdAndForecastTimeList(T::SessionId sessionId,std::set<std::string>& list)
{
  try
  {
    list.clear();

    T::RequestMessage request;

    request.addLine("method","getGenerationIdGeometryIdAndForecastTimeList");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("line",lines);
      for (uint t=0; t<len; t++)
      {
        list.insert(lines[t]);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get generation info by id. */

int ClientImplementation::_getGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GenerationInfo& generationInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getGenerationInfoById");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      generationInfo.setCsv(response.getLineByKey("generationInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get generation info by name. */

int ClientImplementation::_getGenerationInfoByName(T::SessionId sessionId,const std::string& generationName,T::GenerationInfo& generationInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getGenerationInfoByName");
    request.addLine("sessionId",sessionId);
    request.addLine("generationName",generationName);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      generationInfo.setCsv(response.getLineByKey("generationInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get generation info list. */

int ClientImplementation::_getGenerationInfoList(T::SessionId sessionId,T::GenerationInfoList& generationInfoList)
{
  try
  {
    generationInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getGenerationInfoList");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("generationInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::GenerationInfo();
        info->setCsv(lines[t]);
        generationInfoList.addGenerationInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get generation info list by geometry id. */

int ClientImplementation::_getGenerationInfoListByGeometryId(T::SessionId sessionId,T::GeometryId geometryId,T::GenerationInfoList& generationInfoList)
{
  try
  {
    generationInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getGenerationInfoListByGeometryId");
    request.addLine("sessionId",sessionId);
    request.addLine("geometryId",geometryId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("generationInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::GenerationInfo();
        info->setCsv(lines[t]);
        generationInfoList.addGenerationInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get generation info list by producer id. */

int ClientImplementation::_getGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationInfoList& generationInfoList)
{
  try
  {
    generationInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getGenerationInfoListByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("generationInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::GenerationInfo();
        info->setCsv(lines[t]);
        generationInfoList.addGenerationInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get generation info list by producer name. */

int ClientImplementation::_getGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::GenerationInfoList& generationInfoList)
{
  try
  {
    generationInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getGenerationInfoListByProducerName");
    request.addLine("sessionId",sessionId);
    request.addLine("producerName",producerName);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("generationInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::GenerationInfo();
        info->setCsv(lines[t]);
        generationInfoList.addGenerationInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get generation info list by source id. */

int ClientImplementation::_getGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GenerationInfoList& generationInfoList)
{
  try
  {
    generationInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getGenerationInfoListBySourceId");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceId",sourceId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("generationInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::GenerationInfo();
        info->setCsv(lines[t]);
        generationInfoList.addGenerationInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get last generation info by producer id and status. */

int ClientImplementation::_getLastGenerationInfoByProducerIdAndStatus(T::SessionId sessionId,T::ProducerId producerId,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getLastGenerationInfoByProducerIdAndStatus");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);
    request.addLine("generationStatus",generationStatus);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      generationInfo.setCsv(response.getLineByKey("generationInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get last generation info by producer name and status. */

int ClientImplementation::_getLastGenerationInfoByProducerNameAndStatus(T::SessionId sessionId,const std::string& producerName,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getLastGenerationInfoByProducerNameAndStatus");
    request.addLine("sessionId",sessionId);
    request.addLine("producerName",producerName);
    request.addLine("generationStatus",generationStatus);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      generationInfo.setCsv(response.getLineByKey("generationInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get generation info count. */

int ClientImplementation::_getGenerationInfoCount(T::SessionId sessionId,uint& count)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getGenerationInfoCount");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      count = response.getLineValueByKey("count");
    else
      count = 0;

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: set generation info. */

int ClientImplementation::_setGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","setGenerationInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("generationInfo",generationInfo.getCsv());

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: set generation info status by id. */

int ClientImplementation::_setGenerationInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,uchar status)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","setGenerationInfoStatusById");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("status",status);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: set generation info status by name. */

int ClientImplementation::_setGenerationInfoStatusByName(T::SessionId sessionId,const std::string& generationName,uchar status)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","setGenerationInfoStatusByName");
    request.addLine("sessionId",sessionId);
    request.addLine("generationName",generationName);
    request.addLine("status",status);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: add geometry info. */

int ClientImplementation::_addGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","addGeometryInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("geometryInfo",geometryInfo.getCsv());

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      geometryInfo.setCsv(response.getLineByKey("geometryInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete geometry info by id. */

int ClientImplementation::_deleteGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteGeometryInfoById");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("geometryId",geometryId);
    request.addLine("levelId",levelId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: delete geometry info list by generation id. */

int ClientImplementation::_deleteGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteGeometryInfoListByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: delete geometry info list by producer id. */

int ClientImplementation::_deleteGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteGeometryInfoListByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: delete geometry info list by source id. */

int ClientImplementation::_deleteGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteGeometryInfoListBySourceId");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceId",sourceId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: get geometry info by id. */

int ClientImplementation::_getGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::GeometryInfo& geometryInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getGeometryInfoById");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("geometryId",geometryId);
    request.addLine("levelId",levelId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      geometryInfo.setCsv(response.getLineByKey("geometryInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: get geometry info list. */

int ClientImplementation::_getGeometryInfoList(T::SessionId sessionId,T::GeometryInfoList& geometryInfoList)
{
  try
  {
    geometryInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getGeometryInfoList");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("geometryInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::GeometryInfo();
        info->setCsv(lines[t]);
        geometryInfoList.addGeometryInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: get geometry info list by generation id. */

int ClientImplementation::_getGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryInfoList& geometryInfoList)
{
  try
  {
    geometryInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getGeometryInfoListByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("geometryInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::GeometryInfo();
        info->setCsv(lines[t]);
        geometryInfoList.addGeometryInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: get geometry info list by producer id. */

int ClientImplementation::_getGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GeometryInfoList& geometryInfoList)
{
  try
  {
    geometryInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getGeometryInfoListByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("geometryInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::GeometryInfo();
        info->setCsv(lines[t]);
        geometryInfoList.addGeometryInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: get geometry info list by source id. */

int ClientImplementation::_getGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GeometryInfoList& geometryInfoList)
{
  try
  {
    geometryInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getGeometryInfoListBySourceId");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceId",sourceId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("geometryInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::GeometryInfo();
        info->setCsv(lines[t]);
        geometryInfoList.addGeometryInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: get geometry info count. */

int ClientImplementation::_getGeometryInfoCount(T::SessionId sessionId,uint& count)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getGeometryInfoCount");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      count = response.getLineValueByKey("count");
    else
      count = 0;

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: set geometry info. */

int ClientImplementation::_setGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","setGeometryInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("geometryInfo",geometryInfo.getCsv());

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: set geometry info status by id. */

int ClientImplementation::_setGeometryInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,uchar status)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","setGeometryInfoStatusById");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("geometryId",geometryId);
    request.addLine("levelId",levelId);
    request.addLine("status",status);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: add file info. */

int ClientImplementation::_addFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","addFileInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("fileInfo",fileInfo.getCsv());

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      fileInfo.setCsv(response.getLineByKey("fileInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: add file info with content list. */

int ClientImplementation::_addFileInfoWithContentList(T::SessionId sessionId,T::FileInfo& fileInfo,T::ContentInfoList& contentInfoList)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","addFileInfoWithContentList");
    request.addLine("sessionId",sessionId);
    request.addLine("fileInfo",fileInfo.getCsv());

    uint len = contentInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
      request.addLine("contentInfo",info->getCsv());
    }

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      fileInfo.setCsv(response.getLineByKey("fileInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: add file info list with content. */

int ClientImplementation::_addFileInfoListWithContent(T::SessionId sessionId,uint requestFlags,std::vector<T::FileAndContent>& fileAndContentList)
{
  try
  {
    T::RequestMessage request;

    uint length = fileAndContentList.size();

    request.addLine("method","addFileInfoListWithContent");
    request.addLine("sessionId",sessionId);
    request.addLine("requestFlags",requestFlags);
    request.addLine("length",length);

    std::string tmp;
    for (uint f=0; f<length; f++)
    {
      tmp = fmt::format("fileInfo.{:d}",f);
      request.addLine(tmp.c_str(),fileAndContentList[f].mFileInfo.getCsv());

      tmp = fmt::format("contentInfo.{:d}",f);

      uint len = fileAndContentList[f].mContentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = fileAndContentList[f].mContentInfoList.getContentInfoByIndex(t);
        request.addLine(tmp.c_str(),info->getCsv());
      }
    }

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      std::string tmp;
      for (uint f=0; f<length; f++)
      {
        tmp = fmt::format("fileInfo.{:d}",f);
        fileAndContentList[f].mFileInfo.setCsv(response.getLineByKey(tmp.c_str()));

        tmp = fmt::format("contentInfo.{:d}",f);
        string_vec lines;
        uint len = response.getLinesByKey(tmp.c_str(),lines);
        for (uint t=0; t<len; t++)
        {
          T::ContentInfo *info = fileAndContentList[f].mContentInfoList.getContentInfoByIndex(t);
          if (info!= nullptr)
            info->setCsv(lines[t]);
        }
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete file info by id. */

int ClientImplementation::_deleteFileInfoById(T::SessionId sessionId,T::FileId fileId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteFileInfoById");
    request.addLine("sessionId",sessionId);
    request.addLine("fileId",fileId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete file info by name. */

int ClientImplementation::_deleteFileInfoByName(T::SessionId sessionId,const std::string& filename)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteFileInfoByName");
    request.addLine("sessionId",sessionId);
    request.addLine("filename",filename);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete file info list by forecast time list. */

int ClientImplementation::_deleteFileInfoListByForecastTimeList(T::SessionId sessionId,std::vector<T::ForecastTime>& forecastTimeList)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteFileInfoListByForecastTimeList");
    request.addLine("sessionId",sessionId);

    for (auto& it : forecastTimeList)
    {
      request.addLine("forecastTime",it.getCsv());
    }

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete file info list by producer id. */

int ClientImplementation::_deleteFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteFileInfoListByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);

   T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
 }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete file info list by producer name. */

int ClientImplementation::_deleteFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteFileInfoListByProducerName");
    request.addLine("sessionId",sessionId);
    request.addLine("producerName",producerName);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete file info list by generation id. */

int ClientImplementation::_deleteFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteFileInfoListByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete file info list by generation id and forecast time. */

int ClientImplementation::_deleteFileInfoListByGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ForecastType forecastType,T::ForecastNumber forecastNumber,const std::string& forecastTime)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteFileInfoListByGenerationIdAndForecastTime");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("geometryId",geometryId);
    request.addLine("forecastType",forecastType);
    request.addLine("forecastNumber",forecastNumber);
    request.addLine("forecastTime",forecastTime);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete file info list by generation name. */

int ClientImplementation::_deleteFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteFileInfoListByGenerationName");
    request.addLine("sessionId",sessionId);
    request.addLine("generationName",generationName);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete file info list by source id. */

int ClientImplementation::_deleteFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteFileInfoListBySourceId");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceId",sourceId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
 }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete file info list by file id list. */

int ClientImplementation::_deleteFileInfoListByFileIdList(T::SessionId sessionId,std::set<T::FileId>& fileIdList)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteFileInfoListByFileIdList");
    request.addLine("sessionId",sessionId);

    for (unsigned long it : fileIdList)
      request.addLine("fileId",it);


    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
 }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info by id. */

int ClientImplementation::_getFileInfoById(T::SessionId sessionId,T::FileId fileId,T::FileInfo& fileInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getFileInfoById");
    request.addLine("sessionId",sessionId);
    request.addLine("fileId",fileId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      fileInfo.setCsv(response.getLineByKey("fileInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info by name. */

int ClientImplementation::_getFileInfoByName(T::SessionId sessionId,const std::string& filename,T::FileInfo& fileInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getFileInfoByName");
    request.addLine("sessionId",sessionId);
    request.addLine("filename",filename);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      fileInfo.setCsv(response.getLineByKey("fileInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info list. */

int ClientImplementation::_getFileInfoList(T::SessionId sessionId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  try
  {
    fileInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getFileInfoList");
    request.addLine("sessionId",sessionId);
    request.addLine("startFileId",startFileId);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("fileInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::FileInfo();
        info->setCsv(lines[t]);
        fileInfoList.addFileInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info list by file id list. */

int ClientImplementation::_getFileInfoListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::FileInfoList& fileInfoList)
{
  try
  {
    fileInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getFileInfoListByFileIdList");
    request.addLine("sessionId",sessionId);

    for (unsigned long & it : fileIdList)
      request.addLine("fileId",it);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("fileInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::FileInfo();
        info->setCsv(lines[t]);
        fileInfoList.addFileInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Content Server: Protected hook: get file info list by producer id. */

int ClientImplementation::_getFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  try
  {
    fileInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getFileInfoListByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);
    request.addLine("startFileId",startFileId);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("fileInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::FileInfo();
        info->setCsv(lines[t]);
        fileInfoList.addFileInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info list by producer name. */

int ClientImplementation::_getFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  try
  {
    fileInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getFileInfoListByProducerName");
    request.addLine("sessionId",sessionId);
    request.addLine("producerName",producerName);
    request.addLine("startFileId",startFileId);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("fileInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::FileInfo();
        info->setCsv(lines[t]);
        fileInfoList.addFileInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info list by generation id. */

int ClientImplementation::_getFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  try
  {
    fileInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getFileInfoListByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("startFileId",startFileId);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("fileInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::FileInfo();
        info->setCsv(lines[t]);
        fileInfoList.addFileInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info list by generation name. */

int ClientImplementation::_getFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  try
  {
    fileInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getFileInfoListByGenerationName");
    request.addLine("sessionId",sessionId);
    request.addLine("generationName",generationName);
    request.addLine("startFileId",startFileId);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("fileInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::FileInfo();
        info->setCsv(lines[t]);
        fileInfoList.addFileInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info count. */

int ClientImplementation::_getFileInfoCount(T::SessionId sessionId,uint& count)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getFileInfoCount");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      count = response.getLineValueByKey("count");
    else
      count = 0;

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info count by producer id. */

int ClientImplementation::_getFileInfoCountByProducerId(T::SessionId sessionId,T::ProducerId producerId,uint& count)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getFileInfoCountByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      count = response.getLineValueByKey("count");
    else
      count = 0;

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info count by generation id. */

int ClientImplementation::_getFileInfoCountByGenerationId(T::SessionId sessionId,T::GenerationId generationId,uint& count)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getFileInfoCountByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      count = response.getLineValueByKey("count");
    else
      count = 0;

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info count by source id. */

int ClientImplementation::_getFileInfoCountBySourceId(T::SessionId sessionId,T::SourceId sourceId,uint& count)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getFileInfoCountBySourceId");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceId",sourceId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      count = response.getLineValueByKey("count");
    else
      count = 0;

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get file info list by source id. */

int ClientImplementation::_getFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  try
  {
    fileInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getFileInfoListBySourceId");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceId",sourceId);
    request.addLine("startFileId",startFileId);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("fileInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::FileInfo();
        info->setCsv(lines[t]);
        fileInfoList.addFileInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: set file info. */

int ClientImplementation::_setFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","setFileInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("fileInfo",fileInfo.getCsv());

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: add event info. */

int ClientImplementation::_addEventInfo(T::SessionId sessionId,T::EventInfo& eventInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","addEventInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("eventInfo",eventInfo.getCsv());

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      eventInfo.setCsv(response.getLineByKey("eventInfo"));
    else if (result == Result::DATA_NOT_FOUND)
    {
      Int64 serverTime = 0;
      if (response.getLineByKey("serverTime",serverTime))
        eventInfo.mServerTime = static_cast<time_t>(serverTime);
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get last event info. */

int ClientImplementation::_getLastEventInfo(T::SessionId sessionId,uint requestingServerId,T::EventInfo& eventInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getLastEventInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("requestingServerId",requestingServerId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      eventInfo.setCsv(response.getLineByKey("eventInfo"));
    else if (result == Result::DATA_NOT_FOUND)
    {
      Int64 serverTime = 0;
      if (response.getLineByKey("serverTime",serverTime))
        eventInfo.mServerTime = static_cast<time_t>(serverTime);
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get event info list. */

int ClientImplementation::_getEventInfoList(T::SessionId sessionId,uint requestingServerId,T::EventId startEventId,int maxRecords,T::EventInfoList& eventInfoList)
{
  try
  {
    eventInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getEventInfoList");
    request.addLine("sessionId",sessionId);
    request.addLine("requestingServerId",requestingServerId);
    request.addLine("startEventId",startEventId);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("eventInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::EventInfo();
        info->setCsv(lines[t]);
        eventInfoList.addEventInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get event info count. */

int ClientImplementation::_getEventInfoCount(T::SessionId sessionId,uint& count)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getEventInfoCount");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      count = response.getLineValueByKey("count");
    else
      count = 0;

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: add content info. */

int ClientImplementation::_addContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","addContent");
    request.addLine("sessionId",sessionId);
    request.addLine("contentInfo",contentInfo.getCsv());

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      contentInfo.setCsv(response.getLineByKey("contentInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: add content list. */

int ClientImplementation::_addContentList(T::SessionId sessionId,T::ContentInfoList& contentInfoList)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","addContentList");
    request.addLine("sessionId",sessionId);
    uint len = contentInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
      request.addLine("contentInfo",info->getCsv());
    }

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete content info. */

int ClientImplementation::_deleteContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteContentInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("fileId",fileId);
    request.addLine("messageIndex",messageIndex);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete content list by file id. */

int ClientImplementation::_deleteContentListByFileId(T::SessionId sessionId,T::FileId fileId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteContentListByFileId");
    request.addLine("sessionId",sessionId);
    request.addLine("fileId",fileId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete content list by file name. */

int ClientImplementation::_deleteContentListByFileName(T::SessionId sessionId,const std::string& filename)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteContentListByFileName");
    request.addLine("sessionId",sessionId);
    request.addLine("filename",filename);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete content list by producer id. */

int ClientImplementation::_deleteContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteContentListByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete content list by producer name. */

int ClientImplementation::_deleteContentListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteContentListByProducerName");
    request.addLine("sessionId",sessionId);
    request.addLine("producerName",producerName);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete content list by generation id. */

int ClientImplementation::_deleteContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteContentListByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete content list by generation name. */

int ClientImplementation::_deleteContentListByGenerationName(T::SessionId sessionId,const std::string& generationName)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteContentListByGenerationName");
    request.addLine("sessionId",sessionId);
    request.addLine("generationName",generationName);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: delete content list by source id. */

int ClientImplementation::_deleteContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","deleteContentListBySourceId");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceId",sourceId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content info. */

int ClientImplementation::_getContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ContentInfo& contentInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getContentInfo");
    request.addLine("sessionId",sessionId);
    request.addLine("fileId",fileId);
    request.addLine("messageIndex",messageIndex);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      contentInfo.setCsv(response.getLineByKey("contentInfo"));

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list. */

int ClientImplementation::_getContentList(T::SessionId sessionId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentList");
    request.addLine("sessionId",sessionId);
    request.addLine("startFileId",startFileId);
    request.addLine("startMessageIndex",startMessageIndex);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by file id. */

int ClientImplementation::_getContentListByFileId(T::SessionId sessionId,T::FileId fileId,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByFileId");
    request.addLine("sessionId",sessionId);
    request.addLine("fileId",fileId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by file id list. */

int ClientImplementation::_getContentListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByFileIdList");
    request.addLine("sessionId",sessionId);

    for (unsigned long & it : fileIdList)
      request.addLine("fileId",it);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by file name. */

int ClientImplementation::_getContentListByFileName(T::SessionId sessionId,const std::string& filename,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByFileName");
    request.addLine("sessionId",sessionId);
    request.addLine("filename",filename);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by producer id. */

int ClientImplementation::_getContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);
    request.addLine("startFileId",startFileId);
    request.addLine("startMessageIndex",startMessageIndex);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by producer name. */

int ClientImplementation::_getContentListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByProducerName");
    request.addLine("sessionId",sessionId);
    request.addLine("producerName",producerName);
    request.addLine("startFileId",startFileId);
    request.addLine("startMessageIndex",startMessageIndex);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by generation id. */

int ClientImplementation::_getContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("startFileId",startFileId);
    request.addLine("startMessageIndex",startMessageIndex);
    request.addLine("maxRecords",maxRecords);
    request.addLine("requestFlags",requestFlags);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by generation name. */

int ClientImplementation::_getContentListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByGenerationName");
    request.addLine("sessionId",sessionId);
    request.addLine("generationName",generationName);
    request.addLine("startFileId",startFileId);
    request.addLine("startMessageIndex",startMessageIndex);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by generation id and time range. */

int ClientImplementation::_getContentListByGenerationIdAndTimeRange(T::SessionId sessionId,T::GenerationId generationId,const std::string& startTime,const std::string& endTime,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByGenerationIdAndTimeRange");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("startTime",startTime);
    request.addLine("endTime",endTime);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by generation name and time range. */

int ClientImplementation::_getContentListByGenerationNameAndTimeRange(T::SessionId sessionId,const std::string& generationName,const std::string& startTime,const std::string& endTime,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByGenerationNameAndTimeRange");
    request.addLine("sessionId",sessionId);
    request.addLine("generationName",generationName);
    request.addLine("startTime",startTime);
    request.addLine("endTime",endTime);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by source id. */

int ClientImplementation::_getContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListBySourceId");
    request.addLine("sessionId",sessionId);
    request.addLine("sourceId",sourceId);
    request.addLine("startFileId",startFileId);
    request.addLine("startMessageIndex",startMessageIndex);
    request.addLine("maxRecords",maxRecords);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by parameter. */

int ClientImplementation::_getContentListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByParameter");
    request.addLine("sessionId",sessionId);
    request.addLine("parameterKeyType",parameterKeyType);
    request.addLine("parameterKey",parameterKey);
    request.addLine("parameterLevelId",parameterLevelId);
    request.addLine("minLevel",minLevel);
    request.addLine("maxLevel",maxLevel);
    request.addLine("forecastType",forecastType);
    request.addLine("forecastNumber",forecastNumber);
    request.addLine("geometryId",geometryId);
    request.addLine("startTime",startTime);
    request.addLine("endTime",endTime);
    request.addLine("requestFlags",requestFlags);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by parameter and generation id. */

int ClientImplementation::_getContentListByParameterAndGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByParameterAndGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("parameterKeyType",parameterKeyType);
    request.addLine("parameterKey",parameterKey);
    request.addLine("parameterLevelId",parameterLevelId);
    request.addLine("minLevel",minLevel);
    request.addLine("maxLevel",maxLevel);
    request.addLine("forecastType",forecastType);
    request.addLine("forecastNumber",forecastNumber);
    request.addLine("geometryId",geometryId);
    request.addLine("startTime",startTime);
    request.addLine("endTime",endTime);
    request.addLine("requestFlags",requestFlags);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by parameter and generation name. */

int ClientImplementation::_getContentListByParameterAndGenerationName(T::SessionId sessionId,const std::string& generationName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByParameterAndGenerationName");
    request.addLine("sessionId",sessionId);
    request.addLine("generationName",generationName);
    request.addLine("parameterKeyType",parameterKeyType);
    request.addLine("parameterKey",parameterKey);
    request.addLine("parameterLevelId",parameterLevelId);
    request.addLine("minLevel",minLevel);
    request.addLine("maxLevel",maxLevel);
    request.addLine("forecastType",forecastType);
    request.addLine("forecastNumber",forecastNumber);
    request.addLine("geometryId",geometryId);
    request.addLine("startTime",startTime);
    request.addLine("endTime",endTime);
    request.addLine("requestFlags",requestFlags);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Content Server: Protected hook: get content list by parameter and producer id. */

int ClientImplementation::_getContentListByParameterAndProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByParameterAndProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);
    request.addLine("parameterKeyType",parameterKeyType);
    request.addLine("parameterKey",parameterKey);
    request.addLine("parameterLevelId",parameterLevelId);
    request.addLine("minLevel",minLevel);
    request.addLine("maxLevel",maxLevel);
    request.addLine("forecastType",forecastType);
    request.addLine("forecastNumber",forecastNumber);
    request.addLine("geometryId",geometryId);
    request.addLine("startTime",startTime);
    request.addLine("endTime",endTime);
    request.addLine("requestFlags",requestFlags);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: get content list by parameter and producer name. */

int ClientImplementation::_getContentListByParameterAndProducerName(T::SessionId sessionId,const std::string& producerName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByParameterAndProducerName");
    request.addLine("sessionId",sessionId);
    request.addLine("producerName",producerName);
    request.addLine("parameterKeyType",parameterKeyType);
    request.addLine("parameterKey",parameterKey);
    request.addLine("parameterLevelId",parameterLevelId);
    request.addLine("minLevel",minLevel);
    request.addLine("maxLevel",maxLevel);
    request.addLine("forecastType",forecastType);
    request.addLine("forecastNumber",forecastNumber);
    request.addLine("geometryId",geometryId);
    request.addLine("startTime",startTime);
    request.addLine("endTime",endTime);
    request.addLine("requestFlags",requestFlags);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content list by parameter generation id and forecast time. */

int ClientImplementation::_getContentListByParameterGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel level,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& forecastTime,T::ContentInfoList& contentInfoList)
{
  try
  {
    contentInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentListByParameterGenerationIdAndForecastTime");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("parameterKeyType",parameterKeyType);
    request.addLine("parameterKey",parameterKey);
    request.addLine("parameterLevelId",parameterLevelId);
    request.addLine("level",level);
    request.addLine("forecastType",forecastType);
    request.addLine("forecastNumber",forecastNumber);
    request.addLine("geometryId",geometryId);
    request.addLine("forecastTime",forecastTime);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentInfoList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


/*! \brief Content Server: Protected hook: get content geometry id list by generation id. */

int ClientImplementation::_getContentGeometryIdListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<T::GeometryId>& geometryIdList)
{
  try
  {
    geometryIdList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentGeometryIdListByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("geometryId",lines);
      for (uint t=0; t<len; t++)
      {
        geometryIdList.insert(toInt64(lines[t].c_str()));
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content param list by generation id. */

int ClientImplementation::_getContentParamListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ContentInfoList& contentParamList)
{
  try
  {
    contentParamList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentParamListByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo();
        info->setCsv(lines[t]);
        contentParamList.addContentInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content param key list by generation id. */

int ClientImplementation::_getContentParamKeyListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  try
  {
    paramKeyList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentParamKeyListByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("parameterKeyType",(unsigned char)parameterKeyType);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("paramKey",lines);
      for (uint t=0; t<len; t++)
      {
        paramKeyList.insert(lines[t]);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content param key list by generation and geometry id. */

int ClientImplementation::_getContentParamKeyListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  try
  {
    paramKeyList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentParamKeyListByGenerationAndGeometryId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("geometryId",geometryId);
    request.addLine("parameterKeyType",(unsigned char)parameterKeyType);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("paramKey",lines);
      for (uint t=0; t<len; t++)
      {
        paramKeyList.insert(lines[t]);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content param key list by generation geometry and level id. */

int ClientImplementation::_getContentParamKeyListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  try
  {
    paramKeyList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentParamKeyListByGenerationGeometryAndLevelId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("geometryId",geometryId);
    request.addLine("levelId",levelId);
    request.addLine("parameterKeyType",(unsigned char)parameterKeyType);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("paramKey",lines);
      for (uint t=0; t<len; t++)
      {
        paramKeyList.insert(lines[t]);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content time list by generation and geometry id. */

int ClientImplementation::_getContentTimeListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::set<std::string>& contentTimeList)
{
  try
  {
    contentTimeList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentTimeListByGenerationAndGeometryId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("geometryId",geometryId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentTime",lines);
      for (uint t=0; t<len; t++)
      {
        contentTimeList.insert(lines[t]);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content time list by generation geometry and level id. */

int ClientImplementation::_getContentTimeListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<std::string>& contentTimeList)
{
  try
  {
    contentTimeList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentTimeListByGenerationGeometryAndLevelId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("geometryId",geometryId);
    request.addLine("levelId",levelId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentTime",lines);
      for (uint t=0; t<len; t++)
      {
        contentTimeList.insert(lines[t]);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content level list by generation geometry and level id. */

int ClientImplementation::_getContentLevelListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  try
  {
    contentLevelList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentLevelListByGenerationGeometryAndLevelId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("geometryId",geometryId);
    request.addLine("levelId",levelId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("level",lines);
      for (uint t=0; t<len; t++)
      {
        contentLevelList.insert(toInt32(lines[t]));
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content level list by parameter generation geometry and level id. */

int ClientImplementation::_getContentLevelListByParameterGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::string parameterKey,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  try
  {
    contentLevelList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentLevelListByParameterGenerationGeometryAndLevelId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);
    request.addLine("geometryId",geometryId);
    request.addLine("parameterKey",parameterKey);
    request.addLine("levelId",levelId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("level",lines);
      for (uint t=0; t<len; t++)
      {
        contentLevelList.insert(toInt32(lines[t]));
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Protected hook: get content time list by generation id. */

int ClientImplementation::_getContentTimeListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<std::string>& contentTimeList)
{
  try
  {
    contentTimeList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentTimeListByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentTime",lines);
      for (uint t=0; t<len; t++)
      {
        contentTimeList.insert(lines[t]);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content time range by producer and generation id. */

int ClientImplementation::_getContentTimeRangeByProducerAndGenerationId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationId generationId,time_t& startTime,time_t& endTime)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getContentTimeRangeByProducerAndGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      startTime = (time_t)response.getLineInt64ValueByKey("startTime");
      endTime = (time_t)response.getLineInt64ValueByKey("endTime");
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content time range by generation id. */

int ClientImplementation::_getContentTimeRangeByGenerationId(T::SessionId sessionId,T::GenerationId generationId,time_t& startTime,time_t& endTime)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getContentTimeRangeByGenerationId");
    request.addLine("sessionId",sessionId);
    request.addLine("generationId",generationId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      startTime = (time_t)response.getLineInt64ValueByKey("startTime");
      endTime = (time_t)response.getLineInt64ValueByKey("endTime");
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Content Server: Protected hook: get content time list by producer id. */

int ClientImplementation::_getContentTimeListByProducerId(T::SessionId sessionId,T::ProducerId producerId,std::set<std::string>& contentTimeList)
{
  try
  {
    contentTimeList.clear();

    T::RequestMessage request;

    request.addLine("method","getContentTimeListByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("contentTime",lines);
      for (uint t=0; t<len; t++)
      {
        contentTimeList.insert(lines[t]);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get content count. */

int ClientImplementation::_getContentCount(T::SessionId sessionId,uint& count)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getContentCount");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
      count = response.getLineValueByKey("count");
    else
      count = 0;

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: set content info. */

int ClientImplementation::_setContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","setContent");
    request.addLine("sessionId",sessionId);
    request.addLine("contentInfo",contentInfo.getCsv());

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get hash by producer id. */

int ClientImplementation::_getHashByProducerId(T::SessionId sessionId,T::ProducerId producerId,UInt64 & hash)
{
  try
  {
    T::RequestMessage request;

    request.addLine("method","getHashByProducerId");
    request.addLine("sessionId",sessionId);
    request.addLine("producerId",producerId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    hash = 0;
    if (result == Result::OK)
      response.getLineByKey("hash",hash);

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Protected hook: get level info list. */

int ClientImplementation::_getLevelInfoList(T::SessionId sessionId,T::LevelInfoList& levelInfoList)
{
  try
  {
    levelInfoList.clear();

    T::RequestMessage request;

    request.addLine("method","getLevelInfoList");
    request.addLine("sessionId",sessionId);

    T::ResponseMessage response;

    sendRequest(request,response);

    int result = response.getLineValueByKey("result");
    if (result == Result::OK)
    {
      string_vec lines;
      uint len = response.getLinesByKey("levelInfo",lines);
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::LevelInfo();
        info->setCsv(lines[t]);
        levelInfoList.addLevelInfo(info);
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



namespace
{
size_t ClientImplementation_responseProcessing(const char *ptr, size_t /*size*/, size_t nmemb, void *userdata)
{
  try
  {
    auto *response = (T::ResponseMessage*)userdata;

    for (size_t t=0; t<nmemb; t++)
    {
      char ch = ptr[t];
      response->addChar(ch);
    }
    return nmemb;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}
}  // namespace




/*! \brief Content Server: Send request. */

void ClientImplementation::sendRequest(T::RequestMessage& request,T::ResponseMessage& response)
{
  try
  {
    if (curl)
    {
      curl_easy_setopt(curl,CURLOPT_PROXY,"");
      curl_easy_setopt(curl, CURLOPT_URL,mUrl.c_str());
      curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, ClientImplementation_responseProcessing);
      curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

      std::string data;
      data.reserve(request.getContentSize() + 100);

      uint lineCount = request.getLineCount();

      for (uint t=0; t<lineCount; t++)
      {
        std::string s = request.getLineByIndex(t);

        // The request is a list of lines: a line break in a value would inject extra lines

        if (s.find_first_of("\r\n") != std::string::npos)
        {
          Fmi::Exception exception(BCP,"A request value contains a line break!");
          exception.addParameter("Line",s.substr(0,s.find_first_of("\r\n")));
          throw exception;
        }

        data += s;
        data += "\n";
      }

      // The data must stay alive until the request has been performed
      curl_easy_setopt(curl, CURLOPT_POSTFIELDS,data.c_str());

      CURLcode res = curl_easy_perform(curl);
      if (res != CURLE_OK)
      {
        fprintf(stderr, "curl_easy_perform() failed: %s\n",curl_easy_strerror(res));

        // A response without the "result" line would be taken as a successful request.

        response = T::ResponseMessage();
        response.addLine("result",Result::NO_CONNECTION_TO_PERMANENT_STORAGE);
        response.addLine("resultString",curl_easy_strerror(res));
      }
    }

    response.addChar('\0');
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief The epoch forms of the time based content searches: the times are passed to the string forms
           (the base class versions only throw). */

int ClientImplementation::_getContentListByGenerationIdAndTimeRange(T::SessionId sessionId,T::GenerationId generationId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
{
  try
  {
    return _getContentListByGenerationIdAndTimeRange(sessionId,generationId,utcTimeFromTimeT(startTime),utcTimeFromTimeT(endTime),contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





int ClientImplementation::_getContentListByGenerationNameAndTimeRange(T::SessionId sessionId,const std::string& generationName,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
{
  try
  {
    return _getContentListByGenerationNameAndTimeRange(sessionId,generationName,utcTimeFromTimeT(startTime),utcTimeFromTimeT(endTime),contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





int ClientImplementation::_getContentListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    return _getContentListByParameter(sessionId,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,utcTimeFromTimeT(startTime),utcTimeFromTimeT(endTime),requestFlags,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





int ClientImplementation::_getContentListByParameterAndGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    return _getContentListByParameterAndGenerationId(sessionId,generationId,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,utcTimeFromTimeT(startTime),utcTimeFromTimeT(endTime),requestFlags,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





int ClientImplementation::_getContentListByParameterAndGenerationName(T::SessionId sessionId,const std::string& generationName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    return _getContentListByParameterAndGenerationName(sessionId,generationName,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,utcTimeFromTimeT(startTime),utcTimeFromTimeT(endTime),requestFlags,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





int ClientImplementation::_getContentListByParameterAndProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    return _getContentListByParameterAndProducerId(sessionId,producerId,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,utcTimeFromTimeT(startTime),utcTimeFromTimeT(endTime),requestFlags,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





int ClientImplementation::_getContentListByParameterAndProducerName(T::SessionId sessionId,const std::string& producerName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
{
  try
  {
    return _getContentListByParameterAndProducerName(sessionId,producerName,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,utcTimeFromTimeT(startTime),utcTimeFromTimeT(endTime),requestFlags,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





int ClientImplementation::_getContentListByParameterGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel level,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t forecastTime,T::ContentInfoList& contentInfoList)
{
  try
  {
    return _getContentListByParameterGenerationIdAndForecastTime(sessionId,generationId,parameterKeyType,parameterKey,parameterLevelId,level,forecastType,forecastNumber,geometryId,utcTimeFromTimeT(forecastTime),contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





}
}
}
