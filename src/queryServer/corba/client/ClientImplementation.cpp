#include "ClientImplementation.h"
#include <macgyver/Exception.h>
#include <omniORB4/CORBA.h>
#include <cstdio>
#include "../convert/Converter.h"
#include "../../../contentServer/corba/convert/Converter.h"
#include "../../../contentServer/definition/ServiceInterface.h"
#include <fmt/format.h>
#include <string>


namespace SmartMet
{
namespace QueryServer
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




/*! \brief Query Server: Constructor. */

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






/*! \brief Query Server: Destructor. */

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





/*! \brief Query Server: Init. */

void ClientImplementation::init(const std::string& serviceIor)
{
  try
  {
    mServiceIor = serviceIor;

    int argc = 2;
    char *argv[] = { const_cast<char*>("-ORBgiopMaxMsgSize"), const_cast<char*>("500000000") };
    CORBA::ORB_var orb = CORBA::ORB_init(argc, argv);

    CORBA::Object_var obj;
    obj = orb->string_to_object(serviceIor.c_str());

    mService = QueryServer::Corba::ServiceInterface::_narrow(obj);

    if (CORBA::is_nil(mService))
    {
      Fmi::Exception exception(BCP, "Can't narrow reference to type QueryServer::Corba::ServiceInterace (or it was nil)!");
      throw exception;
    }

    omniORB::setClientCallTimeout(3600000);

    mInitialized = true;
  }
  CATCH_EXCEPTION
}





/*! \brief Query Server: Protected hook: execute query. */

int ClientImplementation::_executeQuery(T::SessionId sessionId,Query& query)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::Query_var corbaQuery = new C::Query();
    QueryServer::Corba::Converter::convert(query, corbaQuery);

    int result = mService->executeQuery(sessionId, corbaQuery);

    if (result == 0)
      QueryServer::Corba::Converter::convert(corbaQuery, query);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Query Server: Protected hook: get producer list. */

int ClientImplementation::_getProducerList(T::SessionId sessionId,string_vec& producerList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::StringList_var corbaProducerList = new C::StringList();

    int result = mService->getProducerList(sessionId, corbaProducerList);

    if (result == 0)
      QueryServer::Corba::Converter::convert(corbaProducerList,producerList);

    return result;
  }
  CATCH_EXCEPTION
}





/*! \brief Query Server: Protected hook: get values by grid point. */

int ClientImplementation::_getValuesByGridPoint(T::SessionId sessionId,T::ContentInfoList& contentInfoList,T::CoordinateType coordinateType,double x,double y,short interpolationMethod,T::GridPointValueList& valueList)
{
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP, "The client is not initialized!");

    C::GridPointValueList_var corbaValueList = new C::GridPointValueList();
    C::ContentInfoList_var corbaContentInfoList = new C::ContentInfoList();

    ContentServer::Corba::Converter::convert(contentInfoList, corbaContentInfoList);

    int result = mService->getValuesByGridPoint(sessionId,corbaContentInfoList,(::CORBA::Octet)coordinateType,x,y,(::CORBA::Octet)interpolationMethod,corbaValueList);

    if (result == 0)
    {
      QueryServer::Corba::Converter::convert(corbaValueList, valueList);
    }

    return result;
  }
  CATCH_EXCEPTION
}


}
}
}
