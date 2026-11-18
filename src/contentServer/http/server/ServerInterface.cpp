#include "ServerInterface.h"
#include <grid-files/common/ShowFunction.h>
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/common/Typedefs.h>
#include <grid-files/grid/Typedefs.h>
#include <macgyver/Exception.h>
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <set>
#include <string>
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


#define FUNCTION_TRACE FUNCTION_TRACE_OFF


namespace SmartMet
{
namespace ContentServer
{
namespace HTTP
{

namespace
{
// The most records one HTTP request may ask for. The clients ask for a page of records at
// a time; a larger request would copy the whole content table into one response.
const int MAX_RECORDS = 100000;

int clampMaxRecords(int maxRecords)
{
  return std::clamp(maxRecords,0,MAX_RECORDS);
}
}  // namespace


/*! \brief Content Server: Constructor. */

ServerInterface::ServerInterface()
{
  FUNCTION_TRACE
  try
  {
    mService = nullptr;
    mReadMethodsEnabled = true;
    mWriteMethodsEnabled = false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Destructor. */

ServerInterface::~ServerInterface()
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





/*! \brief Content Server: Init. */

void ServerInterface::init(ContentServer::ServiceInterface *service,bool readMethodsEnabled,bool writeMethodsEnabled)
{
  FUNCTION_TRACE
  try
  {
    if (service == nullptr)
      throw Fmi::Exception(BCP,"The 'service' parameter points to nullptr!");

    mService = service;
    mReadMethodsEnabled = readMethodsEnabled;
    mWriteMethodsEnabled = writeMethodsEnabled;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Process request. */

void ServerInterface::processRequest(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    // request.print(std::cout,0,0);

    if (mService == nullptr)
      throw Fmi::Exception(BCP,"The server not initialized!");

    std::string methodStr;

    if (!request.getLineByKey("method",methodStr))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: method");
      return;
    }

    const char *method = methodStr.c_str();

    // The methods are searched in the order of the tables: the first matching name is used.

    using RequestHandler = void (ServerInterface::*)(T::RequestMessage&,T::ResponseMessage&);
    struct RequestMethod
    {
      const char *name;
      RequestHandler handler;
    };

    static const RequestMethod writeMethods[] =
    {
      {"clear",&ServerInterface::clear},
      {"reload",&ServerInterface::reload},
      {"addProducerInfo",&ServerInterface::addProducerInfo},
      {"deleteProducerInfoById",&ServerInterface::deleteProducerInfoById},
      {"deleteProducerInfoByName",&ServerInterface::deleteProducerInfoByName},
      {"deleteProducerInfoListBySourceId",&ServerInterface::deleteProducerInfoListBySourceId},
      {"setProducerInfo",&ServerInterface::setProducerInfo},
      {"addGenerationInfo",&ServerInterface::addGenerationInfo},
      {"deleteGenerationInfoById",&ServerInterface::deleteGenerationInfoById},
      {"deleteGenerationInfoByName",&ServerInterface::deleteGenerationInfoByName},
      {"deleteGenerationInfoListByIdList",&ServerInterface::deleteGenerationInfoListByIdList},
      {"deleteGenerationInfoListByProducerId",&ServerInterface::deleteGenerationInfoListByProducerId},
      {"deleteGenerationInfoListByProducerName",&ServerInterface::deleteGenerationInfoListByProducerName},
      {"deleteGenerationInfoListBySourceId",&ServerInterface::deleteGenerationInfoListBySourceId},
      {"setGenerationInfoStatusById",&ServerInterface::setGenerationInfoStatusById},
      {"setGenerationInfoStatusByName",&ServerInterface::setGenerationInfoStatusByName},
      {"setGenerationInfo",&ServerInterface::setGenerationInfo},
      {"addGeometryInfo",&ServerInterface::addGeometryInfo},
      {"deleteGeometryInfoById",&ServerInterface::deleteGeometryInfoById},
      {"deleteGeometryInfoListByGenerationId",&ServerInterface::deleteGeometryInfoListByGenerationId},
      {"deleteGeometryInfoListByProducerId",&ServerInterface::deleteGeometryInfoListByProducerId},
      {"deleteGeometryInfoListBySourceId",&ServerInterface::deleteGeometryInfoListBySourceId},
      {"setGeometryInfo",&ServerInterface::setGeometryInfo},
      {"setGeometryInfoStatusById",&ServerInterface::setGeometryInfoStatusById},
      {"addFileInfo",&ServerInterface::addFileInfo},
      {"addFileInfoWithContentList",&ServerInterface::addFileInfoWithContentList},
      {"addFileInfoListWithContent",&ServerInterface::addFileInfoListWithContent},
      {"deleteFileInfoById",&ServerInterface::deleteFileInfoById},
      {"deleteFileInfoByName",&ServerInterface::deleteFileInfoByName},
      {"deleteFileInfoListByForecastTimeList",&ServerInterface::deleteFileInfoListByForecastTimeList},
      {"deleteFileInfoListByGenerationIdAndForecastTime",&ServerInterface::deleteFileInfoListByGenerationIdAndForecastTime},
      {"deleteFileInfoListByProducerId",&ServerInterface::deleteFileInfoListByProducerId},
      {"deleteFileInfoListByProducerName",&ServerInterface::deleteFileInfoListByProducerName},
      {"deleteFileInfoListByGenerationId",&ServerInterface::deleteFileInfoListByGenerationId},
      {"deleteFileInfoListByGenerationName",&ServerInterface::deleteFileInfoListByGenerationName},
      {"deleteFileInfoListBySourceId",&ServerInterface::deleteFileInfoListBySourceId},
      {"deleteFileInfoListByFileIdList",&ServerInterface::deleteFileInfoListByFileIdList},
      {"setFileInfo",&ServerInterface::setFileInfo},
      {"addEventInfo",&ServerInterface::addEventInfo},
      {"addContent",&ServerInterface::addContentInfo},
      {"addContentList",&ServerInterface::addContentList},
      {"setContent",&ServerInterface::setContentInfo},
      {"setContentInfo",&ServerInterface::setContentInfo},
      {"deleteContentInfo",&ServerInterface::deleteContentInfo},
      {"deleteContentListByFileId",&ServerInterface::deleteContentListByFileId},
      {"deleteContentListByFileName",&ServerInterface::deleteContentListByFileName},
      {"deleteContentListByProducerId",&ServerInterface::deleteContentListByProducerId},
      {"deleteContentListByProducerName",&ServerInterface::deleteContentListByProducerName},
      {"deleteContentListByGenerationId",&ServerInterface::deleteContentListByGenerationId},
      {"deleteContentListByGenerationName",&ServerInterface::deleteContentListByGenerationName},
      {"deleteContentListBySourceId",&ServerInterface::deleteContentListBySourceId}
    };

    static const RequestMethod readMethods[] =
    {
      {"getContentChangeTime",&ServerInterface::getContentChangeTime},
      {"getProducerInfoById",&ServerInterface::getProducerInfoById},
      {"getProducerInfoByName",&ServerInterface::getProducerInfoByName},
      {"getProducerInfoList",&ServerInterface::getProducerInfoList},
      {"getProducerInfoListByParameter",&ServerInterface::getProducerInfoListByParameter},
      {"getProducerInfoListBySourceId",&ServerInterface::getProducerInfoListBySourceId},
      {"getProducerInfoCount",&ServerInterface::getProducerInfoCount},
      {"getProducerNameAndGeometryList",&ServerInterface::getProducerNameAndGeometryList},
      {"getProducerParameterList",&ServerInterface::getProducerParameterList},
      {"getProducerParameterListByProducerId",&ServerInterface::getProducerParameterListByProducerId},
      {"getGenerationIdGeometryIdAndForecastTimeList",&ServerInterface::getGenerationIdGeometryIdAndForecastTimeList},
      {"getGenerationInfoById",&ServerInterface::getGenerationInfoById},
      {"getGenerationInfoByName",&ServerInterface::getGenerationInfoByName},
      {"getGenerationInfoList",&ServerInterface::getGenerationInfoList},
      {"getGenerationInfoListByGeometryId",&ServerInterface::getGenerationInfoListByGeometryId},
      {"getGenerationInfoListByProducerId",&ServerInterface::getGenerationInfoListByProducerId},
      {"getGenerationInfoListByProducerName",&ServerInterface::getGenerationInfoListByProducerName},
      {"getGenerationInfoListBySourceId",&ServerInterface::getGenerationInfoListBySourceId},
      {"getLastGenerationInfoByProducerIdAndStatus",&ServerInterface::getLastGenerationInfoByProducerIdAndStatus},
      {"getLastGenerationInfoByProducerNameAndStatus",&ServerInterface::getLastGenerationInfoByProducerNameAndStatus},
      {"getGenerationInfoCount",&ServerInterface::getGenerationInfoCount},
      {"getGeometryInfoById",&ServerInterface::getGeometryInfoById},
      {"getGeometryInfoList",&ServerInterface::getGeometryInfoList},
      {"getGeometryInfoListByGenerationId",&ServerInterface::getGeometryInfoListByGenerationId},
      {"getGeometryInfoListByProducerId",&ServerInterface::getGeometryInfoListByProducerId},
      {"getGeometryInfoListBySourceId",&ServerInterface::getGeometryInfoListBySourceId},
      {"getGeometryInfoCount",&ServerInterface::getGeometryInfoCount},
      {"getFileInfoById",&ServerInterface::getFileInfoById},
      {"getFileInfoByName",&ServerInterface::getFileInfoByName},
      {"getFileInfoList",&ServerInterface::getFileInfoList},
      {"getFileInfoListByFileIdList",&ServerInterface::getFileInfoListByFileIdList},
      {"getFileInfoListByProducerId",&ServerInterface::getFileInfoListByProducerId},
      {"getFileInfoListByProducerName",&ServerInterface::getFileInfoListByProducerName},
      {"getFileInfoListByGenerationId",&ServerInterface::getFileInfoListByGenerationId},
      {"getFileInfoListByGenerationName",&ServerInterface::getFileInfoListByGenerationName},
      {"getFileInfoListBySourceId",&ServerInterface::getFileInfoListBySourceId},
      {"getFileInfoCount",&ServerInterface::getFileInfoCount},
      {"getFileInfoCountByProducerId",&ServerInterface::getFileInfoCountByProducerId},
      {"getFileInfoCountByGenerationId",&ServerInterface::getFileInfoCountByGenerationId},
      {"getFileInfoCountBySourceId",&ServerInterface::getFileInfoCountBySourceId},
      {"getLastEventInfo",&ServerInterface::getLastEventInfo},
      {"getEventInfoList",&ServerInterface::getEventInfoList},
      {"getEventInfoCount",&ServerInterface::getEventInfoCount},
      {"getContentInfo",&ServerInterface::getContentInfo},
      {"getContentList",&ServerInterface::getContentList},
      {"getContentListByFileId",&ServerInterface::getContentListByFileId},
      {"getContentListByFileIdList",&ServerInterface::getContentListByFileIdList},
      {"getContentListByFileName",&ServerInterface::getContentListByFileName},
      {"getContentListByProducerId",&ServerInterface::getContentListByProducerId},
      {"getContentListByProducerName",&ServerInterface::getContentListByProducerName},
      {"getContentListByGenerationId",&ServerInterface::getContentListByGenerationId},
      {"getContentListByGenerationName",&ServerInterface::getContentListByGenerationName},
      {"getContentListByGenerationIdAndTimeRange",&ServerInterface::getContentListByGenerationIdAndTimeRange},
      {"getContentListByGenerationNameAndTimeRange",&ServerInterface::getContentListByGenerationNameAndTimeRange},
      {"getContentListBySourceId",&ServerInterface::getContentListBySourceId},
      {"getContentListByParameter",&ServerInterface::getContentListByParameter},
      {"getContentListByParameterAndGenerationId",&ServerInterface::getContentListByParameterAndGenerationId},
      {"getContentListByParameterAndGenerationName",&ServerInterface::getContentListByParameterAndGenerationName},
      {"getContentListByParameterAndProducerId",&ServerInterface::getContentListByParameterAndProducerId},
      {"getContentListByParameterAndProducerName",&ServerInterface::getContentListByParameterAndProducerName},
      {"getContentListByParameterGenerationIdAndForecastTime",&ServerInterface::getContentListByParameterGenerationIdAndForecastTime},
      {"getContentGeometryIdListByGenerationId",&ServerInterface::getContentGeometryIdListByGenerationId},
      {"getContentLevelListByGenerationGeometryAndLevelId",&ServerInterface::getContentLevelListByGenerationGeometryAndLevelId},
      {"getContentLevelListByParameterGenerationGeometryAndLevelId",&ServerInterface::getContentLevelListByParameterGenerationGeometryAndLevelId},
      {"getContentParamListByGenerationId",&ServerInterface::getContentParamListByGenerationId},
      {"getContentParamKeyListByGenerationId",&ServerInterface::getContentParamKeyListByGenerationId},
      {"getContentParamKeyListByGenerationAndGeometryId",&ServerInterface::getContentParamKeyListByGenerationAndGeometryId},
      {"getContentParamKeyListByGenerationGeometryAndLevelId",&ServerInterface::getContentParamKeyListByGenerationGeometryAndLevelId},
      {"getContentTimeListByGenerationId",&ServerInterface::getContentTimeListByGenerationId},
      {"getContentTimeRangeByGenerationId",&ServerInterface::getContentTimeRangeByGenerationId},
      {"getContentTimeRangeByProducerAndGenerationId",&ServerInterface::getContentTimeRangeByProducerAndGenerationId},
      {"getContentTimeListByGenerationAndGeometryId",&ServerInterface::getContentTimeListByGenerationAndGeometryId},
      {"getContentTimeListByGenerationGeometryAndLevelId",&ServerInterface::getContentTimeListByGenerationGeometryAndLevelId},
      {"getContentTimeListByProducerId",&ServerInterface::getContentTimeListByProducerId},
      {"getContentCount",&ServerInterface::getContentCount},
      {"getHashByProducerId",&ServerInterface::getHashByProducerId},
      {"getLevelInfoList",&ServerInterface::getLevelInfoList}
    };

    if (mWriteMethodsEnabled)
    {
      for (const auto& m : writeMethods)
      {
        if (strcasecmp(method,m.name) == 0)
        {
          (this->*m.handler)(request,response);
          return;
        }
      }
    }

    if (mReadMethodsEnabled)
    {
      for (const auto& m : readMethods)
      {
        if (strcasecmp(method,m.name) == 0)
        {
          (this->*m.handler)(request,response);
          return;
        }
      }
    }

    response.addLine("result",Result::UNKNOWN_METHOD);
    response.addLine("resultString","Unknown method: " + methodStr);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Clear. */

void ServerInterface::clear(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    int result = mService->clear(sessionId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Reload. */

void ServerInterface::reload(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    int result = mService->reload(sessionId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content change time. */

void ServerInterface::getContentChangeTime(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    time_t changeTime = 0;

    int result = mService->getContentChangeTime(sessionId,changeTime);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("changeTime",changeTime);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Add producer info. */

void ServerInterface::addProducerInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("producerInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerInfo");
      return;
    }

    T::ProducerInfo producerInfo(csv.c_str());

    int result = mService->addProducerInfo(sessionId,producerInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("producerInfoHeader",producerInfo.getCsvHeader());
      response.addLine("producerInfo",producerInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete producer info by id. */

void ServerInterface::deleteProducerInfoById(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    int result = mService->deleteProducerInfoById(sessionId,producerId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete producer info by name. */

void ServerInterface::deleteProducerInfoByName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string producerName;
    if (!request.getLineByKey("producerName",producerName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerName");
      return;
    }

    int result = mService->deleteProducerInfoByName(sessionId,producerName);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete producer info list by source id. */

void ServerInterface::deleteProducerInfoListBySourceId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::SourceId sourceId = 0;
    if (!request.getLineByKey("sourceId",sourceId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sourceId");
      return;
    }

    int result = mService->deleteProducerInfoListBySourceId(sessionId,sourceId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get producer info by id. */

void ServerInterface::getProducerInfoById(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    T::ProducerInfo producerInfo;

    int result = mService->getProducerInfoById(sessionId,producerId,producerInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("producerInfoHeader",producerInfo.getCsvHeader());
      response.addLine("producerInfo",producerInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get producer info by name. */

void ServerInterface::getProducerInfoByName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string producerName;
    if (!request.getLineByKey("producerName",producerName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerName");
      return;
    }

    T::ProducerInfo producerInfo;

    int result = mService->getProducerInfoByName(sessionId,producerName,producerInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("producerInfoHeader",producerInfo.getCsvHeader());
      response.addLine("producerInfo",producerInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get producer info list. */

void ServerInterface::getProducerInfoList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerInfoList producerInfoList;
    int result = mService->getProducerInfoList(sessionId,producerInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = producerInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ProducerInfo *info = producerInfoList.getProducerInfoByIndex(t);
        if (t == 0)
          response.addLine("producerInfoHeader",info->getCsvHeader());
        response.addLine("producerInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get producer info list by parameter. */

void ServerInterface::getProducerInfoListByParameter(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    unsigned char parameterKeyType = 0;
    if (!request.getLineByKey("parameterKeyType",parameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKeyType");
      return;
    }

    std::string parameterKey;
    if (!request.getLineByKey("parameterKey",parameterKey))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKey");
      return;
    }

    T::ProducerInfoList producerInfoList;
    int result = mService->getProducerInfoListByParameter(sessionId,parameterKeyType,parameterKey,producerInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = producerInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ProducerInfo *info = producerInfoList.getProducerInfoByIndex(t);
        if (t == 0)
          response.addLine("producerInfoHeader",info->getCsvHeader());
        response.addLine("producerInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get producer info list by source id. */

void ServerInterface::getProducerInfoListBySourceId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::SourceId sourceId = 0;
    if (!request.getLineByKey("sourceId",sourceId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sourceId");
      return;
    }

    T::ProducerInfoList producerInfoList;
    int result = mService->getProducerInfoListBySourceId(sessionId,sourceId,producerInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = producerInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ProducerInfo *info = producerInfoList.getProducerInfoByIndex(t);
        if (t == 0)
          response.addLine("producerInfoHeader",info->getCsvHeader());
        response.addLine("producerInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get producer info count. */

void ServerInterface::getProducerInfoCount(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    uint count = 0;

    int result = mService->getProducerInfoCount(sessionId,count);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("count",count);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get producer name and geometry list. */

void ServerInterface::getProducerNameAndGeometryList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::set<std::string> list;

    int result = mService->getProducerNameAndGeometryList(sessionId,list);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (const auto& it : list)
      {
        response.addLine("line",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get producer parameter list. */

void ServerInterface::getProducerParameterList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    int sourceParameterKeyType = 0;
    if (!request.getLineByKey("sourceParameterKeyType",sourceParameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sourceParameterKeyType");
      return;
    }

    int targetParameterKeyType = 0;
    if (!request.getLineByKey("targetParameterKeyType",targetParameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: targetParameterKeyType");
      return;
    }

    std::set<std::string> list;

    int result = mService->getProducerParameterList(sessionId,sourceParameterKeyType,targetParameterKeyType,list);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (const auto& it : list)
      {
        response.addLine("line",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get producer parameter list by producer id. */

void ServerInterface::getProducerParameterListByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    int sourceParameterKeyType = 0;
    if (!request.getLineByKey("sourceParameterKeyType",sourceParameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sourceParameterKeyType");
      return;
    }

    int targetParameterKeyType = 0;
    if (!request.getLineByKey("targetParameterKeyType",targetParameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: targetParameterKeyType");
      return;
    }

    std::set<std::string> list;

    int result = mService->getProducerParameterListByProducerId(sessionId,producerId,sourceParameterKeyType,targetParameterKeyType,list);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (const auto& it : list)
      {
        response.addLine("line",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Set producer info. */

void ServerInterface::setProducerInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("producerInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerInfo");
      return;
    }

    T::ProducerInfo producerInfo(csv.c_str());

    int result = mService->setProducerInfo(sessionId,producerInfo);

    response.addLine("result",result);
    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Add generation info. */

void ServerInterface::addGenerationInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("generationInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationInfo");
      return;
    }

    T::GenerationInfo generationInfo(csv.c_str());

    int result = mService->addGenerationInfo(sessionId,generationInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("generationInfoHeader",generationInfo.getCsvHeader());
      response.addLine("generationInfo",generationInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete generation info by id. */

void ServerInterface::deleteGenerationInfoById(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    int result = mService->deleteGenerationInfoById(sessionId,generationId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete generation info by name. */

void ServerInterface::deleteGenerationInfoByName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string generationName;
    if (!request.getLineByKey("generationName",generationName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationName");
      return;
    }


    int result = mService->deleteGenerationInfoByName(sessionId,generationName);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete generation info list by id list. */

void ServerInterface::deleteGenerationInfoListByIdList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    string_vec csvLines;
    if (request.getLinesByKey("generationId",csvLines) == 0)
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    std::set<T::GenerationId> generationIdList;

    for (auto& csvLine : csvLines)
    {
      generationIdList.insert(toInt64(csvLine.c_str()));
    }

    int result = mService->deleteGenerationInfoListByIdList(sessionId,generationIdList);
    response.addLine("result",result);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete generation info list by producer id. */

void ServerInterface::deleteGenerationInfoListByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    int result = mService->deleteGenerationInfoListByProducerId(sessionId,producerId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete generation info list by producer name. */

void ServerInterface::deleteGenerationInfoListByProducerName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string producerName;
    if (!request.getLineByKey("producerName",producerName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerName");
      return;
    }

    int result = mService->deleteGenerationInfoListByProducerName(sessionId,producerName);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete generation info list by source id. */

void ServerInterface::deleteGenerationInfoListBySourceId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::SourceId sourceId = 0;
    if (!request.getLineByKey("sourceId",sourceId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sourceId");
      return;
    }

    int result = mService->deleteGenerationInfoListBySourceId(sessionId,sourceId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get generation id geometry id and forecast time list. */

void ServerInterface::getGenerationIdGeometryIdAndForecastTimeList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::set<std::string> list;

    int result = mService->getGenerationIdGeometryIdAndForecastTimeList(sessionId,list);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (const auto& it : list)
      {
        response.addLine("line",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Get generation info by id. */

void ServerInterface::getGenerationInfoById(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GenerationInfo generationInfo;

    int result = mService->getGenerationInfoById(sessionId,generationId,generationInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("generationInfoHeader",generationInfo.getCsvHeader());
      response.addLine("generationInfo",generationInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get generation info by name. */

void ServerInterface::getGenerationInfoByName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string generationName;
    if (!request.getLineByKey("generationName",generationName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationName");
      return;
    }

    T::GenerationInfo generationInfo;

    int result = mService->getGenerationInfoByName(sessionId,generationName,generationInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("generationInfoHeader",generationInfo.getCsvHeader());
      response.addLine("generationInfo",generationInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get generation info list. */

void ServerInterface::getGenerationInfoList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationInfoList generationInfoList;

    int result = mService->getGenerationInfoList(sessionId,generationInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = generationInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::GenerationInfo *info = generationInfoList.getGenerationInfoByIndex(t);
        if (t == 0)
          response.addLine("generationInfoHeader",info->getCsvHeader());
        response.addLine("generationInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get generation info list by geometry id. */

void ServerInterface::getGenerationInfoListByGeometryId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    T::GenerationInfoList generationInfoList;

    int result = mService->getGenerationInfoListByGeometryId(sessionId,geometryId,generationInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = generationInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::GenerationInfo *info = generationInfoList.getGenerationInfoByIndex(t);
        if (t == 0)
          response.addLine("generationInfoHeader",info->getCsvHeader());
        response.addLine("generationInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get generation info list by producer id. */

void ServerInterface::getGenerationInfoListByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    T::GenerationInfoList generationInfoList;

    int result = mService->getGenerationInfoListByProducerId(sessionId,producerId,generationInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = generationInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::GenerationInfo *info = generationInfoList.getGenerationInfoByIndex(t);
        if (t == 0)
          response.addLine("generationInfoHeader",info->getCsvHeader());
        response.addLine("generationInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get generation info list by producer name. */

void ServerInterface::getGenerationInfoListByProducerName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string producerName;
    if (!request.getLineByKey("producerName",producerName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerName");
      return;
    }

    T::GenerationInfoList generationInfoList;

    int result = mService->getGenerationInfoListByProducerName(sessionId,producerName,generationInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = generationInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::GenerationInfo *info = generationInfoList.getGenerationInfoByIndex(t);
        if (t == 0)
          response.addLine("generationInfoHeader",info->getCsvHeader());
        response.addLine("generationInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get generation info list by source id. */

void ServerInterface::getGenerationInfoListBySourceId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::SourceId sourceId = 0;
    if (!request.getLineByKey("sourceId",sourceId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sourceId");
      return;
    }

    T::GenerationInfoList generationInfoList;

    int result = mService->getGenerationInfoListBySourceId(sessionId,sourceId,generationInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = generationInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::GenerationInfo *info = generationInfoList.getGenerationInfoByIndex(t);
        if (t == 0)
          response.addLine("generationInfoHeader",info->getCsvHeader());
        response.addLine("generationInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get last generation info by producer id and status. */

void ServerInterface::getLastGenerationInfoByProducerIdAndStatus(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    uint generationStatus = 0;
    if (!request.getLineByKey("generationStatus",generationStatus))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationStatus");
      return;
    }

    T::GenerationInfo generationInfo;

    int result = mService->getLastGenerationInfoByProducerIdAndStatus(sessionId,producerId,generationStatus,generationInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("generationInfoHeader",generationInfo.getCsvHeader());
      response.addLine("generationInfo",generationInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Get last generation info by producer name and status. */

void ServerInterface::getLastGenerationInfoByProducerNameAndStatus(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string producerName;
    if (!request.getLineByKey("producerName",producerName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    uint generationStatus = 0;
    if (!request.getLineByKey("generationStatus",generationStatus))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationStatus");
      return;
    }

    T::GenerationInfo generationInfo;

    int result = mService->getLastGenerationInfoByProducerNameAndStatus(sessionId,producerName,generationStatus,generationInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("generationInfoHeader",generationInfo.getCsvHeader());
      response.addLine("generationInfo",generationInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Get generation info count. */

void ServerInterface::getGenerationInfoCount(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    uint count = 0;

    int result = mService->getGenerationInfoCount(sessionId,count);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("count",count);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Set generation info. */

void ServerInterface::setGenerationInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("generationInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationInfo");
      return;
    }

    T::GenerationInfo generationInfo(csv.c_str());

    int result = mService->setGenerationInfo(sessionId,generationInfo);

    response.addLine("result",result);
    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Set generation info status by id. */

void ServerInterface::setGenerationInfoStatusById(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    uint status = 0;
    if (!request.getLineByKey("status",status))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: status");
      return;
    }

    int result = mService->setGenerationInfoStatusById(sessionId,generationId,status);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Set generation info status by name. */

void ServerInterface::setGenerationInfoStatusByName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string generationName;
    if (!request.getLineByKey("generationName",generationName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationName");
      return;
    }

    uint status = 0;
    if (!request.getLineByKey("status",status))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: status");
      return;
    }

    int result = mService->setGenerationInfoStatusByName(sessionId,generationName,status);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Add geometry info. */

void ServerInterface::addGeometryInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("geometryInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryInfo");
      return;
    }

    T::GeometryInfo geometryInfo(csv.c_str());

    int result = mService->addGeometryInfo(sessionId,geometryInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("geometryInfoHeader",geometryInfo.getCsvHeader());
      response.addLine("geometryInfo",geometryInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Delete geometry info by id. */

void ServerInterface::deleteGeometryInfoById(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    T::ParamLevelId levelId = 0;
    if (!request.getLineByKey("levelId",levelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: levelId");
      return;
    }

    int result = mService->deleteGeometryInfoById(sessionId,generationId,geometryId,levelId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Delete geometry info list by generation id. */

void ServerInterface::deleteGeometryInfoListByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    int result = mService->deleteGeometryInfoListByGenerationId(sessionId,generationId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete geometry info list by producer id. */

void ServerInterface::deleteGeometryInfoListByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    int result = mService->deleteGeometryInfoListByProducerId(sessionId,producerId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Delete geometry info list by source id. */

void ServerInterface::deleteGeometryInfoListBySourceId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::SourceId sourceId = 0;
    if (!request.getLineByKey("sourceId",sourceId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    int result = mService->deleteGeometryInfoListBySourceId(sessionId,sourceId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Content Server: Get geometry info by id. */

void ServerInterface::getGeometryInfoById(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    T::ParamLevelId levelId = 0;
    if (!request.getLineByKey("levelId",levelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: levelId");
      return;
    }

    T::GeometryInfo geometryInfo;

    int result = mService->getGeometryInfoById(sessionId,generationId,geometryId,levelId,geometryInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("geometryInfoHeader",geometryInfo.getCsvHeader());
      response.addLine("geometryInfo",geometryInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Get geometry info list. */

void ServerInterface::getGeometryInfoList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GeometryInfoList geometryInfoList;

    int result = mService->getGeometryInfoList(sessionId,geometryInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = geometryInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::GeometryInfo *info = geometryInfoList.getGeometryInfoByIndex(t);
        if (t == 0)
          response.addLine("geometryInfoHeader",info->getCsvHeader());
        response.addLine("geometryInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get geometry info list by generation id. */

void ServerInterface::getGeometryInfoListByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GeometryInfoList geometryInfoList;

    int result = mService->getGeometryInfoListByGenerationId(sessionId,generationId,geometryInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = geometryInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::GeometryInfo *info = geometryInfoList.getGeometryInfoByIndex(t);
        if (t == 0)
          response.addLine("geometryInfoHeader",info->getCsvHeader());
        response.addLine("geometryInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Get geometry info list by producer id. */

void ServerInterface::getGeometryInfoListByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    T::GeometryInfoList geometryInfoList;

    int result = mService->getGeometryInfoListByProducerId(sessionId,producerId,geometryInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = geometryInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::GeometryInfo *info = geometryInfoList.getGeometryInfoByIndex(t);
        if (t == 0)
          response.addLine("geometryInfoHeader",info->getCsvHeader());
        response.addLine("geometryInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Get geometry info list by source id. */

void ServerInterface::getGeometryInfoListBySourceId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::SourceId sourceId = 0;
    if (!request.getLineByKey("sourceId",sourceId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GeometryInfoList geometryInfoList;

    int result = mService->getGeometryInfoListBySourceId(sessionId,sourceId,geometryInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = geometryInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::GeometryInfo *info = geometryInfoList.getGeometryInfoByIndex(t);
        if (t == 0)
          response.addLine("geometryInfoHeader",info->getCsvHeader());
        response.addLine("geometryInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Get geometry info count. */

void ServerInterface::getGeometryInfoCount(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    uint count = 0;

    int result = mService->getGeometryInfoCount(sessionId,count);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("count",count);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Set geometry info. */

void ServerInterface::setGeometryInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("geometryInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryInfo");
      return;
    }

    T::GeometryInfo geometryInfo(csv.c_str());

    int result = mService->setGeometryInfo(sessionId,geometryInfo);

    response.addLine("result",result);
    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Set geometry info status by id. */

void ServerInterface::setGeometryInfoStatusById(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    T::ParamLevelId levelId = 0;
    if (!request.getLineByKey("levelId",levelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: levelId");
      return;
    }


    uint status = 0;
    if (!request.getLineByKey("status",status))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: status");
      return;
    }

    int result = mService->setGeometryInfoStatusById(sessionId,generationId,geometryId,levelId,status);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Add file info. */

void ServerInterface::addFileInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("fileInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileInfo");
      return;
    }

    T::FileInfo fileInfo(csv.c_str());

    int result = mService->addFileInfo(sessionId,fileInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("fileInfoHeader",fileInfo.getCsvHeader());
      response.addLine("fileInfo",fileInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Add file info with content list. */

void ServerInterface::addFileInfoWithContentList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("fileInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileInfo");
      return;
    }

    T::FileInfo fileInfo(csv.c_str());

    string_vec csvLines;
    request.getLinesByKey("contentInfo",csvLines);

    T::ContentInfoList contentInfoList;
    uint len = csvLines.size();
    for (uint t=0; t<len; t++)
    {
      auto *info = new T::ContentInfo(csvLines[t].c_str());
      contentInfoList.addContentInfo(info);
    }

    int result = mService->addFileInfoWithContentList(sessionId,fileInfo,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("fileInfoHeader",fileInfo.getCsvHeader());
      response.addLine("fileInfo",fileInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Add file info list with content. */

void ServerInterface::addFileInfoListWithContent(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    uint requestFlags = 0;
    if (!request.getLineByKey("requestFlags",requestFlags))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: requestFlags");
      return;
    }

    uint length = 0;
    if (!request.getLineByKey("length",length))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: length");
      return;
    }

    std::string msg;
    std::string tmp;

    std::vector<T::FileAndContent> fileAndContentList;

    for (uint f=0; f<length; f++)
    {
      T::FileAndContent fc;

      tmp = fmt::format("fileInfo.{:d}",f);
      std::string csv;
      if (!request.getLineByKey(tmp.c_str(),csv))
      {
        response.addLine("result",Result::MISSING_PARAMETER);
        msg = fmt::format("Missing parameter: {}",tmp);
        response.addLine("resultString",msg);
        return;
      }

      fc.mFileInfo.setCsv(csv.c_str());

      tmp = fmt::format("contentInfo.{:d}",f);

      string_vec csvLines;
      request.getLinesByKey(tmp.c_str(),csvLines);

      uint len = csvLines.size();
      for (uint t=0; t<len; t++)
      {
        auto *info = new T::ContentInfo(csvLines[t].c_str());
        fc.mContentInfoList.addContentInfo(info);
      }

      fileAndContentList.emplace_back(fc);
    }

    int result = mService->addFileInfoListWithContent(sessionId,requestFlags,fileAndContentList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("length",length);
      for (uint f=0; f<length; f++)
      {
        tmp = fmt::format("fileInfo.{:d}",f);
        response.addLine(tmp.c_str(),fileAndContentList[f].mFileInfo.getCsv());

        tmp = fmt::format("contentInfo.{:d}",f);

        uint len = fileAndContentList[f].mContentInfoList.getLength();
        for (uint t=0; t<len; t++)
        {
          T::ContentInfo *info = fileAndContentList[f].mContentInfoList.getContentInfoByIndex(t);
          response.addLine(tmp.c_str(),info->getCsv());
        }
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Content Server: Delete file info by id. */

void ServerInterface::deleteFileInfoById(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::FileId fileId = 0;
    if (!request.getLineByKey("fileId",fileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileId");
      return;
    }

    int result = mService->deleteFileInfoById(sessionId,fileId);

    response.addLine("result",result);
    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete file info by name. */

void ServerInterface::deleteFileInfoByName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string filename;
    if (!request.getLineByKey("filename",filename))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileId");
      return;
    }

    int result = mService->deleteFileInfoByName(sessionId,filename);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete file info list by forecast time list. */

void ServerInterface::deleteFileInfoListByForecastTimeList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::vector<std::string> csvLines;
    request.getLinesByKey("forecastTime",csvLines);


    std::vector<T::ForecastTime> forecastTimeList;
    uint len = csvLines.size();
    for (uint t=0; t<len; t++)
    {
      T::ForecastTime ft(csvLines[t].c_str());
      forecastTimeList.emplace_back(ft);
    }

    int result = mService->deleteFileInfoListByForecastTimeList(sessionId,forecastTimeList);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Delete file info list by producer id. */

void ServerInterface::deleteFileInfoListByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    int result = mService->deleteFileInfoListByProducerId(sessionId,producerId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete file info list by producer name. */

void ServerInterface::deleteFileInfoListByProducerName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string producerName;
    if (!request.getLineByKey("producerName",producerName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerName");
      return;
    }

    int result = mService->deleteFileInfoListByProducerName(sessionId,producerName);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete file info list by generation id. */

void ServerInterface::deleteFileInfoListByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    int result = mService->deleteFileInfoListByGenerationId(sessionId,generationId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete file info list by generation id and forecast time. */

void ServerInterface::deleteFileInfoListByGenerationIdAndForecastTime(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    short forecastType = 0;
    if (!request.getLineByKey("forecastType",forecastType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastType");
      return;
    }

    short forecastNumber = 0;
    if (!request.getLineByKey("forecastNumber",forecastNumber))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastNumber");
      return;
    }

    std::string forecastTime;
    if (!request.getLineByKey("forecastTime",forecastTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastTime");
      return;
    }


    int result = mService->deleteFileInfoListByGenerationIdAndForecastTime(sessionId,generationId,geometryId,forecastType,forecastNumber,forecastTime);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Delete file info list by generation name. */

void ServerInterface::deleteFileInfoListByGenerationName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string generationName;
    if (!request.getLineByKey("generationName",generationName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationName");
      return;
    }

    int result = mService->deleteFileInfoListByGenerationName(sessionId,generationName);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete file info list by source id. */

void ServerInterface::deleteFileInfoListBySourceId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::SourceId sourceId = 0;
    if (!request.getLineByKey("sourceId",sourceId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sourceId");
      return;
    }

    int result = mService->deleteFileInfoListBySourceId(sessionId,sourceId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info by id. */

void ServerInterface::getFileInfoById(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::FileId fileId = 0;
    if (!request.getLineByKey("fileId",fileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileId");
      return;
    }

    T::FileInfo fileInfo;

    int result = mService->getFileInfoById(sessionId,fileId,fileInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("fileInfoHeader",fileInfo.getCsvHeader());
      response.addLine("fileInfo",fileInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info by name. */

void ServerInterface::getFileInfoByName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string filename;
    if (!request.getLineByKey("filename",filename))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: filename");
      return;
    }

    T::FileInfo fileInfo;

    int result = mService->getFileInfoByName(sessionId,filename,fileInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("fileInfoHeader",fileInfo.getCsvHeader());
      response.addLine("fileInfo",fileInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info list. */

void ServerInterface::getFileInfoList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxRecords");
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::FileInfoList fileInfoList;

    int result = mService->getFileInfoList(sessionId,startFileId,maxRecords,fileInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = fileInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::FileInfo *info = fileInfoList.getFileInfoByIndex(t);
        if (t == 0)
          response.addLine("fileInfoHeader",info->getCsvHeader());
        response.addLine("fileInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info list by file id list. */

void ServerInterface::getFileInfoListByFileIdList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    string_vec csvLines;
    if (request.getLinesByKey("fileId",csvLines) == 0)
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileId");
      return;
    }

    std::vector<T::FileId> fileIdList;
    for (auto& csvLine : csvLines)
    {
      fileIdList.emplace_back(toInt64(csvLine.c_str()));
    }

    T::FileInfoList fileInfoList;

    int result = mService->getFileInfoListByFileIdList(sessionId,fileIdList,fileInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = fileInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::FileInfo *info = fileInfoList.getFileInfoByIndex(t);
        if (t == 0)
          response.addLine("fileInfoHeader",info->getCsvHeader());
        response.addLine("fileInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info list by producer id. */

void ServerInterface::getFileInfoListByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxRecords");
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::FileInfoList fileInfoList;

    int result = mService->getFileInfoListByProducerId(sessionId,producerId,startFileId,maxRecords,fileInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = fileInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::FileInfo *info = fileInfoList.getFileInfoByIndex(t);
        if (t == 0)
          response.addLine("fileInfoHeader",info->getCsvHeader());
        response.addLine("fileInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info list by producer name. */

void ServerInterface::getFileInfoListByProducerName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string producerName;
    if (!request.getLineByKey("producerName",producerName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerName");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxRecords");
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::FileInfoList fileInfoList;

    int result = mService->getFileInfoListByProducerName(sessionId,producerName,startFileId,maxRecords,fileInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = fileInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::FileInfo *info = fileInfoList.getFileInfoByIndex(t);
        if (t == 0)
          response.addLine("fileInfoHeader",info->getCsvHeader());
        response.addLine("fileInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info list by generation id. */

void ServerInterface::getFileInfoListByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxRecords");
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::FileInfoList fileInfoList;

    int result = mService->getFileInfoListByGenerationId(sessionId,generationId,startFileId,maxRecords,fileInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = fileInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::FileInfo *info = fileInfoList.getFileInfoByIndex(t);
        if (t == 0)
          response.addLine("fileInfoHeader",info->getCsvHeader());
        response.addLine("fileInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info list by generation name. */

void ServerInterface::getFileInfoListByGenerationName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string generationName;
    if (!request.getLineByKey("generationName",generationName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationName");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxRecords");
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::FileInfoList fileInfoList;

    int result = mService->getFileInfoListByGenerationName(sessionId,generationName,startFileId,maxRecords,fileInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = fileInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::FileInfo *info = fileInfoList.getFileInfoByIndex(t);
        if (t == 0)
          response.addLine("fileInfoHeader",info->getCsvHeader());
        response.addLine("fileInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info list by source id. */

void ServerInterface::getFileInfoListBySourceId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::SourceId sourceId = 0;
    if (!request.getLineByKey("sourceId",sourceId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sourceId");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxRecords");
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::FileInfoList fileInfoList;

    int result = mService->getFileInfoListBySourceId(sessionId,sourceId,startFileId,maxRecords,fileInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = fileInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::FileInfo *info = fileInfoList.getFileInfoByIndex(t);
        if (t == 0)
          response.addLine("fileInfoHeader",info->getCsvHeader());
        response.addLine("fileInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete file info list by file id list. */

void ServerInterface::deleteFileInfoListByFileIdList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    string_vec csvLines;
    if (request.getLinesByKey("fileId",csvLines) == 0)
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileId");
      return;
    }

    std::set<T::FileId> fileIdList;

    for (auto& csvLine : csvLines)
    {
      fileIdList.insert(toInt64(csvLine.c_str()));
    }

    int result = mService->deleteFileInfoListByFileIdList(sessionId,fileIdList);
    response.addLine("result",result);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info count. */

void ServerInterface::getFileInfoCount(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    uint count = 0;

    int result = mService->getFileInfoCount(sessionId,count);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("count",count);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info count by producer id. */

void ServerInterface::getFileInfoCountByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    uint count = 0;

    int result = mService->getFileInfoCountByProducerId(sessionId,producerId,count);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("count",count);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info count by generation id. */

void ServerInterface::getFileInfoCountByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    uint count = 0;

    int result = mService->getFileInfoCountByGenerationId(sessionId,generationId,count);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("count",count);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get file info count by source id. */

void ServerInterface::getFileInfoCountBySourceId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::SourceId sourceId = 0;
    if (!request.getLineByKey("sourceId",sourceId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sourceId");
      return;
    }

    uint count = 0;

    int result = mService->getFileInfoCountBySourceId(sessionId,sourceId,count);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("count",count);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Set file info. */

void ServerInterface::setFileInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("fileInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileInfo");
      return;
    }

    T::FileInfo fileInfo(csv.c_str());

    int result = mService->setFileInfo(sessionId,fileInfo);
    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Add event info. */

void ServerInterface::addEventInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("eventInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: eventInfo");
      return;
    }

    T::EventInfo eventInfo(csv.c_str());

    int result = mService->addEventInfo(sessionId,eventInfo);

    response.addLine("result",result);
    if (result == Result::OK)
      response.addLine("eventInfo",eventInfo.getCsv());
    else
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get last event info. */

void ServerInterface::getLastEventInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    uint requestingServerId = 0;
    if (!request.getLineByKey("requestingServerId",requestingServerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: requestingServerId");
      return;
    }

    T::EventInfo eventInfo;

    int result = mService->getLastEventInfo(sessionId,requestingServerId,eventInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("eventInfoHeader",eventInfo.getCsvHeader());
      response.addLine("eventInfo",eventInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
      // Without events the start time still tells the clients about a restart
      if (result == Result::DATA_NOT_FOUND)
        response.addLine("serverTime",static_cast<UInt64>(eventInfo.mServerTime));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get event info list. */

void ServerInterface::getEventInfoList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    uint requestingServerId = 0;
    if (!request.getLineByKey("requestingServerId",requestingServerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: requestingServerId");
      return;
    }

    T::EventId startEventId = 0;
    if (!request.getLineByKey("startEventId",startEventId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startEventId");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxRecords");
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::EventInfoList eventInfoList;

    int result = mService->getEventInfoList(sessionId,requestingServerId,startEventId,maxRecords,eventInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      T::EventInfo *info = eventInfoList.getFirstEvent();
      if (info != nullptr)
        response.addLine("eventInfoHeader",info->getCsvHeader());

      while (info != nullptr)
      {
        // The data of a file event has a line per record, which would end the response line.
        // The clients read the records of an event without data from the content server.
        if (info->mEventData.find('\n') != std::string::npos)
        {
          T::EventInfo event(*info);
          event.mEventData.clear();
          response.addLine("eventInfo",event.getCsv());
        }
        else
          response.addLine("eventInfo",info->getCsv());
        info = info->nextItem;
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get event info count. */

void ServerInterface::getEventInfoCount(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    uint count = 0;

    int result = mService->getEventInfoCount(sessionId,count);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("count",count);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Add content info. */

void ServerInterface::addContentInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("contentInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: contentInfo");
      return;
    }

    T::ContentInfo contentInfo(csv.c_str());

    int result = mService->addContentInfo(sessionId,contentInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("contentInfoHeader",contentInfo.getCsvHeader());
      response.addLine("contentInfo",contentInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Add content list. */

void ServerInterface::addContentList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    string_vec csvLines;
    if (request.getLinesByKey("contentInfo",csvLines) == 0)
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: contentInfo");
      return;
    }

    T::ContentInfoList contentInfoList;
    uint len = csvLines.size();
    for (uint t=0; t<len; t++)
    {
      auto *info = new T::ContentInfo(csvLines[t].c_str());
      contentInfoList.addContentInfo(info);
    }

    int result = mService->addContentList(sessionId,contentInfoList);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete content info. */

void ServerInterface::deleteContentInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::FileId fileId = 0;
    if (!request.getLineByKey("fileId",fileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileId");
      return;
    }

    T::MessageIndex messageIndex = 0;
    if (!request.getLineByKey("messageIndex",messageIndex))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: messageIndex");
      return;
    }

    int result = mService->deleteContentInfo(sessionId,fileId,messageIndex);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete content list by file id. */

void ServerInterface::deleteContentListByFileId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::FileId fileId = 0;
    if (!request.getLineByKey("fileId",fileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileId");
      return;
    }

    int result = mService->deleteContentListByFileId(sessionId,fileId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete content list by file name. */

void ServerInterface::deleteContentListByFileName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string filename;
    if (!request.getLineByKey("filename",filename))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: filename");
      return;
    }

    int result = mService->deleteContentListByFileName(sessionId,filename);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete content list by producer id. */

void ServerInterface::deleteContentListByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    int result = mService->deleteContentListByProducerId(sessionId,producerId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete content list by producer name. */

void ServerInterface::deleteContentListByProducerName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string producerName;
    if (!request.getLineByKey("producerName",producerName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerName");
      return;
    }

    int result = mService->deleteContentListByProducerName(sessionId,producerName);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete content list by generation id. */

void ServerInterface::deleteContentListByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    int result = mService->deleteContentListByGenerationId(sessionId,generationId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete content list by generation name. */

void ServerInterface::deleteContentListByGenerationName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string generationName;
    if (!request.getLineByKey("generationName",generationName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationName");
      return;
    }

    int result = mService->deleteContentListByGenerationName(sessionId,generationName);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Delete content list by source id. */

void ServerInterface::deleteContentListBySourceId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::SourceId sourceId = 0;
    if (!request.getLineByKey("sourceId",sourceId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sourceId");
      return;
    }

    int result = mService->deleteContentListBySourceId(sessionId,sourceId);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content info. */

void ServerInterface::getContentInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::FileId fileId = 0;
    if (!request.getLineByKey("fileId",fileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileId");
      return;
    }

    T::MessageIndex messageIndex = 0;
    if (!request.getLineByKey("messageIndex",messageIndex))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: messageIndex");
      return;
    }

    T::ContentInfo contentInfo;

    int result = mService->getContentInfo(sessionId,fileId,messageIndex,contentInfo);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("contentInfoHeader",contentInfo.getCsvHeader());
      response.addLine("contentInfo",contentInfo.getCsv());
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list. */

void ServerInterface::getContentList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    T::MessageIndex startMessageIndex = 0;
    if (!request.getLineByKey("startMessageIndex",startMessageIndex))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startMessageIndex");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxRecords");
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::ContentInfoList contentInfoList;

    int result = mService->getContentList(sessionId,startFileId,startMessageIndex,maxRecords,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by file id list. */

void ServerInterface::getContentListByFileIdList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    string_vec csvLines;
    if (request.getLinesByKey("fileId",csvLines) == 0)
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileId");
      return;
    }

    std::vector<T::FileId> fileIdList;
    for (auto& csvLine : csvLines)
    {
      fileIdList.emplace_back(toInt64(csvLine.c_str()));
    }


    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByFileIdList(sessionId,fileIdList,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by file id. */

void ServerInterface::getContentListByFileId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::FileId fileId = 0;
    if (!request.getLineByKey("fileId",fileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: fileId");
      return;
    }

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByFileId(sessionId,fileId,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Content Server: Get content list by file name. */

void ServerInterface::getContentListByFileName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string filename;
    if (!request.getLineByKey("filename",filename))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: filename");
      return;
    }

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByFileName(sessionId,filename,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by producer id. */

void ServerInterface::getContentListByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    T::MessageIndex startMessageIndex = 0;
    if (!request.getLineByKey("startMessageIndex",startMessageIndex))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startMessageIndex");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByProducerId(sessionId,producerId,startFileId,startMessageIndex,maxRecords,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by producer name. */

void ServerInterface::getContentListByProducerName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string producerName;
    if (!request.getLineByKey("producerName",producerName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerName");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    T::MessageIndex startMessageIndex = 0;
    if (!request.getLineByKey("startMessageIndex",startMessageIndex))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startMessageIndex");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxRecords");
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByProducerName(sessionId,producerName,startFileId,startMessageIndex,maxRecords,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by generation id. */

void ServerInterface::getContentListByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    T::MessageIndex startMessageIndex = 0;
    if (!request.getLineByKey("startMessageIndex",startMessageIndex))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startMessageIndex");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxRecords");
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    uint requestFlags = 0;
    if (!request.getLineByKey("requestFlags",requestFlags))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: requestFlags");
      return;
    }

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByGenerationId(sessionId,generationId,startFileId,startMessageIndex,maxRecords,requestFlags,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by generation name. */

void ServerInterface::getContentListByGenerationName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string generationName;
    if (!request.getLineByKey("generationName",generationName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationName");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    T::MessageIndex startMessageIndex = 0;
    if (!request.getLineByKey("startMessageIndex",startMessageIndex))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startMessageIndex");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxRecords");
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByGenerationName(sessionId,generationName,startFileId,startMessageIndex,maxRecords,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by generation id and time range. */

void ServerInterface::getContentListByGenerationIdAndTimeRange(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    std::string startTime;
    if (!request.getLineByKey("startTime",startTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startTime");
      return;
    }

    std::string endTime;
    if (!request.getLineByKey("endTime",endTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: endTime");
      return;
    }

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByGenerationIdAndTimeRange(sessionId,generationId,startTime,endTime,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by generation name and time range. */

void ServerInterface::getContentListByGenerationNameAndTimeRange(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string generationName;
    if (!request.getLineByKey("generationName",generationName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationName");
      return;
    }

    std::string startTime;
    if (!request.getLineByKey("startTime",startTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startTime");
      return;
    }

    std::string endTime;
    if (!request.getLineByKey("endTime",endTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: endTime");
      return;
    }

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByGenerationNameAndTimeRange(sessionId,generationName,startTime,endTime,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by source id. */

void ServerInterface::getContentListBySourceId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::SourceId sourceId = 0;
    if (!request.getLineByKey("sourceId",sourceId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sourceId");
      return;
    }

    T::FileId startFileId = 0;
    if (!request.getLineByKey("startFileId",startFileId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startFileId");
      return;
    }

    T::MessageIndex startMessageIndex = 0;
    if (!request.getLineByKey("startMessageIndex",startMessageIndex))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startMessageIndex");
      return;
    }

    int maxRecords = 0;
    if (!request.getLineByKey("maxRecords",maxRecords))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      return;
    }
    maxRecords = clampMaxRecords(maxRecords);

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListBySourceId(sessionId,sourceId,startFileId,startMessageIndex,maxRecords,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by parameter. */

void ServerInterface::getContentListByParameter(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    uint parameterKeyType = 0;
    if (!request.getLineByKey("parameterKeyType",parameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKeyType");
      return;
    }

    std::string parameterKey;
    if (!request.getLineByKey("parameterKey",parameterKey))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKey");
      return;
    }

    unsigned char parameterLevelId = 0;
    if (!request.getLineByKey("parameterLevelId",parameterLevelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterLevelId");
      return;
    }

    int minLevel = 0;
    if (!request.getLineByKey("minLevel",minLevel))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: minLevel");
      return;
    }

    int maxLevel = 0;
    if (!request.getLineByKey("maxLevel",maxLevel))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxLevel");
      return;
    }

    T::ForecastType forecastType = 0;
    if (!request.getLineByKey("forecastType",forecastType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastType");
      return;
    }

    T::ForecastNumber forecastNumber = 0;
    if (!request.getLineByKey("forecastNumber",forecastNumber))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastNumber");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    std::string startTime;
    if (!request.getLineByKey("startTime",startTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startTime");
      return;
    }

    std::string endTime;
    if (!request.getLineByKey("endTime",endTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: endTime");
      return;
    }

    uint requestFlags = 0;
    if (!request.getLineByKey("requestFlags",requestFlags))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: requestFlags");
      return;
    }

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByParameter(sessionId,parameterKeyType,
        parameterKey,parameterLevelId,(T::ParamLevel)minLevel,(T::ParamLevel)maxLevel,
        forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by parameter and generation id. */

void ServerInterface::getContentListByParameterAndGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    uint parameterKeyType = 0;
    if (!request.getLineByKey("parameterKeyType",parameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKeyType");
      return;
    }

    std::string parameterKey;
    if (!request.getLineByKey("parameterKey",parameterKey))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKey");
      return;
    }

    unsigned char parameterLevelId = 0;
    if (!request.getLineByKey("parameterLevelId",parameterLevelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterLevelId");
      return;
    }

    int minLevel = 0;
    if (!request.getLineByKey("minLevel",minLevel))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: minLevel");
      return;
    }

    int maxLevel = 0;
    if (!request.getLineByKey("maxLevel",maxLevel))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxLevel");
      return;
    }

    T::ForecastType forecastType = 0;
    if (!request.getLineByKey("forecastType",forecastType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastType");
      return;
    }

    T::ForecastNumber forecastNumber = 0;
    if (!request.getLineByKey("forecastNumber",forecastNumber))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastNumber");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    std::string startTime;
    if (!request.getLineByKey("startTime",startTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startTime");
      return;
    }

    std::string endTime;
    if (!request.getLineByKey("endTime",endTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: endTime");
      return;
    }

    uint requestFlags = 0;
    if (!request.getLineByKey("requestFlags",requestFlags))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: requestFlags");
      return;
    }

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByParameterAndGenerationId(sessionId,generationId,parameterKeyType,
        parameterKey,parameterLevelId,(T::ParamLevel)minLevel,(T::ParamLevel)maxLevel,
        forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by parameter and generation name. */

void ServerInterface::getContentListByParameterAndGenerationName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string generationName;
    if (!request.getLineByKey("generationName",generationName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationName");
      return;
    }

    uint parameterKeyType = 0;
    if (!request.getLineByKey("parameterKeyType",parameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKeyType");
      return;
    }

    std::string parameterKey;
    if (!request.getLineByKey("parameterKey",parameterKey))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKey");
      return;
    }

    unsigned char parameterLevelId = 0;
    if (!request.getLineByKey("parameterLevelId",parameterLevelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterLevelId");
      return;
    }

    int minLevel = 0;
    if (!request.getLineByKey("minLevel",minLevel))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: minLevel");
      return;
    }

    int maxLevel = 0;
    if (!request.getLineByKey("maxLevel",maxLevel))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxLevel");
      return;
    }

    T::ForecastType forecastType = 0;
    if (!request.getLineByKey("forecastType",forecastType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastType");
      return;
    }

    T::ForecastNumber forecastNumber = 0;
    if (!request.getLineByKey("forecastNumber",forecastNumber))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastNumber");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    std::string startTime;
    if (!request.getLineByKey("startTime",startTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startTime");
      return;
    }

    std::string endTime;
    if (!request.getLineByKey("endTime",endTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: endTime");
      return;
    }

    uint requestFlags = 0;
    if (!request.getLineByKey("requestFlags",requestFlags))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: requestFlags");
      return;
    }

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByParameterAndGenerationName(sessionId,generationName,parameterKeyType,
        parameterKey,parameterLevelId,(T::ParamLevel)minLevel,(T::ParamLevel)maxLevel,
        forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by parameter and producer id. */

void ServerInterface::getContentListByParameterAndProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    uint parameterKeyType = 0;
    if (!request.getLineByKey("parameterKeyType",parameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKeyType");
      return;
    }

    std::string parameterKey;
    if (!request.getLineByKey("parameterKey",parameterKey))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKey");
      return;
    }

    unsigned char parameterLevelId = 0;
    if (!request.getLineByKey("parameterLevelId",parameterLevelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterLevelId");
      return;
    }

    int minLevel = 0;
    if (!request.getLineByKey("minLevel",minLevel))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: minLevel");
      return;
    }

    int maxLevel = 0;
    if (!request.getLineByKey("maxLevel",maxLevel))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxLevel");
      return;
    }

    T::ForecastType forecastType = 0;
    if (!request.getLineByKey("forecastType",forecastType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastType");
      return;
    }

    T::ForecastNumber forecastNumber = 0;
    if (!request.getLineByKey("forecastNumber",forecastNumber))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastNumber");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    std::string startTime;
    if (!request.getLineByKey("startTime",startTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startTime");
      return;
    }

    std::string endTime;
    if (!request.getLineByKey("endTime",endTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: endTime");
      return;
    }

    uint requestFlags = 0;
    if (!request.getLineByKey("requestFlags",requestFlags))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: requestFlags");
      return;
    }

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByParameterAndProducerId(sessionId,producerId,parameterKeyType,
        parameterKey,parameterLevelId,(T::ParamLevel)minLevel,(T::ParamLevel)maxLevel,
        forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Get content list by parameter and producer name. */

void ServerInterface::getContentListByParameterAndProducerName(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string producerName;
    if (!request.getLineByKey("producerName",producerName))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationName");
      return;
    }

    uint parameterKeyType = 0;
    if (!request.getLineByKey("parameterKeyType",parameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKeyType");
      return;
    }

    std::string parameterKey;
    if (!request.getLineByKey("parameterKey",parameterKey))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKey");
      return;
    }

    unsigned char parameterLevelId = 0;
    if (!request.getLineByKey("parameterLevelId",parameterLevelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterLevelId");
      return;
    }

    int minLevel = 0;
    if (!request.getLineByKey("minLevel",minLevel))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: minLevel");
      return;
    }

    int maxLevel = 0;
    if (!request.getLineByKey("maxLevel",maxLevel))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: maxLevel");
      return;
    }

    T::ForecastType forecastType = 0;
    if (!request.getLineByKey("forecastType",forecastType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastType");
      return;
    }

    T::ForecastNumber forecastNumber = 0;
    if (!request.getLineByKey("forecastNumber",forecastNumber))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastNumber");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    std::string startTime;
    if (!request.getLineByKey("startTime",startTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: startTime");
      return;
    }

    std::string endTime;
    if (!request.getLineByKey("endTime",endTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: endTime");
      return;
    }

    uint requestFlags = 0;
    if (!request.getLineByKey("requestFlags",requestFlags))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: requestFlags");
      return;
    }

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByParameterAndProducerName(sessionId,producerName,parameterKeyType,
        parameterKey,parameterLevelId,(T::ParamLevel)minLevel,(T::ParamLevel)maxLevel,
        forecastType,forecastNumber,geometryId,startTime,endTime,requestFlags,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content list by parameter generation id and forecast time. */

void ServerInterface::getContentListByParameterGenerationIdAndForecastTime(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    uint parameterKeyType = 0;
    if (!request.getLineByKey("parameterKeyType",parameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKeyType");
      return;
    }

    std::string parameterKey;
    if (!request.getLineByKey("parameterKey",parameterKey))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKey");
      return;
    }

    unsigned char parameterLevelId = 0;
    if (!request.getLineByKey("parameterLevelId",parameterLevelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterLevelId");
      return;
    }

    int level = 0;
    if (!request.getLineByKey("level",level))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: level");
      return;
    }

    T::ForecastType forecastType = 0;
    if (!request.getLineByKey("forecastType",forecastType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastType");
      return;
    }

    T::ForecastNumber forecastNumber = 0;
    if (!request.getLineByKey("forecastNumber",forecastNumber))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastNumber");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    std::string forecastTime;
    if (!request.getLineByKey("forecastTime",forecastTime))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: forecastTime");
      return;
    }

    T::ContentInfoList contentInfoList;

    int result = mService->getContentListByParameterGenerationIdAndForecastTime(sessionId,generationId,parameterKeyType,
        parameterKey,parameterLevelId,(T::ParamLevel)level,
        forecastType,forecastNumber,geometryId,forecastTime,contentInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content geometry id list by generation id. */

void ServerInterface::getContentGeometryIdListByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    std::set<T::GeometryId> geometryIdList;

    int result = mService->getContentGeometryIdListByGenerationId(sessionId,generationId,geometryIdList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (int it : geometryIdList)
      {
        response.addLine("geometryId",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content param list by generation id. */

void ServerInterface::getContentParamListByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::ContentInfoList contentParamList;

    int result = mService->getContentParamListByGenerationId(sessionId,generationId,contentParamList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = contentParamList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *info = contentParamList.getContentInfoByIndex(t);
        if (t == 0)
          response.addLine("contentInfoHeader",info->getCsvHeader());
        response.addLine("contentInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content param key list by generation id. */

void ServerInterface::getContentParamKeyListByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    unsigned char parameterKeyType = 0;
    if (!request.getLineByKey("parameterKeyType",parameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKeyType");
      return;
    }

    std::set<std::string> paramKeyList;

    int result = mService->getContentParamKeyListByGenerationId(sessionId,generationId,parameterKeyType,paramKeyList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (const auto& it : paramKeyList)
      {
        response.addLine("paramKey",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content param key list by generation and geometry id. */

void ServerInterface::getContentParamKeyListByGenerationAndGeometryId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    uint geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    unsigned char parameterKeyType = 0;
    if (!request.getLineByKey("parameterKeyType",parameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKeyType");
      return;
    }

    std::set<std::string> paramKeyList;

    int result = mService->getContentParamKeyListByGenerationAndGeometryId(sessionId,generationId,geometryId,parameterKeyType,paramKeyList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (const auto& it : paramKeyList)
      {
        response.addLine("paramKey",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content param key list by generation geometry and level id. */

void ServerInterface::getContentParamKeyListByGenerationGeometryAndLevelId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    T::ParamLevelId levelId = 0;
    if (!request.getLineByKey("levelId",levelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: levelId");
      return;
    }

    unsigned char parameterKeyType = 0;
    if (!request.getLineByKey("parameterKeyType",parameterKeyType))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKeyType");
      return;
    }

    std::set<std::string> paramKeyList;

    int result = mService->getContentParamKeyListByGenerationGeometryAndLevelId(sessionId,generationId,geometryId,levelId,parameterKeyType,paramKeyList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (const auto& it : paramKeyList)
      {
        response.addLine("paramKey",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content time list by generation id. */

void ServerInterface::getContentTimeListByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }


    std::set<std::string> contentTimeList;

    int result = mService->getContentTimeListByGenerationId(sessionId,generationId,contentTimeList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (const auto& it : contentTimeList)
      {
        response.addLine("contentTime",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content time range by producer and generation id. */

void ServerInterface::getContentTimeRangeByProducerAndGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }


    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    time_t startTime = 0;
    time_t endTime = 0;

    int result = mService->getContentTimeRangeByProducerAndGenerationId(sessionId,producerId,generationId,startTime,endTime);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("startTime",startTime);
      response.addLine("endTime",endTime);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content time range by generation id. */

void ServerInterface::getContentTimeRangeByGenerationId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }


    time_t startTime = 0;
    time_t endTime = 0;

    int result = mService->getContentTimeRangeByGenerationId(sessionId,generationId,startTime,endTime);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("startTime",startTime);
      response.addLine("endTime",endTime);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content time list by generation and geometry id. */

void ServerInterface::getContentTimeListByGenerationAndGeometryId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    std::set<std::string> contentTimeList;

    int result = mService->getContentTimeListByGenerationAndGeometryId(sessionId,generationId,geometryId,contentTimeList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (const auto& it : contentTimeList)
      {
        response.addLine("contentTime",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content time list by generation geometry and level id. */

void ServerInterface::getContentTimeListByGenerationGeometryAndLevelId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    T::ParamLevelId levelId = 0;
    if (!request.getLineByKey("levelId",levelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: levelId");
      return;
    }

    std::set<std::string> contentTimeList;

    int result = mService->getContentTimeListByGenerationGeometryAndLevelId(sessionId,generationId,geometryId,levelId,contentTimeList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (const auto& it : contentTimeList)
      {
        response.addLine("contentTime",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content level list by generation geometry and level id. */

void ServerInterface::getContentLevelListByGenerationGeometryAndLevelId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    T::ParamLevelId levelId = 0;
    if (!request.getLineByKey("levelId",levelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: levelId");
      return;
    }

    std::set<T::ParamLevel> contentLevelList;

    int result = mService->getContentLevelListByGenerationGeometryAndLevelId(sessionId,generationId,geometryId,levelId,contentLevelList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (int it : contentLevelList)
      {
        response.addLine("level",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content level list by parameter generation geometry and level id. */

void ServerInterface::getContentLevelListByParameterGenerationGeometryAndLevelId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::GenerationId generationId = 0;
    if (!request.getLineByKey("generationId",generationId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: generationId");
      return;
    }

    T::GeometryId geometryId = 0;
    if (!request.getLineByKey("geometryId",geometryId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: geometryId");
      return;
    }

    std::string parameterKey;
    if (!request.getLineByKey("parameterKey",parameterKey))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: parameterKey");
      return;
    }

    T::ParamLevelId levelId = 0;
    if (!request.getLineByKey("levelId",levelId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: levelId");
      return;
    }

    std::set<T::ParamLevel> contentLevelList;

    int result = mService->getContentLevelListByParameterGenerationGeometryAndLevelId(sessionId,generationId,geometryId,parameterKey,levelId,contentLevelList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (int it : contentLevelList)
      {
        response.addLine("level",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content time list by producer id. */

void ServerInterface::getContentTimeListByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }


    std::set<std::string> contentTimeList;

    int result = mService->getContentTimeListByProducerId(sessionId,producerId,contentTimeList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      for (const auto& it : contentTimeList)
      {
        response.addLine("contentTime",it);
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get content count. */

void ServerInterface::getContentCount(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    uint count = 0;

    int result = mService->getContentCount(sessionId,count);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("count",count);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Set content info. */

void ServerInterface::setContentInfo(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    std::string csv;
    if (!request.getLineByKey("contentInfo",csv))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: contentInfo");
      return;
    }

    T::ContentInfo contentInfo(csv.c_str());

    int result = mService->setContentInfo(sessionId,contentInfo);

    response.addLine("result",result);

    if (result != Result::OK)
      response.addLine("resultString",getResultString(result));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get hash by producer id. */

void ServerInterface::getHashByProducerId(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::ProducerId producerId = 0;
    if (!request.getLineByKey("producerId",producerId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: producerId");
      return;
    }

    UInt64  hash = 0;

    int result = mService->getHashByProducerId(sessionId,producerId,hash);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      response.addLine("hash",hash);
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get level info list. */

void ServerInterface::getLevelInfoList(T::RequestMessage& request,T::ResponseMessage& response)
{
  FUNCTION_TRACE
  try
  {
    T::SessionId sessionId = 0;
    if (!request.getLineByKey("sessionId",sessionId))
    {
      response.addLine("result",Result::MISSING_PARAMETER);
      response.addLine("resultString","Missing parameter: sessionId");
      return;
    }

    T::LevelInfoList levelInfoList;

    int result = mService->getLevelInfoList(sessionId,levelInfoList);

    response.addLine("result",result);
    if (result == Result::OK)
    {
      uint len = levelInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::LevelInfo *info = levelInfoList.getLevelInfoByIndex(t);
        if (t == 0)
          response.addLine("levelInfoHeader",info->getCsvHeader());
        response.addLine("levelInfo",info->getCsv());
      }
    }
    else
    {
      response.addLine("resultString",getResultString(result));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




}
}
}
