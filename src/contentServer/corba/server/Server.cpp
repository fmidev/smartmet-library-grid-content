#include "Server.h"
#include <grid-files/common/GeneralFunctions.h>
#include <macgyver/ThreadName.h>
#include <macgyver/Exception.h>
#include <cstdlib>
#include <cstdio>
#include "ServerInterface.h"
#include <fmt/format.h>
#include <string>

namespace SmartMet
{
namespace ContentServer
{
class ServiceInterface;
}
}


namespace SmartMet
{
namespace ContentServer
{
namespace Corba
{


namespace
{
void* Server_maintenanceThread(void *arg)
{
  try
  {
    Fmi::set_thread_name("cs-maint");
    auto *server = static_cast<Server*>(arg);
    server->run();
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
}  // namespace





/*! \brief Content Server: Constructor. */

Server::Server(const char *address,const char *port)
{
  try
  {
    mAddress = address;
    mPort = port;
    mServiceInterface = nullptr;
    int orb_argc = 4;
    std::string addr = fmt::format("giop:tcp:{}:{}",address,port);
    char *orb_argv[] = {const_cast<char*>("-ORBendPoint"),addr.data(),const_cast<char*>("-ORBgiopMaxMsgSize"),const_cast<char*>("500000000")};

    try
    {
      mOrb = CORBA::ORB_init(orb_argc,orb_argv);

      CORBA::Object_var obj = mOrb->resolve_initial_references("RootPOA");
      mRootPoa = PortableServer::POA::_narrow(obj);
      mPman = mRootPoa->the_POAManager();
      mPman->activate();


      // Create a new POA with the persistent lifespan policy.
      CORBA::PolicyList pl;
      pl.length(2);
      pl[0] = mRootPoa->create_lifespan_policy(PortableServer::PERSISTENT);
      pl[1] = mRootPoa->create_id_assignment_policy(PortableServer::USER_ID);

      mPoa = mRootPoa->create_POA("my poa", mPman, pl);
    }
    catch(CORBA::SystemException& ex)
    {
      std::string msg = fmt::format("Caught CORBA::System Exception {}",ex._name());
      Fmi::Exception exception(BCP,msg);
      throw exception;
    }
    catch(CORBA::Exception& ex)
    {
      std::string msg = fmt::format("Caught CORBA::Exception {}",ex._name());
      Fmi::Exception exception(BCP,msg);
      throw exception;
    }
    catch(omniORB::fatalException& fe)
    {
      std::string msg = fmt::format("Caught omniORB:fatalException {} ({}:{:d})",fe.errmsg(),fe.file(),fe.line());
      Fmi::Exception exception(BCP,msg);
      throw exception;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Destructor. */

Server::~Server()
{
  try
  {
    mOrb->destroy();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Content Server: Init. */

void Server::init(ContentServer::ServiceInterface *serviceInterface)
{
  try
  {
    mServiceInterface = serviceInterface;
    mCorbaInterface.init(mServiceInterface);

    try
    {
      PortableServer::ObjectId_var service_oid = PortableServer::string_to_ObjectId("ContentService");
      mPoa->activate_object_with_id(service_oid, &mCorbaInterface);

      CORBA::Object_var service_obj = ((ContentServer::Corba::ServerInterface*)&mCorbaInterface)->_this();
      CORBA::String_var service_ior(mOrb->object_to_string(service_obj));

      mServiceIor = (char*)service_ior;

      // std::cout << (char*)service_ior << "\n";
    }
    catch(CORBA::SystemException& ex)
    {
      std::string msg = fmt::format("Caught CORBA::System Exception {}",ex._name());
      Fmi::Exception exception(BCP,msg);
      throw exception;
    }
    catch(CORBA::Exception& ex)
    {
      std::string msg = fmt::format("Caught CORBA::Exception {}",ex._name());
      Fmi::Exception exception(BCP,msg);
      throw exception;
    }
    catch(omniORB::fatalException& fe)
    {
      std::string msg = fmt::format("Caught omniORB:fatalException {} ({}:{:d})",fe.errmsg(),fe.file(),fe.line());
      Fmi::Exception exception(BCP,msg);
      throw exception;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Shutdown. */

void Server::shutdown()
{
  try
  {
    mOrb->shutdown(false);
    pthread_join(mThread, nullptr);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Start. */

void Server::start()
{
  try
  {
    pthread_create(&mThread,nullptr,Server_maintenanceThread,this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Run. */

void Server::run()
{
  try
  {
    try
    {
      mOrb->run();
    }
    catch(CORBA::SystemException& ex)
    {
      std::string msg = fmt::format("Caught CORBA::System Exception {}",ex._name());
      Fmi::Exception exception(BCP,msg);
      throw exception;
    }
    catch(CORBA::Exception& ex)
    {
      std::string msg = fmt::format("Caught CORBA::Exception {}",ex._name());
      Fmi::Exception exception(BCP,msg);
      throw exception;
    }
    catch(omniORB::fatalException& fe)
    {
      std::string msg = fmt::format("Caught omniORB:fatalException {} ({}:{:d})",fe.errmsg(),fe.file(),fe.line());
      Fmi::Exception exception(BCP,msg);
      throw exception;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Content Server: Get service ior. */

std::string Server::getServiceIor()
{
  try
  {
    return mServiceIor;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Content Server: Get server id. */

uint Server::getServerId()
{
  try
  {
    std::string tmp = fmt::format("{}:{}",mAddress.c_str(),mPort.c_str());
    return stringToId(tmp.c_str(),20);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





}
}
}
