#include "PostgresqlImplementation.h"
#include <macgyver/Exception.h>
#include <grid-files/common/ShowFunction.h>
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/identification/GridDef.h>
#include <macgyver/Hash.h>
#include <boost/thread/thread.hpp>
#include <libpq-fe.h>
#include <fmt/format.h>
#include <grid-files/common/AutoThreadLock.h>
#include <algorithm>
#include <cstdio>
#include "../definition/ContentInfoList.h"
#include "../definition/EventInfoList.h"
#include "../definition/FileAndContent.h"
#include "../definition/FileInfo.h"
#include "../definition/FileInfoList.h"
#include "../definition/ForecastTime.h"
#include "../definition/GenerationInfo.h"
#include "../definition/GenerationInfoList.h"
#include "../definition/GeometryInfo.h"
#include "../definition/GeometryInfoList.h"
#include "../definition/LevelInfoList.h"
#include "../definition/ProducerInfo.h"
#include "../definition/ProducerInfoList.h"
#include "../definition/ServiceInterface.h"
#include "../definition/ServiceResults.h"

#define FUNCTION_TRACE FUNCTION_TRACE_OFF



namespace SmartMet
{
namespace ContentServer
{

namespace
{
// SECURITY: every string value inserted into an SQL string literal must go
// through sqlText(), which escapes it for the connection's quoting rules so
// that it cannot terminate the literal (SQL injection, e.g. via
// getProducerInfoByName through grid-admin).

std::string sqlText(PGconn *conn, const std::string &value)
{
  std::string ret(2 * value.size() + 1, '\0');
  int err = 0;
  const auto n = PQescapeStringConn(conn, ret.data(), value.c_str(), value.size(), &err);
  if (err != 0)
    throw Fmi::Exception(BCP, "Invalid string value for an SQL statement");
  ret.resize(n);
  return ret;
}


// The error message of a failed statement. libpq keeps it in the result; the message of the
// connection is used only if there is no result.
std::string errorMessage(PGconn *conn, PGresult *res)
{
  const char *msg = (res != nullptr ? PQresultErrorMessage(res) : nullptr);
  if (msg != nullptr && *msg != '\0')
    return msg;
  return PQerrorMessage(conn);
}


// Run a transaction command (BEGIN, COMMIT); throws if it fails
void transactionCommand(PGconn *conn, const char *command)
{
  PGresult *res = PQexec(conn, command);
  if (PQresultStatus(res) != PGRES_COMMAND_OK)
  {
    Fmi::Exception exception(BCP, errorMessage(conn, res));
    exception.addParameter("sql", command);
    PQclear(res);
    throw exception;
  }
  PQclear(res);
}


// Roll back the transaction (if the connection still exists: a failed connection ends it anyway)
void rollback(PGconn *conn)
{
  if (conn != nullptr)
    PQclear(PQexec(conn, "ROLLBACK TRANSACTION;"));
}
}  // namespace



/*! \brief Constructs the PostgreSQL ContentServer implementation with default state. */

PostgresqlImplementation::PostgresqlImplementation()
{
  FUNCTION_TRACE
  try
  {
    mImplementationType = Implementation::Postgres;
    mStartTime = time(nullptr);
    mShutdownRequested = false;
    mConnection = nullptr;
    mEventTruncateCheckTime = 0;
    mTableCreationAllowed = false;
    mContentChangeTime = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Destroys the implementation and closes the PostgreSQL connection. */

PostgresqlImplementation::~PostgresqlImplementation()
{
  FUNCTION_TRACE
  try
  {
    if (mConnection != nullptr)
    {
      PQfinish(mConnection);
      mConnection = nullptr;
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Initializes the implementation with connection strings and creates tables if allowed. */

void PostgresqlImplementation::init(const char *primaryConnectionString,const char *secondaryConnectionString,bool tableCreationAllowed)
{
  FUNCTION_TRACE
  try
  {
    mPrimaryConnectionString = primaryConnectionString;
    mSecondaryConnectionString = secondaryConnectionString;
    mTableCreationAllowed = tableCreationAllowed;

    openConnection();

    //mConnection = PQconnectdb(primaryConnectionString);
    if (mConnection == nullptr)
    {
      Fmi::Exception exception(BCP,"Cannot connect to the database!");
      throw exception;
    }

    createTables();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Creates the PostgreSQL tables used by the content server if they do not exist. */

void PostgresqlImplementation::createTables()
{
  FUNCTION_TRACE
  try
  {
    if (!mTableCreationAllowed)
      return;

    AutoThreadLock lock(&mThreadLock);

    if (!isConnectionValid())
      return;

    std::string sql;

    sql += "CREATE TABLE IF NOT EXISTS producer (\n";
    sql += "  producerId serial PRIMARY KEY,\n";
    sql += "  name VARCHAR (40) NOT NULL,\n";
    sql += "  title VARCHAR (50) NOT NULL,\n";
    sql += "  description VARCHAR (100) NOT NULL,\n";
    sql += "  flags INTEGER NOT NULL, \n";
    sql += "  storageId INTEGER NOT NULL,\n";
    sql += "  sourceId INTEGER NOT NULL,\n";
    sql += "  status SMALLINT NOT NULL\n";
    sql += ");\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    sql.clear();
    sql += "CREATE TABLE IF NOT EXISTS generation (\n";
    sql += "  generationId serial PRIMARY KEY,\n";
    sql += "  generationType INTEGER NOT NULL,\n";
    sql += "  producerId INTEGER NOT NULL,\n";
    sql += "  name VARCHAR (50) UNIQUE NOT NULL,\n";
    sql += "  description VARCHAR (100) NOT NULL,\n";
    sql += "  analysisTime TIMESTAMP NOT NULL,\n";
    sql += "  flags INTEGER NOT NULL,\n";
    sql += "  storageId INTEGER NOT NULL,\n";
    sql += "  sourceId INTEGER NOT NULL,\n";
    sql += "  modificationTime TIMESTAMP,\n";
    sql += "  deletionTime TIMESTAMP,\n";
    sql += "  status SMALLINT NOT NULL,\n";
    sql += "  FOREIGN KEY (producerId) REFERENCES producer (producerId)\n";
    sql += "  );\n";

    res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    sql.clear();
    sql += "CREATE TABLE IF NOT EXISTS file (\n";
    sql += "  fileId serial PRIMARY KEY,\n";
    sql += "  producerId INTEGER NOT NULL,\n";
    sql += "  generationId BIGINT NOT NULL,\n";
    sql += "  protocol SMALLINT NOT NULL,\n";
    sql += "  serverType SMALLINT NOT NULL,\n";
    sql += "  server VARCHAR (50) NOT NULL,\n";
    sql += "  fileType SMALLINT NOT NULL,\n";
    sql += "  fileName VARCHAR (200) UNIQUE NOT NULL,\n";
    sql += "  flags INTEGER NOT NULL,\n";
    sql += "  storageId INTEGER NOT NULL,\n";
    sql += "  sourceId INTEGER NOT NULL,\n";
    sql += "  modificationTime TIMESTAMP,\n";
    sql += "  deletionTime TIMESTAMP,\n";
    sql += "  fileSize BIGINT NOT NULL,\n";
    sql += "  status SMALLINT NOT NULL,\n";
    sql += "  FOREIGN KEY (producerId) REFERENCES producer (producerId),\n";
    sql += "  FOREIGN KEY (generationId) REFERENCES generation (generationId)\n";
    sql += ");\n";

    res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    sql.clear();
    sql += "CREATE TABLE IF NOT EXISTS generationGeometry (\n";
    sql += "  producerId INTEGER NOT NULL,\n";
    sql += "  generationId BIGINT NOT NULL,\n";
    sql += "  geometryId INTEGER NOT NULL,\n";
    sql += "  levelId SMALLINT NOT NULL,\n";
    sql += "  flags INTEGER NOT NULL,\n";
    sql += "  storageId INTEGER NOT NULL,\n";
    sql += "  sourceId INTEGER NOT NULL,\n";
    sql += "  modificationTime TIMESTAMP,\n";
    sql += "  deletionTime TIMESTAMP,\n";
    sql += "  status SMALLINT NOT NULL,\n";
    sql += "  PRIMARY KEY (generationId,geometryId,levelId),\n";
    sql += "  FOREIGN KEY (producerId) REFERENCES producer (producerId),\n";
    sql += "  FOREIGN KEY (generationId) REFERENCES generation (generationId)\n";
    sql += ");\n";


    res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    sql.clear();
    sql += "CREATE TABLE IF NOT EXISTS content (\n";
    sql += "  fileId BIGINT NOT NULL,\n";
    sql += "  messageIndex INTEGER NOT NULL,\n";
    sql += "  fileType SMALLINT NOT NULL,\n";
    sql += "  filePosition BIGINT NOT NULL,\n";
    sql += "  messageSize INTEGER NOT NULL,\n";
    sql += "  producerId INTEGER NOT NULL,\n";
    sql += "  generationId BIGINT NOT NULL,\n";
    sql += "  geometryId INTEGER NOT NULL,\n";
    sql += "  parameterId INTEGER NOT NULL,\n";
    sql += "  parameterName VARCHAR (50) NOT NULL,\n";
    sql += "  forecastTime TIMESTAMP NOT NULL,\n";
    sql += "  levelId SMALLINT NOT NULL,\n";
    sql += "  level INTEGER NOT NULL,\n";
    sql += "  forecastType SMALLINT,\n";
    sql += "  foracastNumber INTEGER,\n";
    sql += "  flags INTEGER NOT NULL,\n";
    sql += "  storageId INTEGER NOT NULL,\n";
    sql += "  sourceId INTEGER NOT NULL,\n";
    sql += "  modificationTime TIMESTAMP,\n";
    sql += "  deletionTime TIMESTAMP,\n";
    sql += "  aggregationId INTEGER,\n";
    sql += "  aggregationPeriod INTEGER,\n";
    sql += "  processingTypeId INTEGER,\n";
    sql += "  processingTypeValue1 NUMERIC,\n";
    sql += "  processingTypeValue2 NUMERIC,\n";
    sql += "  PRIMARY KEY (fileId, messageIndex),\n";
    sql += "  FOREIGN KEY (fileId) REFERENCES file (fileId),\n";
    sql += "  FOREIGN KEY (producerId) REFERENCES producer (producerId),\n";
    sql += "  FOREIGN KEY (generationId) REFERENCES generation (generationId)\n";
    sql += ");\n";

    res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    sql.clear();
    sql += "CREATE TABLE IF NOT EXISTS event (\n";
    sql += "  eventId serial PRIMARY KEY,\n";
    sql += "  eventTime TIMESTAMP,\n";
    sql += "  eventType SMALLINT NOT NULL,\n";
    sql += "  id1 BIGINT,\n";
    sql += "  id2 BIGINT,\n";
    sql += "  id3 BIGINT,\n";
    sql += "  flags BIGINT,\n";
    sql += "  eventData VARCHAR (300)\n";
    sql += ");\n";

    res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Opens a PostgreSQL connection using the configured connection strings. */

int PostgresqlImplementation::openConnection()
{
  FUNCTION_TRACE
  try
  {
    if (mConnection != nullptr)
    {
      PQfinish(mConnection);
      mConnection = nullptr;
    }

    mConnection = PQconnectdb(mPrimaryConnectionString.c_str());
    if (PQstatus(mConnection) != CONNECTION_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      exception.printError();

      if (!mSecondaryConnectionString.empty())

      {
        mConnection = PQconnectdb(mSecondaryConnectionString.c_str());
        if (PQstatus(mConnection) != CONNECTION_OK)
        {
          Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
          exception.printError();
          return Result::PERMANENT_STORAGE_ERROR;
        }
      }
      else
      {
        return Result::PERMANENT_STORAGE_ERROR;
      }
    }

    mStartTime = time(nullptr);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Closes the active PostgreSQL connection. */

void PostgresqlImplementation::closeConnection()
{
  FUNCTION_TRACE
  try
  {
    if (mConnection != nullptr)
    {
      PQfinish(mConnection);
      mConnection = nullptr;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Requests shutdown of the implementation. */

void PostgresqlImplementation::shutdown()
{
  FUNCTION_TRACE
  try
  {
    //exit(0);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns true if the given session id is currently valid. */

bool PostgresqlImplementation::isSessionValid(T::SessionId /*sessionId*/)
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





/*! \brief Returns true if the PostgreSQL connection is alive and usable. */

bool PostgresqlImplementation::isConnectionValid()
{
  FUNCTION_TRACE
  try
  {
    return !(mConnection == nullptr  &&  openConnection() != Result::OK);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: clears all content data from the database. */

int PostgresqlImplementation::_clear(T::SessionId sessionId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    PGresult *res = PQexec(mConnection,"TRUNCATE TABLE event;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    res = PQexec(mConnection,"TRUNCATE TABLE content CASCADE;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    res = PQexec(mConnection,"TRUNCATE TABLE file CASCADE;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    res = PQexec(mConnection,"TRUNCATE TABLE generation CASCADE;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    res = PQexec(mConnection,"TRUNCATE TABLE producer CASCADE;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    addEvent(EventType::CLEAR,0,0,0,0,"");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: reloads cached state from the database. */

int PostgresqlImplementation::_reload(T::SessionId sessionId)
{
  FUNCTION_TRACE
  try
  {
    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

   return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the latest content change time. */

int PostgresqlImplementation::_getContentChangeTime(T::SessionId sessionId,time_t& changeTime)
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





/*! \brief PostgreSQL backend: inserts a producer record into the database. */

int PostgresqlImplementation::_addProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo pInfo;
    if (getProducerByName(producerInfo.mName,pInfo) == Result::OK)
      return Result::PRODUCER_NAME_ALREADY_REGISTERED;

    std::string sql;

    sql += "INSERT INTO producer\n";
    sql += "(\n";
    sql += "  producerId,\n";
    sql += "  name,\n";
    sql += "  title,\n";
    sql += "  description,\n";
    sql += "  flags,\n";
    sql += "  storageId,\n";
    sql += "  sourceId,\n";
    sql += "  status\n";
    sql += ")\n";
    sql += "VALUES \n";
    sql += "(\n";
    sql += "  DEFAULT,\n";
    sql += fmt::format("  '{}',\n", sqlText(mConnection, producerInfo.mName));
    sql += fmt::format("  '{}',\n", sqlText(mConnection, producerInfo.mTitle));
    sql += fmt::format("  '{}',\n", sqlText(mConnection, producerInfo.mDescription));
    sql += fmt::format("  {},\n", producerInfo.mFlags);
    sql += fmt::format("  {},\n", producerInfo.mStorageId);
    sql += fmt::format("  {},\n", producerInfo.mSourceId);
    sql += fmt::format("  {}\n", static_cast<int>((uint)producerInfo.mStatus));
    sql += ");\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    int result = getProducerByName(producerInfo.mName,producerInfo);
    if (result != Result::OK)
      return result;

    addEvent(EventType::PRODUCER_ADDED,producerInfo.mProducerId,0,0,0,producerInfo.getCsv().c_str());

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes a producer matching the given id. */

int PostgresqlImplementation::_deleteProducerInfoById(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerById(producerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    int result = deleteProducerById(producerInfo.mProducerId,true,true,true,true);

    if (result == Result::OK)
      addEvent(EventType::PRODUCER_DELETED,producerId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes a producer matching the given name. */

int PostgresqlImplementation::_deleteProducerInfoByName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerByName(producerName,producerInfo) != 0)
      return Result::UNKNOWN_PRODUCER_NAME;


    int result = deleteProducerById(producerInfo.mProducerId,true,true,true,true);

    if (result == Result::OK)
      addEvent(EventType::PRODUCER_DELETED,producerInfo.mProducerId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes all producers matching the given source id. */

int PostgresqlImplementation::_deleteProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    int result = deleteProducerListBySourceId(sourceId,true,true,true,true);

    if (result == Result::OK)
      addEvent(EventType::PRODUCER_LIST_DELETED_BY_SOURCE_ID,sourceId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the producer table for info matching the given id. */

int PostgresqlImplementation::_getProducerInfoById(T::SessionId sessionId,T::ProducerId producerId,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    return getProducerById(producerId,producerInfo);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the producer table for info matching the given name. */

int PostgresqlImplementation::_getProducerInfoByName(T::SessionId sessionId,const std::string& producerName,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    return getProducerByName(producerName,producerInfo);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the full list of producers. */

int PostgresqlImplementation::_getProducerInfoList(T::SessionId sessionId,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    producerInfoList.clear();

    return getProducerList(producerInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for producers matching the given parameter. */

int PostgresqlImplementation::_getProducerInfoListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    producerInfoList.clear();
    if (parameterKeyType == T::ParamKeyTypeValue::FMI_NAME || parameterKeyType == T::ParamKeyTypeValue::GRIB_ID || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_ID  || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_NAME)
    {
      if (strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::GRIB_ID;
        parameterKey = parameterKey.substr(5);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_ID;
        parameterKey = parameterKey.substr(3);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NBN-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_NAME;
        parameterKey = parameterKey.substr(4);
      }
    }

    T::ContentInfoList contentInfoList;
    getContentByParameterId(parameterKeyType,parameterKey,contentInfoList);

    std::set<T::ProducerId> producerIdList;
    uint len = contentInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
      if (producerIdList.find(info->mProducerId) == producerIdList.end())
      {
        producerIdList.insert(info->mProducerId);

        auto *producerInfo = new T::ProducerInfo;
        getProducerById(info->mProducerId,*producerInfo);
        producerInfoList.addProducerInfo(producerInfo);
      }
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for producers matching the given source id. */

int PostgresqlImplementation::_getProducerInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    producerInfoList.clear();

    return getProducerListBySourceId(sourceId,producerInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the number of producers. */

int PostgresqlImplementation::_getProducerInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    count = 0;

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    count = getCount("SELECT COUNT(*) FROM producer");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the list of producer name and geometry pairs. */

int PostgresqlImplementation::_getProducerNameAndGeometryList(T::SessionId sessionId,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    list.clear();

    T::ProducerInfoList producerInfoList;
    getProducerList(producerInfoList);

    uint pLen = producerInfoList.getLength();

    for (uint p=0; p<pLen; p++)
    {
      T::ProducerInfo *producerInfo = producerInfoList.getProducerInfoByIndex(p);

      std::set<T::GeometryId> geometryIdList;

      T::ContentInfoList contentInfoList;
      getContentByProducerId(producerInfo->mProducerId,0,0,10000000,contentInfoList);

      uint len = contentInfoList.getLength();
      for (uint t=0; t<len; t++)
      {
        T::ContentInfo *contentInfo = contentInfoList.getContentInfoByIndex(t);
        if (producerInfo->mProducerId == contentInfo->mProducerId  &&  geometryIdList.find(contentInfo->mGeometryId) == geometryIdList.end())
        {
          list.insert(fmt::format("{};{}",producerInfo->mName,contentInfo->mGeometryId));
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





/*! \brief PostgreSQL backend: queries the database for the parameter list of producers. */

int PostgresqlImplementation::_getProducerParameterList(T::SessionId sessionId,T::ParamKeyType sourceParameterKeyType,T::ParamKeyType targetParameterKeyType,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    list.clear();

    T::ContentInfoList cList;
    getContent(0,0,20000000,cList);
    cList.sort(T::ContentInfo::ComparisonMethod::producer_file_message);

    std::set<std::size_t> tmpList;

    T::ProducerId producerId = 0;
    T::ProducerInfo *producerInfo = nullptr;
    T::ProducerInfo pInfo;

    uint len = cList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *contentInfo = cList.getContentInfoByIndex(t);
      std::string sourceParamKey;
      std::string targetParamKey;
      T::ParamLevelId paramLevelId = contentInfo->mFmiParameterLevelId;

      if (contentInfo->mProducerId != producerId)
      {
        if (getProducerById(contentInfo->mProducerId,pInfo) == 0)
        {
          producerInfo = &pInfo;
          producerId = pInfo.mProducerId;
        }
        else
        {
          producerInfo = nullptr;
        }
      }

      if (producerInfo == nullptr  ||  producerInfo->mProducerId != contentInfo->mProducerId)
        continue;

      sourceParamKey = getParameterKeyByType(*contentInfo,sourceParameterKeyType);
      targetParamKey = getParameterKeyByType(*contentInfo,targetParameterKeyType);

      if (sourceParamKey.empty()  ||  targetParamKey.empty())
        continue;

      std::size_t seed = 0;
      Fmi::hash_merge(seed,producerInfo->mName);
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

        std::string tmp = fmt::format("{};{};{};{};{};1;{};{:06d};{};{}",
              producerInfo->mName,
              sourceParamKey,
              static_cast<int>(targetParameterKeyType),
              targetParamKey,
              static_cast<int>(contentInfo->mGeometryId),
              //paramLevelIdType,
              static_cast<int>(paramLevelId),
              static_cast<int>(contentInfo->mParameterLevel),
              static_cast<int>(contentInfo->mForecastType),
              static_cast<int>(contentInfo->mForecastNumber));

        if ((contentInfo->mFlags & T::ContentInfo::Flags::PreloadRequired) != 0)
          tmp += ";1";
        else
          tmp += ";0";

        list.insert(tmp);
      }
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: updates a producer record in the database. */

int PostgresqlImplementation::_setProducerInfo(T::SessionId sessionId,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "UPDATE producer\n";
    sql += "SET\n";
    sql += fmt::format("  name = '{}',\n", sqlText(mConnection, producerInfo.mName));
    sql += fmt::format("  title = '{}',\n", sqlText(mConnection, producerInfo.mTitle));
    sql += fmt::format("  description = '{}',\n", sqlText(mConnection, producerInfo.mDescription));
    sql += fmt::format("  flags = {},\n", producerInfo.mFlags);
    sql += fmt::format("  storageId = {},\n", producerInfo.mStorageId);
    sql += fmt::format("  sourceId = {},\n", producerInfo.mSourceId);
    sql += fmt::format("  status = {}\n", static_cast<int>(producerInfo.mStatus));
    sql += "WHERE \n";
    sql += fmt::format("  producerId = {};\n", producerInfo.mProducerId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    addEvent(EventType::PRODUCER_UPDATED,producerInfo.mProducerId,0,0,0,"");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief PostgreSQL backend: inserts a generation record into the database. */

int PostgresqlImplementation::_addGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerById(generationInfo.mProducerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo gInfo;
    if (getGenerationByName(generationInfo.mName,gInfo) == Result::OK)
      return Result::GENERATION_NAME_ALREADY_REGISTERED;

    std::string modificationTime = utcTimeFromTimeT(generationInfo.mModificationTime);
    std::string deletionTime = utcTimeFromTimeT(generationInfo.mDeletionTime);

    std::string sql;

    sql += "INSERT INTO generation\n";
    sql += "(\n";
    sql += "  generationId,\n";
    sql += "  generationType,\n";
    sql += "  producerId,\n";
    sql += "  name,\n";
    sql += "  description,\n";
    sql += "  analysisTime,\n";
    sql += "  flags,\n";
    sql += "  storageId,\n";
    sql += "  sourceId,\n";
    sql += "  modificationTime,\n";
    sql += "  deletionTime,\n";
    sql += "  status\n";
    sql += ")\n";
    sql += "VALUES \n";
    sql += "(\n";
    sql += "  DEFAULT,\n";
    sql += fmt::format("  {},\n", generationInfo.mGenerationType);
    sql += fmt::format("  {},\n", generationInfo.mProducerId);
    sql += fmt::format("  '{}',\n", sqlText(mConnection, generationInfo.mName));
    sql += fmt::format("  '{}',\n", sqlText(mConnection, generationInfo.mDescription));
    sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, generationInfo.mAnalysisTime));
    sql += fmt::format("  {},\n", generationInfo.mFlags);
    sql += fmt::format("  {},\n", generationInfo.mStorageId);
    sql += fmt::format("  {},\n", generationInfo.mSourceId);
    sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, modificationTime));
    sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, deletionTime));
    sql += fmt::format("  {}\n", static_cast<int>(generationInfo.mStatus));
    sql += ");\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    int result = getGenerationByName(generationInfo.mName,generationInfo);
    if (result != Result::OK)
      return result;

    addEvent(EventType::GENERATION_ADDED,generationInfo.mGenerationId,0,0,0,generationInfo.getCsv().c_str());

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes a generation matching the given id. */

int PostgresqlImplementation::_deleteGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    int result = deleteGenerationById(generationInfo.mGenerationId,true,true,true);

    if (result == Result::OK)
      addEvent(EventType::GENERATION_DELETED,generationId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes a generation matching the given name. */

int PostgresqlImplementation::_deleteGenerationInfoByName(T::SessionId sessionId,const std::string& generationName)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationByName(generationName,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_NAME;


    int result = deleteGenerationById(generationInfo.mGenerationId,true,true,true);

    if (result == Result::OK)
      addEvent(EventType::GENERATION_DELETED,generationInfo.mGenerationId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes generations whose ids are in the given list. */

int PostgresqlImplementation::_deleteGenerationInfoListByIdList(T::SessionId sessionId,std::set<T::GenerationId>& generationIdList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;


    for (unsigned long it : generationIdList)
    {
      deleteGenerationById(it,true,true,true);
      addEvent(EventType::GENERATION_DELETED,it,0,0,0,"");
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes generations matching the given producer id. */

int PostgresqlImplementation::_deleteGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerById(producerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    int result = deleteGenerationListByProducerId(producerId,true,true,true);

    if (result == Result::OK)
      addEvent(EventType::GENERATION_LIST_DELETED_BY_PRODUCER_ID,producerId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes generations matching the given producer name. */

int PostgresqlImplementation::_deleteGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerByName(producerName,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    int result = deleteGenerationListByProducerId(producerInfo.mProducerId,true,true,true);

    if (result == Result::OK)
      addEvent(EventType::GENERATION_LIST_DELETED_BY_PRODUCER_ID,producerInfo.mProducerId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes generations matching the given source id. */

int PostgresqlImplementation::_deleteGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;


    int result = deleteGenerationListBySourceId(sourceId,true,true,true);

    if (result == Result::OK)
      addEvent(EventType::GENERATION_LIST_DELETED_BY_SOURCE_ID,sourceId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the generation table for info matching the given id. */

int PostgresqlImplementation::_getGenerationInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    return getGenerationById(generationId,generationInfo);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the generation table for info matching the given name. */

int PostgresqlImplementation::_getGenerationInfoByName(T::SessionId sessionId,const std::string& generationName,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    return getGenerationByName(generationName,generationInfo);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the full list of generations. */

int PostgresqlImplementation::_getGenerationInfoList(T::SessionId sessionId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    generationInfoList.clear();

    return getGenerationList(generationInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for generations matching the given geometry id. */

int PostgresqlImplementation::_getGenerationInfoListByGeometryId(T::SessionId sessionId,T::GeometryId geometryId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    generationInfoList.clear();

    return getGenerationListByGeometryId(geometryId,generationInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for generations matching the given producer id. */

int PostgresqlImplementation::_getGenerationInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    generationInfoList.clear();

    T::ProducerInfo producerInfo;
    if (getProducerById(producerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    return getGenerationListByProducerId(producerId,generationInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for generations matching the given producer name. */

int PostgresqlImplementation::_getGenerationInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    generationInfoList.clear();

    T::ProducerInfo producerInfo;
    if (getProducerByName(producerName,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_NAME;

    return getGenerationListByProducerId(producerInfo.mProducerId,generationInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for generations matching the given source id. */

int PostgresqlImplementation::_getGenerationInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    generationInfoList.clear();

    return getGenerationListBySourceId(sourceId,generationInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the last generation by producer id and status. */

int PostgresqlImplementation::_getLastGenerationInfoByProducerIdAndStatus(T::SessionId sessionId,T::ProducerId producerId,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerById(producerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfoList generationInfoList;
    getGenerationListByProducerId(producerId,generationInfoList);

    T::GenerationInfo *info = generationInfoList.getLastGenerationInfoByProducerIdAndStatus(producerInfo.mProducerId,generationStatus);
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




/*! \brief PostgreSQL backend: queries the database for the last generation by producer name and status. */

int PostgresqlImplementation::_getLastGenerationInfoByProducerNameAndStatus(T::SessionId sessionId,const std::string& producerName,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerByName(producerName,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_NAME;

    T::GenerationInfoList generationInfoList;
    getGenerationListByProducerId(producerInfo.mProducerId,generationInfoList);

    T::GenerationInfo *info = generationInfoList.getLastGenerationInfoByProducerIdAndStatus(producerInfo.mProducerId,generationStatus);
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




/*! \brief PostgreSQL backend: queries the database for the number of generations. */

int PostgresqlImplementation::_getGenerationInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    count = 0;

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    count = getCount("SELECT COUNT(*) FROM generation");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: updates the status of the generation matching the given id. */

int PostgresqlImplementation::_setGenerationInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,uchar status)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    std::string sql;

    sql += "UPDATE generation\n";
    sql += "SET\n";
    sql += fmt::format("  status = {}\n", static_cast<int>(status));
    sql += "WHERE \n";
    sql += fmt::format("  generationId = {};\n", generationInfo.mGenerationId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    addEvent(EventType::GENERATION_STATUS_CHANGED,generationInfo.mGenerationId,status,0,0,"");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: updates the status of the generation matching the given name. */

int PostgresqlImplementation::_setGenerationInfoStatusByName(T::SessionId sessionId,const std::string& generationName,uchar status)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationByName(generationName,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_NAME;

    std::string sql;

    sql += "UPDATE generation\n";
    sql += "SET\n";
    sql += fmt::format("  status = {}\n", static_cast<int>(status));
    sql += "WHERE \n";
    sql += fmt::format("  generationId = {};\n", generationInfo.mGenerationId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    addEvent(EventType::GENERATION_STATUS_CHANGED,generationInfo.mGenerationId,status,0,0,"");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief PostgreSQL backend: updates a generation record in the database. */

int PostgresqlImplementation::_setGenerationInfo(T::SessionId sessionId,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerById(generationInfo.mProducerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    std::string modificationTime = utcTimeFromTimeT(generationInfo.mModificationTime);
    std::string deletionTime = utcTimeFromTimeT(generationInfo.mDeletionTime);

    std::string sql;

    sql += "UPDATE generation\n";
    sql += "SET\n";
    sql += fmt::format("  generationType = {},\n", generationInfo.mGenerationType);
    sql += fmt::format("  producerId = {},\n", generationInfo.mProducerId);
    sql += fmt::format("  name = '{}',\n", sqlText(mConnection, generationInfo.mName));
    sql += fmt::format("  description = '{}',\n", sqlText(mConnection, generationInfo.mDescription));
    sql += fmt::format("  analysisTime = TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, generationInfo.mAnalysisTime));
    sql += fmt::format("  flags = {},\n", generationInfo.mFlags);
    sql += fmt::format("  storageId = {},\n", generationInfo.mStorageId);
    sql += fmt::format("  sourceId = {},\n", generationInfo.mSourceId);
    sql += fmt::format("  modificationTime = TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, modificationTime));
    sql += fmt::format("  deletionTime = TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, deletionTime));
    sql += fmt::format("  status = {}\n", static_cast<int>(generationInfo.mStatus));
    sql += "WHERE \n";
    sql += fmt::format("  generationId = {};\n", generationInfo.mGenerationId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    int result = getGenerationByName(generationInfo.mName,generationInfo);
    if (result != Result::OK)
      return result;

    addEvent(EventType::GENERATION_UPDATED,generationInfo.mGenerationId,0,0,0,generationInfo.getCsv().c_str());

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: inserts a geometry record into the database. */

int PostgresqlImplementation::_addGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string modificationTime = utcTimeFromTimeT(geometryInfo.mModificationTime);
    std::string deletionTime = utcTimeFromTimeT(geometryInfo.mDeletionTime);

    std::string sql;

    sql += "INSERT INTO generationGeometry\n";
    sql += "(\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  levelId,\n";
    sql += "  flags,\n";
    sql += "  storageId,\n";
    sql += "  sourceId,\n";
    sql += "  modificationTime,\n";
    sql += "  deletionTime,\n";
    sql += "  status\n";
    sql += ")\n";
    sql += "VALUES \n";
    sql += "(\n";
    sql += fmt::format("  {},\n", geometryInfo.mProducerId);
    sql += fmt::format("  {},\n", geometryInfo.mGenerationId);
    sql += fmt::format("  {},\n", geometryInfo.mGeometryId);
    sql += fmt::format("  {},\n", geometryInfo.mLevelId);
    sql += fmt::format("  {},\n", geometryInfo.mFlags);
    sql += fmt::format("  {},\n", geometryInfo.mStorageId);
    sql += fmt::format("  {},\n", geometryInfo.mSourceId);
    sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, modificationTime));
    sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, deletionTime));
    sql += fmt::format("  {}\n", static_cast<int>((uint)geometryInfo.mStatus));
    sql += ");\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);


    addEvent(EventType::GEOMETRY_ADDED,geometryInfo.mGenerationId,geometryInfo.mGeometryId,geometryInfo.mLevelId,0,geometryInfo.getCsv().c_str());

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief PostgreSQL backend: deletes a geometry matching the given identifiers. */

int PostgresqlImplementation::_deleteGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;
    sql = fmt::format("DELETE FROM generationGeometry WHERE generationId = {} AND geometryId={} AND levelId={};", generationId, geometryId, levelId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      PQclear(res);
      throw exception;
    }
    PQclear(res);

    addEvent(EventType::GEOMETRY_DELETED,generationId,geometryId,levelId,0,"");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes geometries matching the given generation id. */

int PostgresqlImplementation::_deleteGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;
    sql = fmt::format("DELETE FROM generationGeometry WHERE generationId = {};", generationId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      PQclear(res);
      throw exception;
    }
    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes geometries matching the given producer id. */

int PostgresqlImplementation::_deleteGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;
    sql = fmt::format("DELETE FROM generationGeometry WHERE producerId={};", producerId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      PQclear(res);
      throw exception;
    }
    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes geometries matching the given source id. */

int PostgresqlImplementation::_deleteGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;
    sql = fmt::format("DELETE FROM generationGeometry WHERE sourceId={};", sourceId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      PQclear(res);
      throw exception;
    }
    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the geometry table for info matching the given identifiers. */

int PostgresqlImplementation::_getGeometryInfoById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,T::GeometryInfo& geometryInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  levelId,\n";
    sql += "  flags,\n";
    sql += "  storageId,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  status\n";
    sql += "FROM\n";
    sql += "  generationGeometry\n";
    sql += "WHERE\n";
    sql += fmt::format("  generationId = {} AND geometryId={} AND levelId={};\n", generationId, geometryId, levelId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);
    if (rowCount == 0)
      return Result::DATA_NOT_FOUND;

    for (int i = 0; i < rowCount; i++)
    {
      geometryInfo.mProducerId = toInt32(PQgetvalue(res, i, 0));
      geometryInfo.mGenerationId = toInt64(PQgetvalue(res, i, 1));
      geometryInfo.mGeometryId = toInt32(PQgetvalue(res, i, 2));
      geometryInfo.mLevelId = toInt32(PQgetvalue(res, i, 3));
      geometryInfo.mFlags = toInt32(PQgetvalue(res, i, 4));
      geometryInfo.mStorageId = toInt32(PQgetvalue(res, i, 5));
      geometryInfo.mSourceId = toInt32(PQgetvalue(res, i, 6));

      std::string modificationTime = PQgetvalue(res, i, 7);
      geometryInfo.mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 8);
      geometryInfo.mDeletionTime = utcTimeToTimeT(deletionTime);

      geometryInfo.mStatus = toInt32(PQgetvalue(res, i, 9));
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the full list of geometries. */

int PostgresqlImplementation::_getGeometryInfoList(T::SessionId sessionId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  levelId,\n";
    sql += "  flags,\n";
    sql += "  storageId,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  status\n";
    sql += "FROM\n";
    sql += "  generationGeometry;\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *geometryInfo = new T::GeometryInfo();

      geometryInfo->mProducerId = toInt32(PQgetvalue(res, i, 0));
      geometryInfo->mGenerationId = toInt64(PQgetvalue(res, i, 1));
      geometryInfo->mGeometryId = toInt32(PQgetvalue(res, i, 2));
      geometryInfo->mLevelId = toInt32(PQgetvalue(res, i, 3));
      geometryInfo->mFlags = toInt32(PQgetvalue(res, i, 4));
      geometryInfo->mStorageId = toInt32(PQgetvalue(res, i, 5));
      geometryInfo->mSourceId = toInt32(PQgetvalue(res, i, 6));

      std::string modificationTime = PQgetvalue(res, i, 7);
      geometryInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 8);
      geometryInfo->mDeletionTime = utcTimeToTimeT(deletionTime);

      geometryInfo->mStatus = toInt32(PQgetvalue(res, i, 9));

      geometryInfoList.addGeometryInfo(geometryInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for geometries matching the given generation id. */

int PostgresqlImplementation::_getGeometryInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  levelId,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  status\n";
    sql += "FROM\n";
    sql += "  generationGeometry\n";
    sql += "WHERE\n";
    sql += fmt::format("  generationId = {};\n", generationId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *geometryInfo = new T::GeometryInfo();

      geometryInfo->mProducerId = toInt32(PQgetvalue(res, i, 0));
      geometryInfo->mGenerationId = toInt64(PQgetvalue(res, i, 1));
      geometryInfo->mGeometryId = toInt32(PQgetvalue(res, i, 2));
      geometryInfo->mLevelId = toInt32(PQgetvalue(res, i, 3));
      geometryInfo->mFlags = toInt32(PQgetvalue(res, i, 4));
      geometryInfo->mSourceId = toInt32(PQgetvalue(res, i, 5));

      std::string modificationTime = PQgetvalue(res, i, 6);
      geometryInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 7);
      geometryInfo->mDeletionTime = utcTimeToTimeT(deletionTime);

      geometryInfo->mStatus = toInt32(PQgetvalue(res, i, 8));

      geometryInfoList.addGeometryInfo(geometryInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for geometries matching the given producer id. */

int PostgresqlImplementation::_getGeometryInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  levelId,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  status\n";
    sql += "FROM\n";
    sql += "  generationGeometry\n";
    sql += "WHERE\n";
    sql += fmt::format("  producerId={};\n", producerId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *geometryInfo = new T::GeometryInfo();

      geometryInfo->mProducerId = toInt32(PQgetvalue(res, i, 0));
      geometryInfo->mGenerationId = toInt64(PQgetvalue(res, i, 1));
      geometryInfo->mGeometryId = toInt32(PQgetvalue(res, i, 2));
      geometryInfo->mLevelId = toInt32(PQgetvalue(res, i, 3));
      geometryInfo->mFlags = toInt32(PQgetvalue(res, i, 4));
      geometryInfo->mSourceId = toInt32(PQgetvalue(res, i, 5));

      std::string modificationTime = PQgetvalue(res, i, 6);
      geometryInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 7);
      geometryInfo->mDeletionTime = utcTimeToTimeT(deletionTime);

      geometryInfo->mStatus = toInt32(PQgetvalue(res, i, 8));

      geometryInfoList.addGeometryInfo(geometryInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for geometries matching the given source id. */

int PostgresqlImplementation::_getGeometryInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::GeometryInfoList& geometryInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    geometryInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  levelId,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  status\n";
    sql += "FROM\n";
    sql += "  generationGeometry\n";
    sql += "WHERE\n";
    sql += fmt::format("  sourceId={};\n", sourceId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *geometryInfo = new T::GeometryInfo();

      geometryInfo->mProducerId = toInt32(PQgetvalue(res, i, 0));
      geometryInfo->mGenerationId = toInt64(PQgetvalue(res, i, 1));
      geometryInfo->mGeometryId = toInt32(PQgetvalue(res, i, 2));
      geometryInfo->mLevelId = toInt32(PQgetvalue(res, i, 3));
      geometryInfo->mFlags = toInt32(PQgetvalue(res, i, 4));
      geometryInfo->mSourceId = toInt32(PQgetvalue(res, i, 5));

      std::string modificationTime = PQgetvalue(res, i, 6);
      geometryInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 7);
      geometryInfo->mDeletionTime = utcTimeToTimeT(deletionTime);

      geometryInfo->mStatus = toInt32(PQgetvalue(res, i, 8));

      geometryInfoList.addGeometryInfo(geometryInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the number of geometries. */

int PostgresqlImplementation::_getGeometryInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    count = 0;

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    count = getCount("SELECT COUNT(*) FROM generationGeometry");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: updates a geometry record in the database. */

int PostgresqlImplementation::_setGeometryInfo(T::SessionId sessionId,T::GeometryInfo& geometryInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;


    std::string modificationTime = utcTimeFromTimeT(geometryInfo.mModificationTime);
    std::string deletionTime = utcTimeFromTimeT(geometryInfo.mDeletionTime);

    std::string sql;

    sql += "UPDATE generationGeometry\n";
    sql += "SET\n";
    sql += fmt::format("  flags = {},\n", geometryInfo.mFlags);
    sql += fmt::format("  sourceId = {},\n", geometryInfo.mSourceId);
    sql += fmt::format("  modificationTime = TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, modificationTime));
    sql += fmt::format("  deletionTime = TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, deletionTime));
    sql += fmt::format("  status = {}\n", static_cast<int>(geometryInfo.mStatus));
    sql += "WHERE \n";
    sql += fmt::format("  generationId = {} AND geometryId={} AND levelId={};\n", geometryInfo.mGenerationId, geometryInfo.mGeometryId, geometryInfo.mLevelId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    addEvent(EventType::GEOMETRY_UPDATED,geometryInfo.mGenerationId,geometryInfo.mGeometryId,geometryInfo.mLevelId,0,geometryInfo.getCsv().c_str());

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: updates the status of the geometry matching the given identifiers. */

int PostgresqlImplementation::_setGeometryInfoStatusById(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,uchar status)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "UPDATE generationGeometry\n";
    sql += "SET\n";
    sql += fmt::format("  status = {}\n", static_cast<int>(status));
    sql += "WHERE \n";
    sql += fmt::format("  generationId = {} AND geometryId={} AND levelId={};\n", generationId, geometryId, levelId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    addEvent(EventType::GEOMETRY_STATUS_CHANGED,generationId,geometryId,levelId,status,"");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: inserts a file record into the database. */

int PostgresqlImplementation::_addFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    int result = addFile(fileInfo);

    if (result != Result::OK)
      return result;

    addEvent(EventType::FILE_ADDED,fileInfo.mFileId,fileInfo.mFileType,0,0,fileInfo.getCsv().c_str());

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: inserts a file record together with its content list into the database. */

int PostgresqlImplementation::_addFileInfoWithContentList(T::SessionId sessionId,T::FileInfo& fileInfo,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    // The file and its content are inserted in one transaction: a failed content insert
    // leaves neither the file nor an event behind.

    transactionCommand(mConnection,"BEGIN TRANSACTION;");

    int result = Result::OK;
    try
    {
      result = addFile(fileInfo);
      if (result == Result::OK)
      {
        uint len = contentInfoList.getLength();
        for (uint t=0; t<len; t++)
        {
          T::ContentInfo *contentInfo = contentInfoList.getContentInfoByIndex(t);
          contentInfo->mFileId = fileInfo.mFileId;
          contentInfo->mProducerId = fileInfo.mProducerId;
          contentInfo->mGenerationId = fileInfo.mGenerationId;
        }

        result = addContentListToDatabase(contentInfoList);
      }
    }
    catch (...)
    {
      rollback(mConnection);
      throw;
    }

    if (result != Result::OK)
    {
      rollback(mConnection);
      return result;
    }

    transactionCommand(mConnection,"COMMIT TRANSACTION;");

    addEvent(EventType::FILE_ADDED,fileInfo.mFileId,fileInfo.mFileType,contentInfoList.getLength(),0,fileInfo.getCsv().c_str());

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: inserts a list of files together with their content into the database. */

int PostgresqlImplementation::_addFileInfoListWithContent(T::SessionId sessionId,uint /*requestFlags*/,std::vector<T::FileAndContent>& fileAndContentList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    T::FileInfoList fileInfoList;

    for (auto& ff : fileAndContentList)
    {
      //ff->mFileInfo.print(std::cout,0,0);
      fileInfoList.addFileInfo(new T::FileInfo(ff.mFileInfo));
    }

    T::EventInfoList eventInfoList;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    // The files and their content are inserted in one transaction: a failed insert leaves
    // neither the files nor events behind.

    transactionCommand(mConnection,"BEGIN TRANSACTION;");

    try
    {
      int result = addFileList(fileInfoList);
      if (result != Result::OK)
      {
        rollback(mConnection);
        return result;
      }

      T::ContentInfoList contentInfoList;
      for (auto& ff : fileAndContentList)
      {
        uint len = ff.mContentInfoList.getLength();
        if (len > 0)
        {
          T::FileInfo fileInfo;
          int res = getFileByName(ff.mFileInfo.mName,fileInfo);
          if (res == Result::OK)
          {
            ff.mFileInfo.mFileId = fileInfo.mFileId;

            for (uint t=0; t<len; t++)
            {
              T::ContentInfo *cInfo = ff.mContentInfoList.getContentInfoByIndex(t);

              auto *contentInfo = new T::ContentInfo(*cInfo);
              contentInfo->mFileId = fileInfo.mFileId;
              contentInfo->mProducerId = fileInfo.mProducerId;
              contentInfo->mGenerationId = fileInfo.mGenerationId;
              contentInfoList.addContentInfo(contentInfo);
            }
          }
          //eventInfoList.addEventInfo(new EventInfo(time(0),EventType::FILE_ADDED,ff->mFileInfo.mFileId,ff->mFileInfo.mFileType,ff->mContentInfoList.getLength(),0));
          //addEvent(EventType::FILE_ADDED,ff->mFileInfo.mFileId,ff->mFileInfo.mFileType,ff->mContentInfoList.getLength(),0);
        }
      }

      result = addContentListToDatabase(contentInfoList);
      if (result != Result::OK)
      {
        rollback(mConnection);
        return result;
      }
    }
    catch (...)
    {
      rollback(mConnection);
      throw;
    }

    transactionCommand(mConnection,"COMMIT TRANSACTION;");

    uint len = fileInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::FileInfo *fileInfo = fileInfoList.getFileInfoByIndex(t);
      //addEvent(EventType::FILE_ADDED,fileInfo->mFileId,fileInfo->mFileType,0,0);
      eventInfoList.addEventInfo(new T::EventInfo(time(nullptr),0,EventType::FILE_ADDED,fileInfo->mFileId,fileInfo->mFileType,0,0,fileInfo->getCsv().c_str()));
    }

    addEventInfoList(eventInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes a file matching the given id. */

int PostgresqlImplementation::_deleteFileInfoById(T::SessionId sessionId,T::FileId fileId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::FileInfo fileInfo;
    if (getFileById(fileId,fileInfo) != Result::OK)
      return Result::UNKNOWN_FILE_ID;

    int result = deleteFileById(fileId,true);

    if (result == Result::OK)
      addEvent(EventType::FILE_DELETED,fileId,fileInfo.mFileType,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes a file matching the given filename. */

int PostgresqlImplementation::_deleteFileInfoByName(T::SessionId sessionId,const std::string& filename)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::FileInfo fileInfo;
    getFileByName(filename,fileInfo);
    if (fileInfo.mFileId == 0)
      return Result::UNKNOWN_FILE_NAME;

    int result = deleteFileById(fileInfo.mFileId,true);

    if (result == Result::OK)
    {
      addEvent(EventType::FILE_DELETED,fileInfo.mFileId,0,0,0,"");
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes files matching the given producer id. */

int PostgresqlImplementation::_deleteFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerById(producerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;


    int result = deleteFileListByProducerId(producerInfo.mProducerId,true);

    if (result == Result::OK)
      addEvent(EventType::FILE_LIST_DELETED_BY_PRODUCER_ID,producerId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes files matching the given producer name. */

int PostgresqlImplementation::_deleteFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerByName(producerName,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_NAME;


    int result = deleteFileListByProducerId(producerInfo.mProducerId,true);

    if (result == Result::OK)
      addEvent(EventType::FILE_LIST_DELETED_BY_PRODUCER_ID,producerInfo.mProducerId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes files matching the given generation id. */

int PostgresqlImplementation::_deleteFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;


    int result = deleteFileListByGenerationId(generationInfo.mGenerationId,true);

    if (result == Result::OK)
      addEvent(EventType::FILE_LIST_DELETED_BY_GENERATION_ID,generationId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes files matching the given generation id and forecast time. */

int PostgresqlImplementation::_deleteFileInfoListByGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ForecastType forecastType,T::ForecastNumber forecastNumber,const std::string& forecastTime)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;


    std::map<T::FileId,std::vector<T::MessageIndex>> fileIdList;
    T::ContentInfoList contentInfoList;
    int result = getContentByGenerationIdAndTimeRange(generationId,forecastTime,forecastTime,contentInfoList);
    uint len = contentInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
      if (info->mGeometryId == geometryId  &&  info->mForecastType == forecastType  &&  info->mForecastNumber == forecastNumber)
      {
        deleteContent(info->mFileId,info->mMessageIndex);
        fileIdList[info->mFileId].push_back(info->mMessageIndex);
      }
    }

    // Only the matching content is deleted. A file left without content is deleted too
    // (FILE_DELETED), the others report CONTENT_DELETED.

    for (const auto& fit : fileIdList)
    {
      T::FileId it = fit.first;
      T::ContentInfoList contentList;
      getContentByFileId(it,contentList);
      if (contentList.getLength() > 0)
      {
        for (auto messageIndex : fit.second)
          addEvent(EventType::CONTENT_DELETED,it,messageIndex,0,0,"");
      }
      else
      {
        T::FileInfo fileInfo;
        if (getFileById(it,fileInfo) == Result::OK)
        {
          deleteFileById(it,false);
          addEvent(EventType::FILE_DELETED,it,fileInfo.mFileType,0,0,"");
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





/*! \brief PostgreSQL backend: deletes files matching the given forecast time list. */

int PostgresqlImplementation::_deleteFileInfoListByForecastTimeList(T::SessionId sessionId,std::vector<T::ForecastTime>& forecastTimeList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;


    T::ContentInfoList contentInfoList;
    int result = getContentByForecastTimeList(forecastTimeList,contentInfoList);
    uint len = contentInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
      deleteContent(info->mFileId,info->mMessageIndex);

      T::FileInfo fileInfo;
      if (getFileById(info->mFileId,fileInfo) == Result::OK)
      {
        // The whole file is deleted: also its content of the other times (the content
        // refers to the file)
        deleteFileById(info->mFileId,true);
        addEvent(EventType::FILE_DELETED,info->mFileId,fileInfo.mFileType,0,0,"");
      }
    }

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes files matching the given generation name. */

int PostgresqlImplementation::_deleteFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationByName(generationName,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_NAME;

    int result = deleteFileListByGenerationId(generationInfo.mGenerationId,true);

    if (result == Result::OK)
      addEvent(EventType::FILE_LIST_DELETED_BY_GENERATION_ID,generationInfo.mGenerationId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes files matching the given source id. */

int PostgresqlImplementation::_deleteFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    int result = deleteFileListBySourceId(sourceId,true);

    if (result == Result::OK)
      addEvent(EventType::FILE_LIST_DELETED_BY_SOURCE_ID,sourceId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes files whose ids are in the given list. */

int PostgresqlImplementation::_deleteFileInfoListByFileIdList(T::SessionId sessionId,std::set<T::FileId>& fileIdList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;


    for (unsigned long it : fileIdList)
    {
      T::FileInfo fileInfo;
      if (getFileById(it,fileInfo) == Result::OK)
      {
        deleteFileById(it,true);
        addEvent(EventType::FILE_DELETED,it,0,0,0,"");
      }
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the file table for info matching the given id. */

int PostgresqlImplementation::_getFileInfoById(T::SessionId sessionId,T::FileId fileId,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    return getFileById(fileId,fileInfo);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the file table for info matching the given filename. */

int PostgresqlImplementation::_getFileInfoByName(T::SessionId sessionId,const std::string& filename,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    return getFileByName(filename,fileInfo);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for a paged list of files starting at the given id. */

int PostgresqlImplementation::_getFileInfoList(T::SessionId sessionId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    fileInfoList.clear();

    return getFileList(startFileId,maxRecords,fileInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for files whose ids are in the given list. */

int PostgresqlImplementation::_getFileInfoListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    fileInfoList.clear();

    for (unsigned long & it : fileIdList)
    {
      auto *fileInfo = new T::FileInfo();
      if (getFileById(it,*fileInfo) == Result::OK)
        fileInfoList.addFileInfo(fileInfo);
      else
        delete fileInfo;
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for files matching the given producer id. */

int PostgresqlImplementation::_getFileInfoListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    fileInfoList.clear();

    T::ProducerInfo producerInfo;
    if (getProducerById(producerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    return getFileListByProducerId(producerId,startFileId,maxRecords,fileInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for files matching the given producer name. */

int PostgresqlImplementation::_getFileInfoListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    fileInfoList.clear();

    T::ProducerInfo producerInfo;
    if (getProducerByName(producerName,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_NAME;

    return getFileListByProducerId(producerInfo.mProducerId,startFileId,maxRecords,fileInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for files matching the given generation id. */

int PostgresqlImplementation::_getFileInfoListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    fileInfoList.clear();

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    return getFileListByGenerationId(generationId,startFileId,maxRecords,fileInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for files matching the given generation name. */

int PostgresqlImplementation::_getFileInfoListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    fileInfoList.clear();

    T::GenerationInfo generationInfo;
    if (getGenerationByName(generationName,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_NAME;

    return getFileListByGenerationId(generationInfo.mGenerationId,startFileId,maxRecords,fileInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for files matching the given source id. */

int PostgresqlImplementation::_getFileInfoListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    fileInfoList.clear();

    return getFileListBySourceId(sourceId,startFileId,maxRecords,fileInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the total number of files. */

int PostgresqlImplementation::_getFileInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    count = 0;

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    count = getCount("SELECT COUNT(*) FROM file");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the number of files matching the given producer id. */

int PostgresqlImplementation::_getFileInfoCountByProducerId(T::SessionId /*sessionId*/,T::ProducerId producerId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    count = 0;
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;
    sql = fmt::format("SELECT COUNT(*) FROM file WHERE producerId={}", producerId);
    count = getCount(sql.c_str());

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the number of files matching the given generation id. */

int PostgresqlImplementation::_getFileInfoCountByGenerationId(T::SessionId /*sessionId*/,T::GenerationId generationId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    count = 0;
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;
    sql = fmt::format("SELECT COUNT(*) FROM file WHERE generationId = {}", generationId);
    count = getCount(sql.c_str());

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the number of files matching the given source id. */

int PostgresqlImplementation::_getFileInfoCountBySourceId(T::SessionId /*sessionId*/,T::SourceId sourceId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    count = 0;
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;
    sql = fmt::format("SELECT COUNT(*) FROM file WHERE sourceId={}", sourceId);
    count = getCount(sql.c_str());

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: updates a file record in the database. */

int PostgresqlImplementation::_setFileInfo(T::SessionId sessionId,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string modificationTime = utcTimeFromTimeT(fileInfo.mModificationTime);
    std::string deletionTime = utcTimeFromTimeT(fileInfo.mDeletionTime);

    std::string sql;

    sql += "UPDATE file\n";
    sql += "SET\n";
    sql += fmt::format("  producerId = {},\n", fileInfo.mProducerId);
    sql += fmt::format("  generationId = {},\n", fileInfo.mGenerationId);
    sql += fmt::format("  protocol = {},\n", fileInfo.mProtocol);
    sql += fmt::format("  serverType = {},\n", fileInfo.mServerType);
    sql += fmt::format("  server = '{}',\n", sqlText(mConnection, fileInfo.mServer));
    sql += fmt::format("  fileType = {},\n", static_cast<int>((uint)fileInfo.mFileType));
    sql += fmt::format("  fileName = '{}',\n", sqlText(mConnection, fileInfo.mName));
    sql += fmt::format("  flags = {},\n", fileInfo.mFlags);
    sql += fmt::format("  sourceId = {},\n", fileInfo.mSourceId);
    sql += fmt::format("  modificationTime = TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, modificationTime));
    sql += fmt::format("  deletionTime = TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, deletionTime));
    sql += fmt::format("  fileSize = {},\n", fileInfo.mSize);
    sql += fmt::format("  status = {}\n", static_cast<int>(fileInfo.mStatus));
    sql += "WHERE \n";
    sql += fmt::format("  fileId = {};\n", fileInfo.mFileId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    addEvent(EventType::FILE_UPDATED,fileInfo.mFileId,0,0,0,"");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief PostgreSQL backend: inserts an event record into the database. */

int PostgresqlImplementation::_addEventInfo(T::SessionId sessionId,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    eventInfo.mEventId = addEvent(eventInfo.mType,eventInfo.mId1,eventInfo.mId2,eventInfo.mId3,eventInfo.mFlags,eventInfo.mEventData.c_str());
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the latest event info. */

int PostgresqlImplementation::_getLastEventInfo(T::SessionId sessionId,uint /*requestingServerId*/,T::EventInfo& eventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::EventId eventId = 0;

    PGresult *res = PQexec(mConnection, "SELECT MAX(eventId) FROM event;");
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);
    if (rowCount == 0)
      return 0;

    eventId = toInt64(PQgetvalue(res, 0, 0));

    PQclear(res);

    if (eventId == 0)
      return Result::DATA_NOT_FOUND;

    if (mLastEvent.mEventId == eventId)
    {
      eventInfo = mLastEvent;
      eventInfo.mServerTime = mStartTime;
      return Result::OK;
    }


    std::string sql;

    sql += "SELECT\n";
    sql += "  eventId,\n";
    sql += "  eventType,\n";
    sql += "  to_char(eventTime,'yyyymmddThh24MISS'),\n";
    sql += "  id1,\n";
    sql += "  id2,\n";
    sql += "  id3,\n";
    sql += "  flags,\n";
    sql += "  eventData\n";
    sql += "FROM\n";
    sql += "  event\n";
    sql += "WHERE\n";
    sql += fmt::format("  eventId={};\n", eventId);

    res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    rowCount = PQntuples(res);
    if (rowCount != 1)
      return Result::DATA_NOT_FOUND;

    mLastEvent.mEventId = toInt64(PQgetvalue(res, 0, 0));
    mLastEvent.mType = toInt64(PQgetvalue(res, 0, 1));
    std::string eventTime = PQgetvalue(res, 0, 2);
    mLastEvent.mEventTime = utcTimeToTimeT(eventTime);
    mLastEvent.mServerTime = mStartTime;
    mLastEvent.mId1 = toInt64(PQgetvalue(res, 0, 3));
    mLastEvent.mId2 = toInt64(PQgetvalue(res, 0, 4));
    mLastEvent.mId3 = toInt64(PQgetvalue(res, 0, 5));
    mLastEvent.mFlags = toInt64(PQgetvalue(res, 0, 6));
    mLastEvent.mEventData = PQgetvalue(res, 0, 7);

    PQclear(res);

    eventInfo = mLastEvent;
    eventInfo.mServerTime = mStartTime;

    //eventInfo.print(std::cout,0,0);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for a paged list of events starting at the given id. */

int PostgresqlImplementation::_getEventInfoList(T::SessionId sessionId,uint /*requestingServerId*/,T::EventId startEventId,int maxRecords,T::EventInfoList& eventInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    eventInfoList.clear();

    maxRecords = std::min(maxRecords, 10000);

    eventInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    //printf("GET EVENT LIST %lu\n",startEventId);

    std::string sql;

    sql += "SELECT\n";
    sql += "  eventId,\n";
    sql += "  eventType,\n";
    sql += "  to_char(eventTime,'yyyymmddThh24MISS'),\n";
    sql += "  id1,\n";
    sql += "  id2,\n";
    sql += "  id3,\n";
    sql += "  flags,\n";
    sql += "  eventData\n";
    sql += "FROM\n";
    sql += "  event\n";
    sql += "WHERE\n";
    sql += fmt::format("  eventId>={}\n", startEventId);
    sql += "ORDER BY\n";
    sql += "  eventId;\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    //printf("GET EVENT LIST %lu  => %d\n",startEventId,rowCount);

    rowCount = std::min(rowCount, maxRecords);

    for (int i = 0; i < rowCount; i++)
    {
      auto *eventInfo = new T::EventInfo();
      eventInfo->mEventId = toInt64(PQgetvalue(res, i, 0));
      eventInfo->mType = toInt64(PQgetvalue(res, i, 1));
      std::string eventTime = PQgetvalue(res, i, 2);
      eventInfo->mEventTime = utcTimeToTimeT(eventTime);
      eventInfo->mServerTime = mStartTime;
      eventInfo->mId1 = toInt64(PQgetvalue(res, i, 3));
      eventInfo->mId2 = toInt64(PQgetvalue(res, i, 4));
      eventInfo->mId3 = toInt64(PQgetvalue(res, i, 5));
      eventInfo->mFlags = toInt64(PQgetvalue(res, i, 6));
      eventInfo->mEventData = PQgetvalue(res, i, 7);

      eventInfoList.addEventInfo(eventInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the number of stored events. */

int PostgresqlImplementation::_getEventInfoCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    count = 0;

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    count = getCount("SELECT COUNT(*) FROM event");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: inserts a content record into the database. */

int PostgresqlImplementation::_addContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    int res = addContent(contentInfo);
    if (res != 0)
      return res;

    addEvent(EventType::CONTENT_ADDED,contentInfo.mFileId,contentInfo.mMessageIndex,0,0,contentInfo.getCsv().c_str());

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: updates a content record in the database. */

int PostgresqlImplementation::_setContentInfo(T::SessionId sessionId,T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string forecastTime = utcTimeFromTimeT(contentInfo.mForecastTimeUTC);
    std::string modificationTime = utcTimeFromTimeT(contentInfo.mModificationTime);
    std::string deletionTime = utcTimeFromTimeT(contentInfo.mDeletionTime);

    std::string sql;

    sql += "UPDATE content\n";
    sql += "SET\n";
    sql += fmt::format("  fileType = {},\n", static_cast<int>(contentInfo.mFileType));
    sql += fmt::format("  filePosition = {},\n", contentInfo.mFilePosition);
    sql += fmt::format("  messageSize = {},\n", contentInfo.mMessageSize);
    sql += fmt::format("  producerId = {},\n", contentInfo.mProducerId);
    sql += fmt::format("  generationId = {},\n", contentInfo.mGenerationId);
    sql += fmt::format("  geometryId = {},\n", contentInfo.mGeometryId);
    sql += fmt::format("  parameterId = {},\n", contentInfo.mFmiParameterId);
    sql += fmt::format("  parameterName = '{}',\n", sqlText(mConnection, contentInfo.getFmiParameterName()));
    sql += fmt::format("  forecastTime = TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, forecastTime));
    sql += fmt::format("  levelId = {},\n", contentInfo.mFmiParameterLevelId);
    sql += fmt::format("  level = {},\n", contentInfo.mParameterLevel);
    sql += fmt::format("  forecastType = {},\n", contentInfo.mForecastType);
    sql += fmt::format("  foracastNumber = {},\n", contentInfo.mForecastNumber);
    sql += fmt::format("  flags = {},\n", contentInfo.mFlags);
    sql += fmt::format("  sourceId = {},\n", contentInfo.mSourceId);
    sql += fmt::format("  aggregationId = {},\n", contentInfo.mAggregationId);
    sql += fmt::format("  aggregationPeriod = {},\n", contentInfo.mAggregationPeriod);
    sql += fmt::format("  processingTypeId = {},\n", contentInfo.mProcessingTypeId);
    sql += fmt::format("  processingTypeValue1 = {:f},\n", contentInfo.mProcessingTypeValue1);
    sql += fmt::format("  processingTypeValue2 = {:f},\n", contentInfo.mProcessingTypeValue2);
    sql += fmt::format("  modificationTime = TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, modificationTime));
    sql += fmt::format("  deletionTime = TO_TIMESTAMP('{}','yyyymmddThh24MISS')\n", sqlText(mConnection, deletionTime));
    sql += "WHERE \n";
    sql += fmt::format("  fileId = {} AND messageIndex = {};\n", contentInfo.mFileId, contentInfo.mMessageIndex);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    addEvent(EventType::CONTENT_UPDATED,contentInfo.mFileId,contentInfo.mMessageIndex,0,0,"");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief PostgreSQL backend: inserts a list of content records into the database. */

int PostgresqlImplementation::_addContentList(T::SessionId sessionId,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;


    addContentListToDatabase(contentInfoList);

    T::EventInfoList eventInfoList;

    uint len = contentInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ContentInfo *info = contentInfoList.getContentInfoByIndex(t);
      //addEvent(EventType::CONTENT_ADDED,info->mFileId,info->mMessageIndex,0,0);
      eventInfoList.addEventInfo(new T::EventInfo(time(nullptr),0,EventType::CONTENT_ADDED,info->mFileId,info->mMessageIndex,0,0,info->getCsv().c_str()));
    }
    addEventInfoList(eventInfoList);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes a content record matching the given file id and message index. */

int PostgresqlImplementation::_deleteContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ContentInfo contentInfo;
    if (getContent(fileId,messageIndex,contentInfo) != Result::OK)
      return Result::UNKNOWN_CONTENT;

    int result = deleteContent(fileId,messageIndex);

    if (result == Result::OK)
      addEvent(EventType::CONTENT_DELETED,fileId,messageIndex,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes content records matching the given file id. */

int PostgresqlImplementation::_deleteContentListByFileId(T::SessionId sessionId,T::FileId fileId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::FileInfo fileInfo;
    if (getFileById(fileId,fileInfo) != Result::OK)
      return Result::UNKNOWN_FILE_ID;


    int result = deleteContentByFileId(fileId);

    if (result == Result::OK)
      addEvent(EventType::CONTENT_LIST_DELETED_BY_FILE_ID,fileId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes content records matching the given filename. */

int PostgresqlImplementation::_deleteContentListByFileName(T::SessionId sessionId,const std::string& filename)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::FileInfo fileInfo;
    getFileByName(filename,fileInfo);
    if (fileInfo.mFileId == 0)
      return Result::UNKNOWN_FILE_NAME;

    int result = deleteContentByFileId(fileInfo.mFileId);

    if (result == Result::OK)
      addEvent(EventType::CONTENT_LIST_DELETED_BY_FILE_ID,fileInfo.mFileId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes content records matching the given producer id. */

int PostgresqlImplementation::_deleteContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerById(producerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;


    int result = deleteContentByProducerId(producerId);

    if (result == Result::OK)
      addEvent(EventType::CONTENT_LIST_DELETED_BY_PRODUCER_ID,producerId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes content records matching the given producer name. */

int PostgresqlImplementation::_deleteContentListByProducerName(T::SessionId sessionId,const std::string& producerName)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerByName(producerName,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_NAME;


    int result = deleteContentByProducerId(producerInfo.mProducerId);

    if (result == Result::OK)
      addEvent(EventType::CONTENT_LIST_DELETED_BY_PRODUCER_ID,producerInfo.mProducerId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief PostgreSQL backend: deletes content records matching the given generation id. */

int PostgresqlImplementation::_deleteContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;


    int result = deleteContentByGenerationId(generationId);

    if (result == Result::OK)
      addEvent(EventType::CONTENT_LIST_DELETED_BY_GENERATION_ID,generationId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes content records matching the given generation name. */

int PostgresqlImplementation::_deleteContentListByGenerationName(T::SessionId sessionId,const std::string& generationName)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationByName(generationName,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_NAME;


    int result = deleteContentByGenerationId(generationInfo.mGenerationId);

    if (result == Result::OK)
      addEvent(EventType::CONTENT_LIST_DELETED_BY_GENERATION_ID,generationInfo.mGenerationId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes content records matching the given source id. */

int PostgresqlImplementation::_deleteContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;


    int result = deleteContentBySourceId(sourceId);

    if (result == Result::OK)
      addEvent(EventType::CONTENT_LIST_DELETED_BY_SOURCE_ID,sourceId,0,0,0,"");

    return result;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the content table for info matching the given file id and message index. */

int PostgresqlImplementation::_getContentInfo(T::SessionId sessionId,T::FileId fileId,T::MessageIndex messageIndex,T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    return getContent(fileId,messageIndex,contentInfo);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for a paged list of content records. */

int PostgresqlImplementation::_getContentList(T::SessionId sessionId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    contentInfoList.clear();

    return getContent(startFileId,startMessageIndex,maxRecords,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given file id. */

int PostgresqlImplementation::_getContentListByFileId(T::SessionId sessionId,T::FileId fileId,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    contentInfoList.clear();

    return getContentByFileId(fileId,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records whose file ids are in the given list. */

int PostgresqlImplementation::_getContentListByFileIdList(T::SessionId sessionId,std::vector<T::FileId>& fileIdList,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    contentInfoList.clear();

    for (unsigned long & it : fileIdList)
    {
      T::ContentInfoList contentList;
      getContentByFileId(it,contentList);
      contentInfoList.addContentInfoList(contentList);
    }
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given filename. */

int PostgresqlImplementation::_getContentListByFileName(T::SessionId sessionId,const std::string& filename,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::FileInfo fileInfo;
    getFileByName(filename,fileInfo);
    if (fileInfo.mFileId == 0)
      return Result::UNKNOWN_FILE_NAME;

    contentInfoList.clear();

    return getContentByFileId(fileInfo.mFileId,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given producer id. */

int PostgresqlImplementation::_getContentListByProducerId(T::SessionId sessionId,T::ProducerId producerId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerById(producerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    contentInfoList.clear();

    return getContentByProducerId(producerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given producer name. */

int PostgresqlImplementation::_getContentListByProducerName(T::SessionId sessionId,const std::string& producerName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerByName(producerName,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_NAME;

    contentInfoList.clear();

    return getContentByProducerId(producerInfo.mProducerId,startFileId,startMessageIndex,maxRecords,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given generation id. */

int PostgresqlImplementation::_getContentListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,uint /*requestFlags*/,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    contentInfoList.clear();

    return getContentByGenerationId(generationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief PostgreSQL backend: queries the database for content records matching the given generation name. */

int PostgresqlImplementation::_getContentListByGenerationName(T::SessionId sessionId,const std::string& generationName,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationByName(generationName,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_NAME;

    contentInfoList.clear();

    return getContentByGenerationId(generationInfo.mGenerationId,startFileId,startMessageIndex,maxRecords,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records by generation id and time range. */

int PostgresqlImplementation::_getContentListByGenerationIdAndTimeRange(T::SessionId sessionId,T::GenerationId generationId,const std::string& startTime,const std::string& endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    contentInfoList.clear();

    return getContentByGenerationIdAndTimeRange(generationId,startTime,endTime,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records by generation name and time range. */

int PostgresqlImplementation::_getContentListByGenerationNameAndTimeRange(T::SessionId sessionId,const std::string& generationName,const std::string& startTime,const std::string& endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationByName(generationName,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_NAME;

    contentInfoList.clear();

    return getContentByGenerationIdAndTimeRange(generationInfo.mGenerationId,startTime,endTime,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given source id. */

int PostgresqlImplementation::_getContentListBySourceId(T::SessionId sessionId,T::SourceId sourceId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    contentInfoList.clear();

    return getContentBySourceId(sourceId,startFileId,startMessageIndex,maxRecords,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given parameter. */

int PostgresqlImplementation::_getContentListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,uint /*requestFlags*/,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    contentInfoList.clear();

    if (parameterKeyType == T::ParamKeyTypeValue::FMI_NAME || parameterKeyType == T::ParamKeyTypeValue::GRIB_ID || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_ID  || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_NAME)
    {
      if (strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::GRIB_ID;
        parameterKey = parameterKey.substr(5);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_ID;
        parameterKey = parameterKey.substr(3);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NBN-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_NAME;
        parameterKey = parameterKey.substr(4);
      }
    }

    return getContentByParameterIdAndTimeRange(parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the parameter and generation id. */

int PostgresqlImplementation::_getContentListByParameterAndGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,uint /*requestFlags*/,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    contentInfoList.clear();

    if (parameterKeyType == T::ParamKeyTypeValue::FMI_NAME || parameterKeyType == T::ParamKeyTypeValue::GRIB_ID || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_ID  || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_NAME)
    {
      if (strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::GRIB_ID;
        parameterKey = parameterKey.substr(5);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_ID;
        parameterKey = parameterKey.substr(3);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NBN-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_NAME;
        parameterKey = parameterKey.substr(4);
      }
    }

    return getContentByParameterIdAndGeneration(generationInfo.mGenerationId,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the parameter and generation name. */

int PostgresqlImplementation::_getContentListByParameterAndGenerationName(T::SessionId sessionId,const std::string& generationName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,uint /*requestFlags*/,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationByName(generationName,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_NAME;

    contentInfoList.clear();

    if (parameterKeyType == T::ParamKeyTypeValue::FMI_NAME || parameterKeyType == T::ParamKeyTypeValue::GRIB_ID || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_ID  || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_NAME)
    {
      if (strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::GRIB_ID;
        parameterKey = parameterKey.substr(5);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_ID;
        parameterKey = parameterKey.substr(3);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NBN-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_NAME;
        parameterKey = parameterKey.substr(4);
      }
    }

    return getContentByParameterIdAndGeneration(generationInfo.mGenerationId,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the parameter and producer id. */

int PostgresqlImplementation::_getContentListByParameterAndProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,uint /*requestFlags*/,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerById(producerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    if (parameterKeyType == T::ParamKeyTypeValue::FMI_NAME || parameterKeyType == T::ParamKeyTypeValue::GRIB_ID || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_ID  || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_NAME)
    {
      if (strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::GRIB_ID;
        parameterKey = parameterKey.substr(5);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_ID;
        parameterKey = parameterKey.substr(3);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NBN-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_NAME;
        parameterKey = parameterKey.substr(4);
      }
    }

    contentInfoList.clear();

    return getContentByParameterIdAndProducer(producerInfo.mProducerId,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the parameter, generation id and forecast time. */

int PostgresqlImplementation::_getContentListByParameterGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel level,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& forecastTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    if (parameterKeyType == T::ParamKeyTypeValue::FMI_NAME || parameterKeyType == T::ParamKeyTypeValue::GRIB_ID || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_ID  || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_NAME)
    {
      if (strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::GRIB_ID;
        parameterKey = parameterKey.substr(5);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_ID;
        parameterKey = parameterKey.substr(3);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NBN-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_NAME;
        parameterKey = parameterKey.substr(4);
      }
    }

    contentInfoList.clear();

    std::string startTime = "19000101T000000";
    std::string endTime = "23000101T000000";

    T::ContentInfoList contentList;
    int res = getContentByParameterIdAndGeneration(generationInfo.mGenerationId,parameterKeyType,parameterKey,parameterLevelId,level,level,forecastType,forecastNumber,geometryId,startTime,endTime,contentList);

//    contentInfoList = contentList;
//#if 0
    contentList.getContentListByForecastTime(forecastTime,contentInfoList);

    // If we cannot find any forecast time, lets add at least one
    // time in order to show that there are other times available.

    if (contentInfoList.getLength() == 0  &&  contentList.getLength() > 0)
    {
      T::ContentInfo *info = contentList.getContentInfoByIndex(0);
      if (info != nullptr)
      {
        contentInfoList.addContentInfo(info->duplicate());
      }
    }
//#endif
    return res;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the parameter and producer name. */

int PostgresqlImplementation::_getContentListByParameterAndProducerName(T::SessionId sessionId,const std::string& producerName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,uint /*requestFlags*/,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerByName(producerName,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_NAME;

    if (parameterKeyType == T::ParamKeyTypeValue::FMI_NAME || parameterKeyType == T::ParamKeyTypeValue::GRIB_ID || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_ID  || parameterKeyType == T::ParamKeyTypeValue::NEWBASE_NAME)
    {
      if (strncasecmp(parameterKey.c_str(),"GRIB-",5) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::GRIB_ID;
        parameterKey = parameterKey.substr(5);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NB-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_ID;
        parameterKey = parameterKey.substr(3);
      }
      else
      if (strncasecmp(parameterKey.c_str(),"NBN-",3) == 0)
      {
        parameterKeyType = T::ParamKeyTypeValue::NEWBASE_NAME;
        parameterKey = parameterKey.substr(4);
      }
    }

    contentInfoList.clear();

    return getContentByParameterIdAndProducer(producerInfo.mProducerId,parameterKeyType,parameterKey,parameterLevelId,minLevel,maxLevel,forecastType,forecastNumber,geometryId,startTime,endTime,contentInfoList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the content level list by generation, geometry and level id. */

int PostgresqlImplementation::_getContentLevelListByGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    contentLevelList.clear();

    T::ContentInfoList contentInfoList;
    int res = getContentByGenerationId(generationInfo.mGenerationId,0,0,10000000,contentInfoList);
    contentInfoList.getContentLevelListByGenerationGeometryAndLevelId(generationInfo.mProducerId,generationId,geometryId,levelId,contentLevelList);
    return res;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the content level list by parameter, generation, geometry and level id. */

int PostgresqlImplementation::_getContentLevelListByParameterGenerationGeometryAndLevelId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::string parameterKey,T::ParamLevelId levelId,std::set<T::ParamLevel>& contentLevelList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    contentLevelList.clear();

    T::ContentInfoList contentInfoList;
    int res = getContentByGenerationId(generationInfo.mGenerationId,0,0,10000000,contentInfoList);
    contentInfoList.getContentLevelListByParameterGenerationGeometryAndLevelId(generationInfo.mProducerId,generationId,geometryId,parameterKey,levelId,contentLevelList);
    return res;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records that fail integrity validation. */

int PostgresqlImplementation::_getContentListOfInvalidIntegrity(T::SessionId /*sessionId*/,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    contentInfoList.clear();

    T::ProducerInfoList producerInfoList;
    getProducerList(producerInfoList);

    T::GenerationInfoList generationInfoList;
    getGenerationList(generationInfoList);

    T::FileInfoList fileInfoList;
    getFileList(0,10000000,fileInfoList);
    fileInfoList.sort(T::FileInfo::ComparisonMethod::fileId);

    T::ContentInfoList contentList;
    getContent(0,0,10000000,contentList);

    uint cLen = contentList.getLength();
    for (uint c=0; c<cLen; c++)
    {
      T::ContentInfo *cInfo = contentList.getContentInfoByIndex(c);
      T::ContentInfo *cError = nullptr;
      if (cInfo != nullptr)
      {
        T::FileInfo *fileInfo = fileInfoList.getFileInfoById(cInfo->mFileId);
        if (fileInfo == nullptr)
        {
          printf("**** INTEGRITY ERROR : File missing (%lu)! *****\n",cInfo->mFileId);
          cError = cInfo;
        }

        if (cError == nullptr)
        {
          T::GenerationInfo *generationInfo = generationInfoList.getGenerationInfoById(cInfo->mGenerationId);
          if (generationInfo == nullptr)
          {
            printf("**** INTEGRITY ERROR : Generation missing (%lu)! *****\n",cInfo->mGenerationId);
            cError = cInfo;
          }
        }

        if (cError == nullptr)
        {
          T::ProducerInfo *producerInfo = producerInfoList.getProducerInfoById(cInfo->mProducerId);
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





/*! \brief PostgreSQL backend: queries the database for the content geometry id list by generation id. */

int PostgresqlImplementation::_getContentGeometryIdListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<T::GeometryId>& geometryIdList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    geometryIdList.clear();

    T::ContentInfoList contentInfoList;
    int res = getContentByGenerationId(generationInfo.mGenerationId,0,0,1000000,contentInfoList);

    contentInfoList.getContentGeometryIdListByGenerationId(generationInfo.mProducerId,generationId,geometryIdList);
    return res;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the content parameter list by generation id. */

int PostgresqlImplementation::_getContentParamListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ContentInfoList& contentParamList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    contentParamList.clear();

    T::ContentInfoList contentInfoList;
    int res = getContentByGenerationId(generationInfo.mGenerationId,0,0,1000000,contentInfoList);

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
    return res;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the content parameter key list by generation id. */

int PostgresqlImplementation::_getContentParamKeyListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::set<std::string>& paramKeyList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    paramKeyList.clear();

    T::ContentInfoList contentInfoList;
    int res = getContentByGenerationId(generationInfo.mGenerationId,0,0,1000000,contentInfoList);
    contentInfoList.getContentParamKeyListByGenerationId(generationInfo.mProducerId,generationId,parameterKeyType,paramKeyList);

    return res;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the content time list by generation id. */

int PostgresqlImplementation::_getContentTimeListByGenerationId(T::SessionId sessionId,T::GenerationId generationId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    contentTimeList.clear();

    T::ContentInfoList contentInfoList;
    int res = getContentByGenerationId(generationInfo.mGenerationId,0,0,1000000,contentInfoList);
    contentInfoList.getForecastTimeListByGenerationId(generationInfo.mProducerId,generationId,contentTimeList);

    return res;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the content time list by generation and geometry id. */

int PostgresqlImplementation::_getContentTimeListByGenerationAndGeometryId(T::SessionId sessionId,T::GenerationId generationId,T::GeometryId geometryId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfo generationInfo;
    if (getGenerationById(generationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    contentTimeList.clear();

    T::ContentInfoList contentInfoList;
    int res = getContentByGenerationId(generationInfo.mGenerationId,0,0,1000000,contentInfoList);
    contentInfoList.getForecastTimeListByGenerationAndGeometry(generationInfo.mProducerId,generationId,geometryId,contentTimeList);
    return res;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the content time list by producer id. */

int PostgresqlImplementation::_getContentTimeListByProducerId(T::SessionId sessionId,T::ProducerId producerId,std::set<std::string>& contentTimeList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfo producerInfo;
    if (getProducerById(producerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    contentTimeList.clear();

    T::ContentInfoList contentInfoList;
    int res = getContentByProducerId(producerId,0,0,1000000,contentInfoList);
    contentInfoList.getForecastTimeListByProducerId(producerId,contentTimeList);

    return res;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the generation id, geometry id and forecast time list. */

int PostgresqlImplementation::_getGenerationIdGeometryIdAndForecastTimeList(T::SessionId sessionId,std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    list.clear();

    int res = getGenerationTimeAndGeometryList(list);
    return res;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the total number of content records. */

int PostgresqlImplementation::_getContentCount(T::SessionId sessionId,uint& count)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    count = 0;

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    count = getCount("SELECT COUNT(*) FROM content");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief PostgreSQL backend: queries the database for the level info list. */

int PostgresqlImplementation::_getLevelInfoList(T::SessionId sessionId,T::LevelInfoList& levelInfoList)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (!isSessionValid(sessionId))
      return Result::INVALID_SESSION;

    T::ContentInfoList contentList;
    getContent(0,0,10000000,contentList);

    levelInfoList.clear();

    contentList.getLevelInfoList(levelInfoList);
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





// *****************************************************************************************************************************************
// *****************************************************************************************************************************************
// *****************************************************************************************************************************************



/*! \brief PostgreSQL backend: executes a count SQL query and returns the result. */

uint PostgresqlImplementation::getCount(const char *sql)
{
  FUNCTION_TRACE
  try
  {
    uint count = 0;

    if (!isConnectionValid())
      return 0;

    PGresult *res = PQexec(mConnection, sql);
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);
    if (rowCount == 0)
      return 0;

    count = toInt64(PQgetvalue(res, 0, 0));

    PQclear(res);

    return count;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes the producer with the given id and optionally cascades to related data. */

int PostgresqlImplementation::deleteProducerById(T::ProducerId producerId,bool deleteGenerations,bool deleteGenerationGeometries,bool deleteFiles,bool deleteContent)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    /*
    PGresult *res = PQexec(mConnection,"BEGIN TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
    */
    if (deleteContent)
    {
      sql = fmt::format("DELETE FROM content WHERE producerId={};", producerId);
      PGresult *res = PQexec(mConnection, sql.c_str());
      if (PQresultStatus(res) != PGRES_COMMAND_OK)
      {
        //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
        //PQclear(res);
        //throw exception;
      }
      PQclear(res);
    }

    if (deleteFiles)
    {
      sql = fmt::format("DELETE FROM file WHERE producerId={};", producerId);
      PGresult *res = PQexec(mConnection, sql.c_str());
      if (PQresultStatus(res) != PGRES_COMMAND_OK)
      {
        //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
        //PQclear(res);
        //throw exception;
      }
      PQclear(res);
    }

    if (deleteGenerationGeometries)
    {
      sql = fmt::format("DELETE FROM generationGeometry WHERE producerId={};", producerId);
      PGresult *res = PQexec(mConnection, sql.c_str());
      if (PQresultStatus(res) != PGRES_COMMAND_OK)
      {
        //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
        //PQclear(res);
        //throw exception;
      }
      PQclear(res);
    }

    if (deleteGenerations)
    {
      sql = fmt::format("DELETE FROM generation WHERE producerId={};", producerId);
      PGresult *res = PQexec(mConnection, sql.c_str());
      if (PQresultStatus(res) != PGRES_COMMAND_OK)
      {
        //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
        //PQclear(res);
        //throw exception;
      }
      PQclear(res);
    }

    sql = fmt::format("DELETE FROM producer WHERE producerId={};", producerId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    /*
    res = PQexec(mConnection,"COMMIT TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
    */
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes producers matching the given source id and optionally cascades to related data. */

int PostgresqlImplementation::deleteProducerListBySourceId(T::SourceId sourceId,bool deleteGenerations,bool deleteGenerationGeometries,bool deleteFiles,bool deleteContent)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::ProducerInfoList producerInfoList;
    getProducerListBySourceId(sourceId,producerInfoList);

    uint len = producerInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::ProducerInfo *producerInfo = producerInfoList.getProducerInfoByIndex(t);
      deleteProducerById(producerInfo->mProducerId,deleteGenerations,deleteGenerationGeometries,deleteFiles,deleteContent);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the producer matching the given id. */

int PostgresqlImplementation::getProducerById(T::ProducerId producerId,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  producerId,\n";
    sql += "  name,\n";
    sql += "  title,\n";
    sql += "  description,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  producer\n";
    sql += "WHERE\n";
    sql += fmt::format("  producerId={};\n", producerId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);
    if (rowCount == 0)
      return Result::DATA_NOT_FOUND;

    for (int i = 0; i < rowCount; i++)
    {
      producerInfo.mProducerId = toInt32(PQgetvalue(res, i, 0));
      producerInfo.mName = PQgetvalue(res, i, 1);
      producerInfo.mTitle = PQgetvalue(res, i, 2);
      producerInfo.mDescription = PQgetvalue(res, i, 3);
      producerInfo.mFlags = toInt32(PQgetvalue(res, i, 4));
      producerInfo.mSourceId = toInt32(PQgetvalue(res, i, 5));
      producerInfo.mStatus = toInt32(PQgetvalue(res, i, 6));
      producerInfo.mStorageId = toInt32(PQgetvalue(res, i, 7));
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the producer matching the given name. */

int PostgresqlImplementation::getProducerByName(const std::string& producerName,T::ProducerInfo& producerInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;


    std::string sql;

    sql += "SELECT\n";
    sql += "  producerId,\n";
    sql += "  name,\n";
    sql += "  title,\n";
    sql += "  description,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  producer\n";
    sql += "WHERE\n";
    sql += fmt::format("  LOWER(name)=LOWER('{}');\n", sqlText(mConnection, producerName));

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);
    if (rowCount == 0)
      return Result::DATA_NOT_FOUND;

    for (int i = 0; i < rowCount; i++)
    {
      producerInfo.mProducerId = toInt32(PQgetvalue(res, i, 0));
      producerInfo.mName = PQgetvalue(res, i, 1);
      producerInfo.mTitle = PQgetvalue(res, i, 2);
      producerInfo.mDescription = PQgetvalue(res, i, 3);
      producerInfo.mFlags = toInt32(PQgetvalue(res, i, 4));
      producerInfo.mSourceId = toInt32(PQgetvalue(res, i, 5));
      producerInfo.mStatus = toInt32(PQgetvalue(res, i, 6));
      producerInfo.mStorageId = toInt32(PQgetvalue(res, i, 7));
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the full list of producers. */

int PostgresqlImplementation::getProducerList(T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    producerInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;


    std::string sql;

    sql += "SELECT\n";
    sql += "  producerId,\n";
    sql += "  name,\n";
    sql += "  title,\n";
    sql += "  description,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  producer;\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *producerInfo = new T::ProducerInfo();
      producerInfo->mProducerId = toInt32(PQgetvalue(res, i, 0));
      producerInfo->mName = PQgetvalue(res, i, 1);
      producerInfo->mTitle = PQgetvalue(res, i, 2);
      producerInfo->mDescription = PQgetvalue(res, i, 3);
      producerInfo->mFlags = toInt32(PQgetvalue(res, i, 4));
      producerInfo->mSourceId = toInt32(PQgetvalue(res, i, 5));
      producerInfo->mStatus = toInt32(PQgetvalue(res, i, 6));
      producerInfo->mStorageId = toInt32(PQgetvalue(res, i, 7));
      producerInfoList.addProducerInfo(producerInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for producers matching the given source id. */

int PostgresqlImplementation::getProducerListBySourceId(T::SourceId sourceId,T::ProducerInfoList& producerInfoList)
{
  FUNCTION_TRACE
  try
  {
    producerInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;


    std::string sql;

    sql += "SELECT\n";
    sql += "  producerId,\n";
    sql += "  name,\n";
    sql += "  title,\n";
    sql += "  description,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  producer\n";
    sql += "WHERE\n";
    sql += fmt::format("  sourceId={};\n", sourceId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      PQclear(res);
      exception.addParameter("sql",sql);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *producerInfo = new T::ProducerInfo();
      producerInfo->mProducerId = toInt32(PQgetvalue(res, i, 0));
      producerInfo->mName = PQgetvalue(res, i, 1);
      producerInfo->mTitle = PQgetvalue(res, i, 2);
      producerInfo->mDescription = PQgetvalue(res, i, 3);
      producerInfo->mFlags = toInt32(PQgetvalue(res, i, 4));
      producerInfo->mSourceId = toInt32(PQgetvalue(res, i, 5));
      producerInfo->mStatus = toInt32(PQgetvalue(res, i, 6));
      producerInfo->mStorageId = toInt32(PQgetvalue(res, i, 7));
      producerInfoList.addProducerInfo(producerInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the generation matching the given id. */

int PostgresqlImplementation::getGenerationById(T::GenerationId generationId,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  generationId,\n";
    sql += "  generationType,\n";
    sql += "  producerId,\n";
    sql += "  name,\n";
    sql += "  description,\n";
    sql += "  to_char(analysisTime, 'yyyymmddThh24MISS'),\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  generation\n";
    sql += "WHERE\n";
    sql += fmt::format("  generationId = {};\n", generationId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);
    if (rowCount == 0)
      return Result::DATA_NOT_FOUND;

    for (int i = 0; i < rowCount; i++)
    {
      generationInfo.mGenerationId = toInt64(PQgetvalue(res, i, 0));
      generationInfo.mGenerationType = toInt32(PQgetvalue(res, i, 1));
      generationInfo.mProducerId = toInt32(PQgetvalue(res, i, 2));
      generationInfo.mName = PQgetvalue(res, i, 3);
      generationInfo.mDescription = PQgetvalue(res, i, 4);
      generationInfo.mAnalysisTime = PQgetvalue(res, i, 5);
      generationInfo.mFlags = toInt32(PQgetvalue(res, i, 6));
      generationInfo.mSourceId = toInt32(PQgetvalue(res, i, 7));

      std::string modificationTime = PQgetvalue(res, i, 8);
      generationInfo.mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 9);
      generationInfo.mDeletionTime = utcTimeToTimeT(deletionTime);

      generationInfo.mStatus = toInt32(PQgetvalue(res, i, 10));
      generationInfo.mStorageId = toInt32(PQgetvalue(res, i, 11));
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the generation matching the given name. */

int PostgresqlImplementation::getGenerationByName(const std::string& generationName,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  generationId,\n";
    sql += "  generationType,\n";
    sql += "  producerId,\n";
    sql += "  name,\n";
    sql += "  description,\n";
    sql += "  to_char(analysisTime, 'yyyymmddThh24MISS'),\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  generation\n";
    sql += "WHERE\n";
    sql += fmt::format("  LOWER(name)=LOWER('{}');\n", sqlText(mConnection, generationName));

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);
    if (rowCount == 0)
      return Result::DATA_NOT_FOUND;

    for (int i = 0; i < rowCount; i++)
    {
      generationInfo.mGenerationId = toInt64(PQgetvalue(res, i, 0));
      generationInfo.mGenerationType = toInt32(PQgetvalue(res, i, 1));
      generationInfo.mProducerId = toInt32(PQgetvalue(res, i, 2));
      generationInfo.mName = PQgetvalue(res, i, 3);
      generationInfo.mDescription = PQgetvalue(res, i, 4);
      generationInfo.mAnalysisTime = PQgetvalue(res, i, 5);
      generationInfo.mFlags = toInt32(PQgetvalue(res, i, 6));
      generationInfo.mSourceId = toInt32(PQgetvalue(res, i, 7));

      std::string modificationTime = PQgetvalue(res, i, 8);
      generationInfo.mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 9);
      generationInfo.mDeletionTime = utcTimeToTimeT(deletionTime);

      generationInfo.mStatus = toInt32(PQgetvalue(res, i, 10));
      generationInfo.mStorageId = toInt32(PQgetvalue(res, i, 11));
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the full list of generations. */

int PostgresqlImplementation::getGenerationList(T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    generationInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  generationId,\n";
    sql += "  generationType,\n";
    sql += "  producerId,\n";
    sql += "  name,\n";
    sql += "  description,\n";
    sql += "  to_char(analysisTime, 'yyyymmddThh24MISS'),\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  generation\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *generationInfo = new T::GenerationInfo();

      generationInfo->mGenerationId = toInt64(PQgetvalue(res, i, 0));
      generationInfo->mGenerationType = toInt32(PQgetvalue(res, i, 1));
      generationInfo->mProducerId = toInt32(PQgetvalue(res, i, 2));
      generationInfo->mName = PQgetvalue(res, i, 3);
      generationInfo->mDescription = PQgetvalue(res, i, 4);
      generationInfo->mAnalysisTime = PQgetvalue(res, i, 5);
      generationInfo->mFlags = toInt32(PQgetvalue(res, i, 6));
      generationInfo->mSourceId = toInt32(PQgetvalue(res, i, 7));

      std::string modificationTime = PQgetvalue(res, i, 8);
      generationInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 9);
      generationInfo->mDeletionTime = utcTimeToTimeT(deletionTime);

      generationInfo->mStatus = toInt32(PQgetvalue(res, i, 10));
      generationInfo->mStorageId = toInt32(PQgetvalue(res, i, 11));

      generationInfoList.addGenerationInfo(generationInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for generations matching the given geometry id. */

int PostgresqlImplementation::getGenerationListByGeometryId(T::GeometryId /*geometryId*/,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    generationInfoList.clear();

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for generations matching the given producer id. */

int PostgresqlImplementation::getGenerationListByProducerId(T::ProducerId producerId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    generationInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  generationId,\n";
    sql += "  generationType,\n";
    sql += "  producerId,\n";
    sql += "  name,\n";
    sql += "  description,\n";
    sql += "  to_char(analysisTime, 'yyyymmddThh24MISS'),\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  generation\n";
    sql += "WHERE\n";
    sql += fmt::format("  producerId={};\n", producerId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *generationInfo = new T::GenerationInfo();

      generationInfo->mGenerationId = toInt64(PQgetvalue(res, i, 0));
      generationInfo->mGenerationType = toInt32(PQgetvalue(res, i, 1));
      generationInfo->mProducerId = toInt32(PQgetvalue(res, i, 2));
      generationInfo->mName = PQgetvalue(res, i, 3);
      generationInfo->mDescription = PQgetvalue(res, i, 4);
      generationInfo->mAnalysisTime = PQgetvalue(res, i, 5);
      generationInfo->mFlags = toInt32(PQgetvalue(res, i, 6));
      generationInfo->mSourceId = toInt32(PQgetvalue(res, i, 7));

      std::string modificationTime = PQgetvalue(res, i, 8);
      generationInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 9);
      generationInfo->mDeletionTime = utcTimeToTimeT(deletionTime);

      generationInfo->mStatus = toInt32(PQgetvalue(res, i, 10));
      generationInfo->mStorageId = toInt32(PQgetvalue(res, i, 11));

      generationInfoList.addGenerationInfo(generationInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for generations matching the given source id. */

int PostgresqlImplementation::getGenerationListBySourceId(T::SourceId sourceId,T::GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    generationInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  generationId,\n";
    sql += "  generationType,\n";
    sql += "  producerId,\n";
    sql += "  name,\n";
    sql += "  description,\n";
    sql += "  to_char(analysisTime, 'yyyymmddThh24MISS'),\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  generation\n";
    sql += "WHERE\n";
    sql += fmt::format("  sourceId={}\n", sourceId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *generationInfo = new T::GenerationInfo();

      generationInfo->mGenerationId = toInt64(PQgetvalue(res, i, 0));
      generationInfo->mGenerationType = toInt32(PQgetvalue(res, i, 1));
      generationInfo->mProducerId = toInt32(PQgetvalue(res, i, 2));
      generationInfo->mName = PQgetvalue(res, i, 3);
      generationInfo->mDescription = PQgetvalue(res, i, 4);
      generationInfo->mAnalysisTime = PQgetvalue(res, i, 5);
      generationInfo->mFlags = toInt32(PQgetvalue(res, i, 6));
      generationInfo->mSourceId = toInt32(PQgetvalue(res, i, 7));

      std::string modificationTime = PQgetvalue(res, i, 8);
      generationInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 9);
      generationInfo->mDeletionTime = utcTimeToTimeT(deletionTime);

      generationInfo->mStatus = toInt32(PQgetvalue(res, i, 10));
      generationInfo->mStorageId = toInt32(PQgetvalue(res, i, 11));

      generationInfoList.addGenerationInfo(generationInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes the generation with the given id and optionally cascades to related data. */

int PostgresqlImplementation::deleteGenerationById(T::GenerationId generationId,bool deleteGenerationGeometries,bool deleteFiles,bool deleteContent)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;
/*
    PGresult *res = PQexec(mConnection,"BEGIN TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      throw exception;
    }
    PQclear(res);
*/
    if (deleteContent)
    {
      sql = fmt::format("DELETE FROM content WHERE generationId = {};", generationId);
      PGresult *res = PQexec(mConnection, sql.c_str());
      if (PQresultStatus(res) != PGRES_COMMAND_OK)
      {
        //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
        //PQclear(res);
        //throw exception;
      }
      PQclear(res);
    }

    if (deleteFiles)
    {
      sql = fmt::format("DELETE FROM file WHERE generationId = {};", generationId);
      PGresult *res = PQexec(mConnection, sql.c_str());
      if (PQresultStatus(res) != PGRES_COMMAND_OK)
      {
        //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
        //PQclear(res);
        //throw exception;
      }
      PQclear(res);
    }

    if (deleteGenerationGeometries)
    {
      sql = fmt::format("DELETE FROM generationGeometry WHERE generationId = {};", generationId);
      PGresult *res = PQexec(mConnection, sql.c_str());
      if (PQresultStatus(res) != PGRES_COMMAND_OK)
      {
        //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
        //PQclear(res);
        //throw exception;
      }
      PQclear(res);
    }

    sql = fmt::format("DELETE FROM generation WHERE generationId = {};", generationId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);
/*
    res = PQexec(mConnection,"COMMIT TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
*/
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: inserts a file record into the database. */

int PostgresqlImplementation::addFile(T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;
/*
    T::ProducerInfo producerInfo;
    if (getProducerById(fileInfo.mProducerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo generationInfo;
    if (getGenerationById(fileInfo.mGenerationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    if (producerInfo.mProducerId != generationInfo.mProducerId)
      return Result::PRODUCER_AND_GENERATION_DO_NOT_MATCH;

    T::FileInfo fInfo;
    if (getFileByName(fileInfo.mName,fInfo) == Result::OK)
      return Result::FILE_NAME_ALREADY_REGISTERED;

*/
    std::string sql;

    std::string modificationTime = utcTimeFromTimeT(fileInfo.mModificationTime);
    std::string deletionTime = utcTimeFromTimeT(fileInfo.mDeletionTime);

    sql += "INSERT INTO file\n";
    sql += "(\n";
    sql += "  fileId,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  protocol,\n";
    sql += "  serverType,\n";
    sql += "  server,\n";
    sql += "  fileType,\n";
    sql += "  fileName,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  storageId,\n";
    sql += "  modificationTime,\n";
    sql += "  deletionTime,\n";
    sql += "  fileSize,\n";
    sql += "  status\n";
    sql += ")\n";
    sql += "VALUES \n";
    sql += "(\n";
    sql += "  DEFAULT,\n";
    sql += fmt::format("  {},\n", fileInfo.mProducerId);
    sql += fmt::format("  {},\n", fileInfo.mGenerationId);
    sql += fmt::format("  {},\n", fileInfo.mProtocol);
    sql += fmt::format("  {},\n", fileInfo.mServerType);
    sql += fmt::format("  '{}',\n", sqlText(mConnection, fileInfo.mServer));
    sql += fmt::format("  {},\n", static_cast<int>(fileInfo.mFileType));
    sql += fmt::format("  '{}',\n", sqlText(mConnection, fileInfo.mName));
    sql += fmt::format("  {},\n", fileInfo.mFlags);
    sql += fmt::format("  {},\n", fileInfo.mSourceId);
    sql += fmt::format("  {},\n", fileInfo.mStorageId);
    sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, modificationTime));
    sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, deletionTime));
    sql += fmt::format("  {},\n", fileInfo.mSize);
    sql += fmt::format("  {}\n", static_cast<int>(fileInfo.mStatus));
    sql += ");\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    int result = getFileByName(fileInfo.mName,fileInfo);
    if (result != Result::OK)
      return result;

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: inserts a list of file records into the database. */

int PostgresqlImplementation::addFileList(T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;
/*
    T::ProducerInfo producerInfo;
    if (getProducerById(fileInfo.mProducerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo generationInfo;
    if (getGenerationById(fileInfo.mGenerationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    if (producerInfo.mProducerId != generationInfo.mProducerId)
      return Result::PRODUCER_AND_GENERATION_DO_NOT_MATCH;

    T::FileInfo fInfo;
    if (getFileByName(fileInfo.mName,fInfo) == Result::OK)
      return Result::FILE_NAME_ALREADY_REGISTERED;

*/
    uint len = fileInfoList.getLength();
    uint c = 0;


    /*
    PGresult *res = PQexec(mConnection,"BEGIN TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
    */

    // The ids are taken from the serial sequence of the column, as in addFile() (DEFAULT): ids
    // of MAX(fileId)+1.. would give the ids of a just deleted run with the highest ids again,
    // and caches keyed by the file id would return the deleted files' data.
    std::vector<T::FileId> fileIds;
    if (len > 0)
    {
      // Older versions gave the list inserts explicit ids without advancing the sequence: it
      // is first moved past MAX(fileId), but never lowered. nextval()-1 is the last value the
      // sequence has given out, also when it has not been called yet (0 for a new sequence,
      // which with an empty table restarts it at 1).
      PGresult *seqRes = PQexec(mConnection,
          "SELECT setval(s,GREATEST(v,1),v >= 1) FROM "
          "(SELECT s,GREATEST((SELECT MAX(fileId) FROM file),nextval(s)-1) AS v FROM "
          "(SELECT pg_get_serial_sequence('file','fileid')::regclass AS s) AS a) AS b;");
      if (PQresultStatus(seqRes) != PGRES_TUPLES_OK)
      {
        Fmi::Exception exception(BCP,errorMessage(mConnection,seqRes));
        if (PQresultStatus(seqRes) == PGRES_FATAL_ERROR)
          closeConnection();
        PQclear(seqRes);
        throw exception;
      }
      PQclear(seqRes);

      PGresult *res = PQexec(mConnection,fmt::format("SELECT nextval(pg_get_serial_sequence('file','fileid')) FROM generate_series(1,{});",len).c_str());
      if (PQresultStatus(res) != PGRES_TUPLES_OK)
      {
        Fmi::Exception exception(BCP,errorMessage(mConnection,res));
        if (PQresultStatus(res) == PGRES_FATAL_ERROR)
          closeConnection();
        PQclear(res);
        throw exception;
      }

      int rowCount = PQntuples(res);
      for (int t=0; t<rowCount; t++)
        fileIds.push_back(toInt64(PQgetvalue(res,t,0)));

      PQclear(res);

      if (fileIds.size() != len)
        throw Fmi::Exception(BCP,"Cannot get the file ids from the sequence!");
    }


    std::string sql;

    sql += "INSERT INTO file\n";
    sql += "(\n";
    sql += "  fileId,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  protocol,\n";
    sql += "  serverType,\n";
    sql += "  server,\n";
    sql += "  fileType,\n";
    sql += "  fileName,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  storageId,\n";
    sql += "  modificationTime,\n";
    sql += "  deletionTime,\n";
    sql += "  fileSize,\n";
    sql += "  status\n";
    sql += ")\n";
    sql += "VALUES \n";

    const std::size_t pp = sql.size();
    while (c < len)
    {
      T::FileInfo *fileInfo  = fileInfoList.getFileInfoByIndex(c);
      fileInfo->mFileId = fileIds[c];

      std::string modificationTime = utcTimeFromTimeT(fileInfo->mModificationTime);
      std::string deletionTime = utcTimeFromTimeT(fileInfo->mDeletionTime);

      sql += "(\n";
      sql += fmt::format("  {},\n", fileInfo->mFileId);
      sql += fmt::format("  {},\n", fileInfo->mProducerId);
      sql += fmt::format("  {},\n", fileInfo->mGenerationId);
      sql += fmt::format("  {},\n", fileInfo->mProtocol);
      sql += fmt::format("  {},\n", fileInfo->mServerType);
      sql += fmt::format("  '{}',\n", sqlText(mConnection, fileInfo->mServer));
      sql += fmt::format("  {},\n", static_cast<int>(fileInfo->mFileType));
      sql += fmt::format("  '{}',\n", sqlText(mConnection, fileInfo->mName));
      sql += fmt::format("  {},\n", fileInfo->mFlags);
      sql += fmt::format("  {},\n", fileInfo->mSourceId);
      sql += fmt::format("  {},\n", fileInfo->mStorageId);
      sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, modificationTime));
      sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, deletionTime));
      sql += fmt::format("  {},\n", fileInfo->mSize);
      sql += fmt::format("  {}\n", static_cast<int>(fileInfo->mStatus));
      sql += ")\n";

      if (sql.size() > 990000 || (c+1) == len)
      {
        PGresult *res = PQexec(mConnection, sql.c_str());
        if (PQresultStatus(res) != PGRES_COMMAND_OK)
        {
          if (PQresultStatus(res) == PGRES_FATAL_ERROR)
            closeConnection();

          /*
          Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
          exception.addParameter("sql",sql);
          PQclear(res);
          throw exception;
          */
        }
        PQclear(res);
        sql.resize(pp);
      }
      else
      {
        sql += ",\n";
      }
      c++;
    }


    /*
    res = PQexec(mConnection,"COMMIT TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
    */

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes generations matching the given producer id and optionally cascades to related data. */

int PostgresqlImplementation::deleteGenerationListByProducerId(T::ProducerId producerId,bool deleteGenerationGeometries,bool deleteFiles,bool deleteContent)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfoList generationInfoList;
    getGenerationListByProducerId(producerId,generationInfoList);

    uint len = generationInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::GenerationInfo *generationInfo = generationInfoList.getGenerationInfoByIndex(t);
      deleteGenerationById(generationInfo->mGenerationId,deleteGenerationGeometries,deleteFiles,deleteContent);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes generations matching the given source id and optionally cascades to related data. */

int PostgresqlImplementation::deleteGenerationListBySourceId(T::SourceId sourceId,bool deleteGenerationGeometries,bool deleteFiles,bool deleteContent)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::GenerationInfoList generationInfoList;
    getGenerationListBySourceId(sourceId,generationInfoList);

    uint len = generationInfoList.getLength();
    for (uint t=0; t<len; t++)
    {
      T::GenerationInfo *generationInfo = generationInfoList.getGenerationInfoByIndex(t);
      deleteGenerationById(generationInfo->mGenerationId,deleteGenerationGeometries,deleteFiles,deleteContent);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes the file with the given id and optionally its content. */

int PostgresqlImplementation::deleteFileById(T::FileId fileId,bool deleteContent)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    /*
    PGresult *res = PQexec(mConnection,"BEGIN TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
    */

    if (deleteContent)
    {
      sql = fmt::format("DELETE FROM content WHERE fileId = {};", fileId);
      PGresult *res = PQexec(mConnection, sql.c_str());
      if (PQresultStatus(res) != PGRES_COMMAND_OK)
      {
        //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
        //PQclear(res);
        //throw exception;
      }
      PQclear(res);
    }

    sql = fmt::format("DELETE FROM file WHERE fileId = {};", fileId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    /*
    res = PQexec(mConnection,"COMMIT TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      throw exception;
    }
    PQclear(res);
    */

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes files matching the given generation id and optionally their content. */

int PostgresqlImplementation::deleteFileListByGenerationId(T::GenerationId generationId,bool deleteContent)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    /*
    PGresult *res = PQexec(mConnection,"BEGIN TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
    */

    if (deleteContent)
    {
      sql = fmt::format("DELETE FROM content WHERE generationId = {};", generationId);
      PGresult *res = PQexec(mConnection, sql.c_str());
      if (PQresultStatus(res) != PGRES_COMMAND_OK)
      {
        //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
        //PQclear(res);
        //throw exception;
      }
      PQclear(res);
    }

    sql = fmt::format("DELETE FROM file WHERE generationId = {};", generationId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    /*
    res = PQexec(mConnection,"COMMIT TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
    */

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes files matching the given list of generation ids and optionally their content. */

int PostgresqlImplementation::deleteFileListByGenerationIdList(const std::set<T::GenerationId>& generationIdList,bool deleteContent)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    for (auto it = generationIdList.begin(); it != generationIdList.begin(); ++it)
      deleteFileListByGenerationId(*it,deleteContent);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes files matching the given producer id and optionally their content. */

int PostgresqlImplementation::deleteFileListByProducerId(T::ProducerId producerId,bool deleteContent)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    /*
    PGresult *res = PQexec(mConnection,"BEGIN TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
    */

    if (deleteContent)
    {
      sql = fmt::format("DELETE FROM content WHERE producerId={};", producerId);
      PGresult *res = PQexec(mConnection, sql.c_str());
      if (PQresultStatus(res) != PGRES_COMMAND_OK)
      {
        //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
        //exception.addParameter("sql",sql);
        //PQclear(res);
        //throw exception;
      }
      PQclear(res);
    }

    sql = fmt::format("DELETE FROM file WHERE producerId={};", producerId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //exception.addParameter("sql",sql);
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    /*
    res = PQexec(mConnection,"COMMIT TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
    */
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes files matching the given source id and optionally their content. */

int PostgresqlImplementation::deleteFileListBySourceId(T::SourceId sourceId,bool deleteContent)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    /*
    PGresult *res = PQexec(mConnection,"BEGIN TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
    */

    if (deleteContent)
    {
      sql = fmt::format("DELETE FROM content WHERE sourceId={};", sourceId);
      PGresult *res = PQexec(mConnection, sql.c_str());
      if (PQresultStatus(res) != PGRES_COMMAND_OK)
      {
        //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
        //exception.addParameter("sql",sql);
        //PQclear(res);
        //throw exception;
      }
      PQclear(res);
    }

    sql = fmt::format("DELETE FROM file WHERE sourceId={};", sourceId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //exception.addParameter("sql",sql);
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    /*
    res = PQexec(mConnection,"COMMIT TRANSACTION;");
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      PQclear(res);
      throw exception;
    }
    PQclear(res);
    */

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the file matching the given id. */

int PostgresqlImplementation::getFileById(T::FileId fileId,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  protocol,\n";
    sql += "  serverType,\n";
    sql += "  server,\n";
    sql += "  fileType,\n";
    sql += "  fileName,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  fileSize,\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  file\n";
    sql += "WHERE\n";
    sql += fmt::format("  fileId = {};\n", fileId);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);
    if (rowCount == 0)
      return Result::DATA_NOT_FOUND;

    for (int i = 0; i < rowCount; i++)
    {
      fileInfo.mFileId = toInt64(PQgetvalue(res, i, 0));
      fileInfo.mProducerId = toInt32(PQgetvalue(res, i, 1));
      fileInfo.mGenerationId = toInt64(PQgetvalue(res, i, 2));
      fileInfo.mProtocol = toInt32(PQgetvalue(res, i, 3));
      fileInfo.mServerType = toInt32(PQgetvalue(res, i, 4));
      fileInfo.mServer = PQgetvalue(res, i, 5);
      fileInfo.mFileType = toInt32(PQgetvalue(res, i, 6));
      fileInfo.mName = PQgetvalue(res, i, 7);
      fileInfo.mFlags = toInt32(PQgetvalue(res, i, 8));
      fileInfo.mSourceId = toInt32(PQgetvalue(res, i, 9));

      std::string modificationTime = PQgetvalue(res, i, 10);
      fileInfo.mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 11);
      fileInfo.mDeletionTime = utcTimeToTimeT(deletionTime);

      fileInfo.mSize = toInt64(PQgetvalue(res, i, 12));
      fileInfo.mStatus = toInt32(PQgetvalue(res, i, 13));
      fileInfo.mStorageId = toInt32(PQgetvalue(res, i, 14));
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the file matching the given name. */

int PostgresqlImplementation::getFileByName(const std::string& fileName,T::FileInfo& fileInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  protocol,\n";
    sql += "  serverType,\n";
    sql += "  server,\n";
    sql += "  fileType,\n";
    sql += "  fileName,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  fileSize,\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  file\n";
    sql += "WHERE\n";
    sql += fmt::format("  fileName='{}';\n", sqlText(mConnection, fileName));

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);
    if (rowCount == 0)
      return Result::DATA_NOT_FOUND;

    for (int i = 0; i < rowCount; i++)
    {
      fileInfo.mFileId = toInt64(PQgetvalue(res, i, 0));
      fileInfo.mProducerId = toInt32(PQgetvalue(res, i, 1));
      fileInfo.mGenerationId = toInt64(PQgetvalue(res, i, 2));
      fileInfo.mProtocol = toInt32(PQgetvalue(res, i, 3));
      fileInfo.mServerType = toInt32(PQgetvalue(res, i, 4));
      fileInfo.mServer = PQgetvalue(res, i, 5);
      fileInfo.mFileType = toInt32(PQgetvalue(res, i, 6));
      fileInfo.mName = PQgetvalue(res, i, 7);
      fileInfo.mFlags = toInt32(PQgetvalue(res, i, 8));
      fileInfo.mSourceId = toInt32(PQgetvalue(res, i, 9));

      std::string modificationTime = PQgetvalue(res, i, 10);
      fileInfo.mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 11);
      fileInfo.mDeletionTime = utcTimeToTimeT(deletionTime);

      fileInfo.mSize = toInt64(PQgetvalue(res, i, 12));
      fileInfo.mStatus = toInt32(PQgetvalue(res, i, 13));
      fileInfo.mStorageId = toInt32(PQgetvalue(res, i, 14));
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief PostgreSQL backend: queries the database for a paged list of files starting at the given id. */

int PostgresqlImplementation::getFileList(T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    fileInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  protocol,\n";
    sql += "  serverType,\n";
    sql += "  server,\n";
    sql += "  fileType,\n";
    sql += "  fileName,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  fileSize,\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  file\n";
    sql += "WHERE\n";
    sql += fmt::format("  fileId >= {}\n", startFileId);
    sql += "ORDER BY\n";
    sql += "  fileId\n";
    sql += "LIMIT\n";
    sql += fmt::format("  {}\n", maxRecords);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *fileInfo = new T::FileInfo();
      fileInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      fileInfo->mProducerId = toInt32(PQgetvalue(res, i, 1));
      fileInfo->mGenerationId = toInt64(PQgetvalue(res, i, 2));
      fileInfo->mProtocol = toInt32(PQgetvalue(res, i, 3));
      fileInfo->mServerType = toInt32(PQgetvalue(res, i, 4));
      fileInfo->mServer = PQgetvalue(res, i, 5);
      fileInfo->mFileType = toInt32(PQgetvalue(res, i, 6));
      fileInfo->mName = PQgetvalue(res, i, 7);
      fileInfo->mFlags = toInt32(PQgetvalue(res, i, 8));
      fileInfo->mSourceId = toInt32(PQgetvalue(res, i, 9));

      std::string modificationTime = PQgetvalue(res, i, 10);
      fileInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 11);
      fileInfo->mDeletionTime = utcTimeToTimeT(deletionTime);

      fileInfo->mSize = toInt64(PQgetvalue(res, i, 12));
      fileInfo->mStatus = toInt32(PQgetvalue(res, i, 13));
      fileInfo->mStorageId = toInt32(PQgetvalue(res, i, 14));
      fileInfoList.addFileInfo(fileInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for files matching the given generation id. */

int PostgresqlImplementation::getFileListByGenerationId(T::GenerationId generationId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    fileInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  protocol,\n";
    sql += "  serverType,\n";
    sql += "  server,\n";
    sql += "  fileType,\n";
    sql += "  fileName,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  fileSize,\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  file\n";
    sql += "WHERE\n";
    sql += fmt::format("  generationId = {} AND fileId >= {}\n", generationId, startFileId);
    sql += "ORDER BY\n";
    sql += "  fileId\n";
    sql += "LIMIT\n";
    sql += fmt::format("  {}\n", maxRecords);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *fileInfo = new T::FileInfo();
      fileInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      fileInfo->mProducerId = toInt32(PQgetvalue(res, i, 1));
      fileInfo->mGenerationId = toInt64(PQgetvalue(res, i, 2));
      fileInfo->mProtocol = toInt32(PQgetvalue(res, i, 3));
      fileInfo->mServerType = toInt32(PQgetvalue(res, i, 4));
      fileInfo->mServer = PQgetvalue(res, i, 5);
      fileInfo->mFileType = toInt32(PQgetvalue(res, i, 6));
      fileInfo->mName = PQgetvalue(res, i, 7);
      fileInfo->mFlags = toInt32(PQgetvalue(res, i, 8));
      fileInfo->mSourceId = toInt32(PQgetvalue(res, i, 9));

      std::string modificationTime = PQgetvalue(res, i, 10);
      fileInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 11);
      fileInfo->mDeletionTime = utcTimeToTimeT(deletionTime);

      fileInfo->mSize = toInt64(PQgetvalue(res, i, 12));
      fileInfo->mStatus = toInt32(PQgetvalue(res, i, 13));
      fileInfo->mStorageId = toInt32(PQgetvalue(res, i, 14));
      fileInfoList.addFileInfo(fileInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for files matching the given list of generation ids. */

int PostgresqlImplementation::getFileListByGenerationIdList(const std::set<T::GenerationId>& /*generationIdList*/,T::FileId /*startFileId*/,int /*maxRecords*/,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    fileInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    /*
    uint prevFileId = 0xFFFFFFFF;

    while (startFileId != prevFileId)
    {
      prevFileId = startFileId;

      redisReply *reply = static_cast<redisReply*>(redisCommand(mContext,"ZRANGEBYSCORE %sfiles %u %u LIMIT 0 10000",mTablePrefix.c_str(),startFileId,0xFFFFFFFF));
      if (reply == nullptr)
      {
        closeConnection();
        return Result::PERMANENT_STORAGE_ERROR;
      }

      if (reply->type == REDIS_REPLY_ARRAY)
      {
        if (reply->elements == 0)
        {
          freeReplyObject(reply);
          return Result::OK;
        }

        for (uint t = 0; t < reply->elements; t++)
        {
          T::FileInfo *fileInfo = new T::FileInfo();
          fileInfo->setCsv(reply->element[t]->str);

          if (fileInfo->mFileId >= startFileId)
          {
            startFileId = fileInfo->mFileId + 1;
            if (generationIdList.find(fileInfo->mGenerationId) != generationIdList.end())
              fileInfoList.addFileInfo(fileInfo);
            else
              delete fileInfo;

            if (fileInfoList.getLength() == maxRecords)
            {
              freeReplyObject(reply);
              return Result::OK;
            }
          }
          else
          {
            delete fileInfo;
          }
        }
        freeReplyObject(reply);
      }
      else
      {
        freeReplyObject(reply);
        return Result::OK;
      }
    }
    */
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for files matching the given producer id. */

int PostgresqlImplementation::getFileListByProducerId(T::ProducerId producerId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    fileInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  protocol,\n";
    sql += "  serverType,\n";
    sql += "  server,\n";
    sql += "  fileType,\n";
    sql += "  fileName,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  fileSize,\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  file\n";
    sql += "WHERE\n";
    sql += fmt::format("  producerId={} AND fileId >= {}\n", producerId, startFileId);
    sql += "ORDER BY\n";
    sql += "  fileId\n";
    sql += "LIMIT\n";
    sql += fmt::format("  {}\n", maxRecords);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *fileInfo = new T::FileInfo();
      fileInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      fileInfo->mProducerId = toInt32(PQgetvalue(res, i, 1));
      fileInfo->mGenerationId = toInt64(PQgetvalue(res, i, 2));
      fileInfo->mProtocol = toInt32(PQgetvalue(res, i, 3));
      fileInfo->mServerType = toInt32(PQgetvalue(res, i, 4));
      fileInfo->mServer = PQgetvalue(res, i, 5);
      fileInfo->mFileType = toInt32(PQgetvalue(res, i, 6));
      fileInfo->mName = PQgetvalue(res, i, 7);
      fileInfo->mFlags = toInt32(PQgetvalue(res, i, 8));
      fileInfo->mSourceId = toInt32(PQgetvalue(res, i, 9));

      std::string modificationTime = PQgetvalue(res, i, 10);
      fileInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 11);
      fileInfo->mDeletionTime = utcTimeToTimeT(deletionTime);

      fileInfo->mSize = toInt64(PQgetvalue(res, i, 12));
      fileInfo->mStatus = toInt32(PQgetvalue(res, i, 13));
      fileInfo->mStorageId = toInt32(PQgetvalue(res, i, 14));
      fileInfoList.addFileInfo(fileInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for files matching the given source id. */

int PostgresqlImplementation::getFileListBySourceId(T::SourceId sourceId,T::FileId startFileId,int maxRecords,T::FileInfoList& fileInfoList)
{
  FUNCTION_TRACE
  try
  {
    fileInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  protocol,\n";
    sql += "  serverType,\n";
    sql += "  server,\n";
    sql += "  fileType,\n";
    sql += "  fileName,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  fileSize,\n";
    sql += "  status,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  file\n";
    sql += "WHERE\n";
    sql += fmt::format("  sourceId={} AND fileId >= {}\n", sourceId, startFileId);
    sql += "ORDER BY\n";
    sql += "  fileId\n";
    sql += "LIMIT\n";
    sql += fmt::format("  {}\n", maxRecords);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *fileInfo = new T::FileInfo();
      fileInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      fileInfo->mProducerId = toInt32(PQgetvalue(res, i, 1));
      fileInfo->mGenerationId = toInt64(PQgetvalue(res, i, 2));
      fileInfo->mProtocol = toInt32(PQgetvalue(res, i, 3));
      fileInfo->mServerType = toInt32(PQgetvalue(res, i, 4));
      fileInfo->mServer = PQgetvalue(res, i, 5);
      fileInfo->mFileType = toInt32(PQgetvalue(res, i, 6));
      fileInfo->mName = PQgetvalue(res, i, 7);
      fileInfo->mFlags = toInt32(PQgetvalue(res, i, 8));
      fileInfo->mSourceId = toInt32(PQgetvalue(res, i, 9));

      std::string modificationTime = PQgetvalue(res, i, 10);
      fileInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 11);
      fileInfo->mDeletionTime = utcTimeToTimeT(deletionTime);

      fileInfo->mSize = toInt64(PQgetvalue(res, i, 12));
      fileInfo->mStatus = toInt32(PQgetvalue(res, i, 13));
      fileInfo->mStorageId = toInt32(PQgetvalue(res, i, 14));
      fileInfoList.addFileInfo(fileInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: inserts a content record into the database. */

int PostgresqlImplementation::addContent(T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;
/*
    T::ProducerInfo producerInfo;
    if (getProducerById(contentInfo.mProducerId,producerInfo) != Result::OK)
      return Result::UNKNOWN_PRODUCER_ID;

    T::GenerationInfo generationInfo;
    if (getGenerationById(contentInfo.mGenerationId,generationInfo) != Result::OK)
      return Result::UNKNOWN_GENERATION_ID;

    T::FileInfo fileInfo;
    if (getFileById(contentInfo.mFileId,fileInfo) != Result::OK)
      return Result::UNKNOWN_FILE_ID;

    if (producerInfo.mProducerId != generationInfo.mProducerId)
      return Result::PRODUCER_AND_GENERATION_DO_NOT_MATCH;

    if (producerInfo.mProducerId != fileInfo.mProducerId)
      return Result::PRODUCER_AND_FILE_DO_NOT_MATCH;

    if (generationInfo.mGenerationId != fileInfo.mGenerationId)
      return Result::GENERATION_AND_FILE_DO_NOT_MATCH;
*/
    std::string sql;

    std::string forecastTime = utcTimeFromTimeT(contentInfo.mForecastTimeUTC);
    std::string modificationTime = utcTimeFromTimeT(contentInfo.mModificationTime);
    std::string deletionTime = utcTimeFromTimeT(contentInfo.mDeletionTime);

    sql += "INSERT INTO content\n";
    sql += "(\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  forecastTime,\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  storageId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  modificationTime,\n";
    sql += "  deletionTime\n";
    sql += ")\n";
    sql += "VALUES \n";
    sql += "(\n";
    sql += fmt::format("  {},\n", contentInfo.mFileId);
    sql += fmt::format("  {},\n", contentInfo.mMessageIndex);
    sql += fmt::format("  {},\n", static_cast<int>(contentInfo.mFileType));
    sql += fmt::format("  {},\n", contentInfo.mFilePosition);
    sql += fmt::format("  {},\n", contentInfo.mMessageSize);
    sql += fmt::format("  {},\n", contentInfo.mProducerId);
    sql += fmt::format("  {},\n", contentInfo.mGenerationId);
    sql += fmt::format("  {},\n", contentInfo.mGeometryId);
    sql += fmt::format("  {},\n", contentInfo.mFmiParameterId);
    sql += fmt::format("  '{}',\n", sqlText(mConnection, contentInfo.getFmiParameterName()));
    sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, forecastTime));
    sql += fmt::format("  {},\n", contentInfo.mFmiParameterLevelId);
    sql += fmt::format("  {},\n", contentInfo.mParameterLevel);
    sql += fmt::format("  {},\n", contentInfo.mForecastType);
    sql += fmt::format("  {},\n", contentInfo.mForecastNumber);
    sql += fmt::format("  {},\n", contentInfo.mFlags);
    sql += fmt::format("  {},\n", contentInfo.mSourceId);
    sql += fmt::format("  {},\n", contentInfo.mStorageId);
    sql += fmt::format("  {},\n", contentInfo.mAggregationId);
    sql += fmt::format("  {},\n", contentInfo.mAggregationPeriod);
    sql += fmt::format("  {},\n", contentInfo.mProcessingTypeId);
    sql += fmt::format("  {:f},\n", contentInfo.mProcessingTypeValue1);
    sql += fmt::format("  {:f},\n", contentInfo.mProcessingTypeValue2);
    sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, modificationTime));
    sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS')\n", sqlText(mConnection, deletionTime));
    sql += ");\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      //exception.printError();
      PQclear(res);
      return Result::CONTENT_ADDITION_FAILED;
    }
    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief PostgreSQL backend: inserts a list of content records into the database. */

int PostgresqlImplementation::addContentListToDatabase(const T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    uint len = contentInfoList.getLength();
    uint c = 0;

    //PQexec(mConnection,"ALTER TABLE content SET UNLOGGED;");

    std::string sql;

    sql += "INSERT INTO content\n";
    sql += "(\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  forecastTime,\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  storageId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  modificationTime,\n";
    sql += "  deletionTime\n";
    sql += ")\n";
    sql += "VALUES \n";

    const std::size_t pp = sql.size();

    while (c < len)
    {
      T::ContentInfo *contentInfo = contentInfoList.getContentInfoByIndex(c);

      std::string forecastTime = utcTimeFromTimeT(contentInfo->mForecastTimeUTC);
      std::string modificationTime = utcTimeFromTimeT(contentInfo->mModificationTime);
      std::string deletionTime = utcTimeFromTimeT(contentInfo->mDeletionTime);

      sql += "(\n";
      sql += fmt::format("  {},\n", contentInfo->mFileId);
      sql += fmt::format("  {},\n", contentInfo->mMessageIndex);
      sql += fmt::format("  {},\n", static_cast<int>(contentInfo->mFileType));
      sql += fmt::format("  {},\n", contentInfo->mFilePosition);
      sql += fmt::format("  {},\n", contentInfo->mMessageSize);
      sql += fmt::format("  {},\n", contentInfo->mProducerId);
      sql += fmt::format("  {},\n", contentInfo->mGenerationId);
      sql += fmt::format("  {},\n", contentInfo->mGeometryId);
      sql += fmt::format("  {},\n", contentInfo->mFmiParameterId);
      sql += fmt::format("  '{}',\n", sqlText(mConnection, contentInfo->getFmiParameterName()));
      sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, forecastTime));
      sql += fmt::format("  {},\n", contentInfo->mFmiParameterLevelId);
      sql += fmt::format("  {},\n", contentInfo->mParameterLevel);
      sql += fmt::format("  {},\n", contentInfo->mForecastType);
      sql += fmt::format("  {},\n", contentInfo->mForecastNumber);
      sql += fmt::format("  {},\n", contentInfo->mFlags);
      sql += fmt::format("  {},\n", contentInfo->mSourceId);
      sql += fmt::format("  {},\n", contentInfo->mStorageId);
      sql += fmt::format("  {},\n", contentInfo->mAggregationId);
      sql += fmt::format("  {},\n", contentInfo->mAggregationPeriod);
      sql += fmt::format("  {},\n", contentInfo->mProcessingTypeId);
      sql += fmt::format("  {:f},\n", contentInfo->mProcessingTypeValue1);
      sql += fmt::format("  {:f},\n", contentInfo->mProcessingTypeValue2);
      sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, modificationTime));
      sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS')\n", sqlText(mConnection, deletionTime));
      sql += ")\n";

      if (sql.size() > 990000 || (c+1) == len)
      {
        PGresult *res = PQexec(mConnection, sql.c_str());
        if (PQresultStatus(res) != PGRES_COMMAND_OK)
        {
          // The message is read before a closeConnection() makes the connection null
          Fmi::Exception exception(BCP,errorMessage(mConnection,res));
          if (PQresultStatus(res) == PGRES_FATAL_ERROR)
            closeConnection();

          //exception.addParameter("sql",sql);
          exception.printError();
          PQclear(res);
          return Result::CONTENT_ADDITION_FAILED;
        }
        PQclear(res);
        sql.resize(pp);
      }
      else
      {
        sql += ",\n";
      }
      c++;
    }

    //PQexec(mConnection,"ALTER TABLE content SET LOGGED;");

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief PostgreSQL backend: deletes a content record matching the given file id and message index. */

int PostgresqlImplementation::deleteContent(T::FileId fileId,T::MessageIndex messageIndex)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql = fmt::format("DELETE FROM content WHERE fileId = {} AND messageIndex={};", fileId, messageIndex);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //exception.addParameter("sql",sql);
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes content records matching the given file id. */

int PostgresqlImplementation::deleteContentByFileId(T::FileId fileId)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql = fmt::format("DELETE FROM content WHERE fileId = {};", fileId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //exception.addParameter("sql",sql);
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes content records matching the given producer id. */

int PostgresqlImplementation::deleteContentByProducerId(T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql = fmt::format("DELETE FROM content WHERE producerId={};", producerId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //exception.addParameter("sql",sql);
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes content records matching the given generation id. */

int PostgresqlImplementation::deleteContentByGenerationId(T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql = fmt::format("DELETE FROM content WHERE generationId = {};", generationId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //exception.addParameter("sql",sql);
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes content records matching the given list of generation ids. */

int PostgresqlImplementation::deleteContentByGenerationIdList(const std::set<T::GenerationId>& generationIdList)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    for (unsigned long it : generationIdList)
    {
      deleteContentByGenerationId(it);
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: deletes content records matching the given source id. */

int PostgresqlImplementation::deleteContentBySourceId(T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql = fmt::format("DELETE FROM content WHERE sourceId={};", sourceId);
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      //Fmi::Exception exception(BCP,PQerrorMessage(mConnection));
      //exception.addParameter("sql",sql);
      //PQclear(res);
      //throw exception;
    }
    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: updates a content record in the database. */

int PostgresqlImplementation::setContent(const T::ContentInfo& /*contentInfo*/)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    /*
    //contentInfo.print(std::cout,0,0);
    UInt64  id = getContentKey(contentInfo.mFileId,contentInfo.mMessageIndex);

    redisReply *reply = static_cast<redisReply*>(redisCommand(mContext,"ZREMRANGEBYSCORE %scontent %lu %lu",mTablePrefix.c_str(),id,id));
    if (reply == nullptr)
    {
      closeConnection();
      return Result::PERMANENT_STORAGE_ERROR;
    }

    freeReplyObject(reply);

    reply = static_cast<redisReply*>(redisCommand(mContext,"ZADD %scontent %lu %s",mTablePrefix.c_str(),id,contentInfo.getCsv().c_str()));
    if (reply == nullptr)
    {
      closeConnection();
      return Result::PERMANENT_STORAGE_ERROR;
    }

    freeReplyObject(reply);
*/
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the content record matching the given file id and message index. */

int PostgresqlImplementation::getContent(T::FileId fileId,T::MessageIndex messageIndex,T::ContentInfo& contentInfo)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += fmt::format("  fileId = {} AND messageIndex={};\n", fileId, messageIndex);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);
    if (rowCount == 0)
      return Result::DATA_NOT_FOUND;

    contentInfo.mFileId = toInt64(PQgetvalue(res, 0, 0));
    contentInfo.mMessageIndex = toInt32(PQgetvalue(res, 0, 1));
    contentInfo.mFileType = toInt32(PQgetvalue(res, 0, 2));
    contentInfo.mFilePosition = toInt64(PQgetvalue(res, 0, 3));
    contentInfo.mMessageSize = toInt32(PQgetvalue(res, 0, 4));
    contentInfo.mProducerId = toInt32(PQgetvalue(res, 0, 5));
    contentInfo.mGenerationId = toInt64(PQgetvalue(res, 0, 6));
    contentInfo.mGeometryId = toInt32(PQgetvalue(res, 0, 7));
    contentInfo.mFmiParameterId = toInt32(PQgetvalue(res, 0, 8));
    contentInfo.setFmiParameterName(PQgetvalue(res, 0, 9));
    contentInfo.setForecastTime(PQgetvalue(res, 0, 10));
    contentInfo.mFmiParameterLevelId = toInt32(PQgetvalue(res, 0, 11));
    contentInfo.mParameterLevel = toInt32(PQgetvalue(res, 0, 12));
    contentInfo.mForecastType = toInt32(PQgetvalue(res, 0, 13));
    contentInfo.mForecastNumber = toInt32(PQgetvalue(res, 0, 14));
    contentInfo.mFlags = toInt32(PQgetvalue(res, 0, 15));
    contentInfo.mSourceId = toInt32(PQgetvalue(res, 0, 16));
    contentInfo.mAggregationId = toInt32(PQgetvalue(res, 0, 17));
    contentInfo.mAggregationPeriod = toInt32(PQgetvalue(res, 0, 18));
    contentInfo.mProcessingTypeId = toInt32(PQgetvalue(res, 0, 19));
    contentInfo.mProcessingTypeValue1 = toDouble(PQgetvalue(res, 0, 20));
    contentInfo.mProcessingTypeValue2 = toDouble(PQgetvalue(res, 0, 21));

    std::string modificationTime = PQgetvalue(res, 0, 22);
    contentInfo.mModificationTime = utcTimeToTimeT(modificationTime);

    std::string deletionTime = PQgetvalue(res, 0, 23);
    contentInfo.mDeletionTime = utcTimeToTimeT(deletionTime);
    contentInfo.mStorageId = toInt32(PQgetvalue(res, 0, 24));

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for a paged list of content records. */

int PostgresqlImplementation::getContent(T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  modificationTime,\n";
    sql += "  deletionTime,\n";
    sql += "  forecastTime,\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += fmt::format("  (fileId = {} AND messageIndex>={}) OR fileId > {}\n", startFileId, startMessageIndex, startFileId);
    sql += "ORDER BY\n";
    sql += "  fileId,messageIndex\n";
    sql += "LIMIT\n";
    sql += fmt::format("  {}\n", maxRecords);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *contentInfo = new T::ContentInfo();

      contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
      contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
      contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
      contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
      contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
      contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
      contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
      contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
      contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
      contentInfo->setForecastTime(PQgetvalue(res, i, 10));
      contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
      contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
      contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
      contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
      contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
      contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
      contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
      contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
      contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
      contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
      contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

      std::string modificationTime = PQgetvalue(res, i, 22);
      contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 23);
      contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
      contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 27));

      contentInfoList.addContentInfo(contentInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for the list of generation time and geometry pairs. */

int PostgresqlImplementation::getGenerationTimeAndGeometryList(std::set<std::string>& list)
{
  FUNCTION_TRACE
  try
  {
    list.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    /*
    T::FileId startFileId = 0;
    T::MessageIndex startMessageIndex = 0;
    UInt64  startId = getContentKey(startFileId,startMessageIndex);
    UInt64  prevStartId = 0xFFFFFFFFFFFFFFFF;

    while (startId != prevStartId)
    {
      prevStartId = startId;

      redisReply *reply = static_cast<redisReply*>(redisCommand(mContext,"ZRANGEBYSCORE %scontent %lu %lu LIMIT 0 10000",mTablePrefix.c_str(),startId,0xFFFFFFFFFFFFFFFF));
      if (reply == nullptr)
      {
        closeConnection();
        return Result::PERMANENT_STORAGE_ERROR;
      }

      if (reply->elements == 0)
      {
        freeReplyObject(reply);
        return Result::OK;
      }

      if (reply->type == REDIS_REPLY_ARRAY)
      {
        for (uint t = 0; t < reply->elements; t++)
        {
          T::ContentInfo contentInfo;
          contentInfo.setCsv(reply->element[t]->str);

          std::string str = fmt::format("{};{};{};{};{};{};{};",contentInfo.mSourceId,contentInfo.mGenerationId,contentInfo.mGeometryId,static_cast<int>(contentInfo.mForecastType),static_cast<int>(contentInfo.mForecastNumber),contentInfo.mForecastTime,contentInfo.mModificationTime);

          if (list.find(str) == list.end())
            list.insert(str);

          startFileId = contentInfo.mFileId;
          startMessageIndex = contentInfo.mMessageIndex + 1;
        }
        freeReplyObject(reply);
      }
      else
      {
        freeReplyObject(reply);
        return Result::OK;
      }
      startId = getContentKey(startFileId,startMessageIndex);
    }
    */
    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given generation id. */

int PostgresqlImplementation::getContentByGenerationId(T::GenerationId generationId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += fmt::format("  generationId = {} AND ((fileId = {} AND messageIndex>={}) OR fileId > {})\n", generationId, startFileId, startMessageIndex, startFileId);
    sql += "ORDER BY\n";
    sql += "  fileId,messageIndex\n";
    sql += "LIMIT\n";
    sql += fmt::format("  {}\n", maxRecords);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *contentInfo = new T::ContentInfo();

      contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
      contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
      contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
      contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
      contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
      contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
      contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
      contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
      contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
      contentInfo->setForecastTime(PQgetvalue(res, i, 10));
      contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
      contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
      contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
      contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
      contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
      contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
      contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
      contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
      contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
      contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
      contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

      std::string modificationTime = PQgetvalue(res, i, 22);
      contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 23);
      contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
      contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 24));

      contentInfoList.addContentInfo(contentInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given list of generation ids. */

int PostgresqlImplementation::getContentByGenerationIdList(const std::set<T::GenerationId>& generationIdList,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += "  generationId IN (";

    const std::size_t pp = sql.size();
    for (unsigned long it : generationIdList)
    {
      if (sql.size() != pp)
        sql += ",";

      sql += fmt::format("{}", it);
    }

    sql += fmt::format(") AND ((fileId = {} AND messageIndex>={}) OR fileId > {})\n", startFileId, startMessageIndex, startFileId);

    sql += "ORDER BY\n";
    sql += "  fileId,messageIndex\n";
    sql += "LIMIT\n";
    sql += fmt::format("  {}\n", maxRecords);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *contentInfo = new T::ContentInfo();

      contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
      contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
      contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
      contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
      contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
      contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
      contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
      contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
      contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
      contentInfo->setForecastTime(PQgetvalue(res, i, 10));
      contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
      contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
      contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
      contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
      contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
      contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
      contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
      contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
      contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
      contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
      contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

      std::string modificationTime = PQgetvalue(res, i, 22);
      contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 23);
      contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
      contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 24));

      contentInfoList.addContentInfo(contentInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given parameter id. */

int PostgresqlImplementation::getContentByParameterId(T::ParamKeyType parameterKeyType,const std::string& parameterKey,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::FmiParamId paramId = 0;

    switch (parameterKeyType)
    {
      case T::ParamKeyTypeValue::FMI_ID:
        paramId = toInt32(parameterKey.c_str());
        break;

      case T::ParamKeyTypeValue::FMI_NAME:
        paramId = Identification::gridDef.getFmiParameterIdByFmiName(parameterKey);
        break;

      case T::ParamKeyTypeValue::GRIB_ID:
        paramId = Identification::gridDef.getFmiParameterIdByGribId(toInt32(parameterKey.c_str()));
        break;

      case T::ParamKeyTypeValue::NEWBASE_ID:
        paramId = Identification::gridDef.getFmiParameterIdByNewbaseId(toInt32(parameterKey.c_str()));
        break;

      case T::ParamKeyTypeValue::NEWBASE_NAME:
        paramId = Identification::gridDef.getFmiParameterIdByNewbaseName(parameterKey);
        break;

      default:
        paramId = toInt32(parameterKey.c_str());
        break;
    }


    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += fmt::format("  parameterId={};\n", paramId);


    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *contentInfo = new T::ContentInfo();

      contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
      contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
      contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
      contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
      contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
      contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
      contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
      contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
      contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
      contentInfo->setForecastTime(PQgetvalue(res, i, 10));
      contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
      contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
      contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
      contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
      contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
      contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
      contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
      contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
      contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
      contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
      contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

      std::string modificationTime = PQgetvalue(res, i, 22);
      contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 23);
      contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
      contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 24));

      contentInfoList.addContentInfo(contentInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given parameter id and time range. */

int PostgresqlImplementation::getContentByParameterIdAndTimeRange(T::ParamKeyType parameterKeyType,const std::string& parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::FmiParamId paramId = 0;

    switch (parameterKeyType)
    {
      case T::ParamKeyTypeValue::FMI_ID:
        paramId = toInt32(parameterKey.c_str());
        break;

      case T::ParamKeyTypeValue::FMI_NAME:
        paramId = Identification::gridDef.getFmiParameterIdByFmiName(parameterKey);
        break;

      case T::ParamKeyTypeValue::GRIB_ID:
        paramId = Identification::gridDef.getFmiParameterIdByGribId(toInt32(parameterKey.c_str()));
        break;

      case T::ParamKeyTypeValue::NEWBASE_ID:
        paramId = Identification::gridDef.getFmiParameterIdByNewbaseId(toInt32(parameterKey.c_str()));
        break;

      case T::ParamKeyTypeValue::NEWBASE_NAME:
        paramId = Identification::gridDef.getFmiParameterIdByNewbaseName(parameterKey);
        break;

      default:
        paramId = toInt32(parameterKey.c_str());
        break;
    }

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += fmt::format("  forecastTime >= '{}' AND forecastTime <= '{}'\n", sqlText(mConnection, startTime), sqlText(mConnection, endTime));
    sql += "AND\n";
    sql += fmt::format("  parameterId={}\n", paramId);
    // Any level of any level type matches a negative level type, as in the memory implementation
    if (parameterLevelId >= 0)
      sql += fmt::format("AND  levelId = {} AND level >= {} AND level <= {}\n", parameterLevelId, minLevel, maxLevel);

    if (geometryId > 0)
      sql += fmt::format("AND geometryId = {}\n", geometryId);

    if (forecastType > 0)
    {
      sql += fmt::format("AND forecastType = {}\n", forecastType);

      if (forecastNumber > 0)
        sql += fmt::format("AND foracastNumber = {}\n", forecastNumber);
    }

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *contentInfo = new T::ContentInfo();

      contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
      contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
      contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
      contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
      contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
      contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
      contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
      contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
      contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
      contentInfo->setForecastTime(PQgetvalue(res, i, 10));
      contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
      contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
      contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
      contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
      contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
      contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
      contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
      contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
      contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
      contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
      contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

      std::string modificationTime = PQgetvalue(res, i, 22);
      contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 23);
      contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
      contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 24));

      contentInfoList.addContentInfo(contentInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given parameter id and generation. */

int PostgresqlImplementation::getContentByParameterIdAndGeneration(T::GenerationId generationId,T::ParamKeyType parameterKeyType,const std::string& parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::FmiParamId paramId = 0;

    switch (parameterKeyType)
    {
      case T::ParamKeyTypeValue::FMI_ID:
        paramId = toInt32(parameterKey.c_str());
        break;

      case T::ParamKeyTypeValue::FMI_NAME:
        paramId = Identification::gridDef.getFmiParameterIdByFmiName(parameterKey);
        break;

      case T::ParamKeyTypeValue::GRIB_ID:
        paramId = Identification::gridDef.getFmiParameterIdByGribId(toInt32(parameterKey.c_str()));
        break;

      case T::ParamKeyTypeValue::NEWBASE_ID:
        paramId = Identification::gridDef.getFmiParameterIdByNewbaseId(toInt32(parameterKey.c_str()));
        break;

      case T::ParamKeyTypeValue::NEWBASE_NAME:
        paramId = Identification::gridDef.getFmiParameterIdByNewbaseName(parameterKey);
        break;

      default:
        paramId = toInt32(parameterKey.c_str());
        break;
    }

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += fmt::format("  to_char(forecastTime,'yyyymmddThh24MISS') >= '{}' AND to_char(forecastTime,'yyyymmddThh24MISS') <= '{}'\n", sqlText(mConnection, startTime), sqlText(mConnection, endTime));
    sql += "AND\n";
    sql += fmt::format("  generationId = {} AND parameterId={}\n", generationId, paramId);
    // Any level of any level type matches a negative level type, as in the memory implementation
    if (parameterLevelId >= 0)
      sql += fmt::format("AND  levelId = {} AND level >= {} AND level <= {}\n", parameterLevelId, minLevel, maxLevel);

    if (geometryId > 0)
      sql += fmt::format("AND geometryId = {}\n", geometryId);

    if (forecastType > 0)
    {
      sql += fmt::format("AND forecastType = {}\n", forecastType);

      if (forecastNumber > 0)
        sql += fmt::format("AND foracastNumber = {}\n", forecastNumber);
    }

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *contentInfo = new T::ContentInfo();

      contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
      contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
      contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
      contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
      contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
      contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
      contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
      contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
      contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
      contentInfo->setForecastTime(PQgetvalue(res, i, 10));
      contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
      contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
      contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
      contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
      contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
      contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
      contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
      contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
      contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
      contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
      contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

      std::string modificationTime = PQgetvalue(res, i, 22);
      contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 23);
      contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
      contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 24));

      contentInfoList.addContentInfo(contentInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief PostgreSQL backend: queries the database for content records matching the given parameter id and producer. */

int PostgresqlImplementation::getContentByParameterIdAndProducer(T::ProducerId producerId,T::ParamKeyType parameterKeyType,const std::string& parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,const std::string& startTime,const std::string& endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    T::FmiParamId paramId = 0;

    switch (parameterKeyType)
    {
      case T::ParamKeyTypeValue::FMI_ID:
        paramId = toInt32(parameterKey.c_str());
        break;

      case T::ParamKeyTypeValue::FMI_NAME:
        paramId = Identification::gridDef.getFmiParameterIdByFmiName(parameterKey);
        break;

      case T::ParamKeyTypeValue::GRIB_ID:
        paramId = Identification::gridDef.getFmiParameterIdByGribId(toInt32(parameterKey.c_str()));
        break;

      case T::ParamKeyTypeValue::NEWBASE_ID:
        paramId = Identification::gridDef.getFmiParameterIdByNewbaseId(toInt32(parameterKey.c_str()));
        break;

      case T::ParamKeyTypeValue::NEWBASE_NAME:
        paramId = Identification::gridDef.getFmiParameterIdByNewbaseName(parameterKey);
        break;

      default:
        paramId = toInt32(parameterKey.c_str());
        break;
    }

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += fmt::format("  to_char(forecastTime,'yyyymmddThh24MISS') >= '{}' AND to_char(forecastTime,'yyyymmddThh24MISS') <= '{}'\n", sqlText(mConnection, startTime), sqlText(mConnection, endTime));
    sql += "AND\n";
    sql += fmt::format("  producerId={} AND parameterId={}\n", producerId, paramId);
    // Any level of any level type matches a negative level type, as in the memory implementation
    if (parameterLevelId >= 0)
      sql += fmt::format("AND  levelId = {} AND level >= {} AND level <= {}\n", parameterLevelId, minLevel, maxLevel);

    if (geometryId > 0)
      sql += fmt::format("AND geometryId = {}\n", geometryId);

    if (forecastType > 0)
    {
      sql += fmt::format("AND forecastType = {}\n", forecastType);

      if (forecastNumber > 0)
        sql += fmt::format("AND foracastNumber = {}\n", forecastNumber);
    }

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *contentInfo = new T::ContentInfo();

      contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
      contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
      contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
      contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
      contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
      contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
      contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
      contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
      contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
      contentInfo->setForecastTime(PQgetvalue(res, i, 10));
      contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
      contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
      contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
      contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
      contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
      contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
      contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
      contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
      contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
      contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
      contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

      std::string modificationTime = PQgetvalue(res, i, 22);
      contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 23);
      contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
      contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 24));

      contentInfoList.addContentInfo(contentInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief PostgreSQL backend: queries the database for content records matching the given generation id and time range. */

int PostgresqlImplementation::getContentByGenerationIdAndTimeRange(T::GenerationId generationId,const std::string& startTime,const std::string& endTime,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += fmt::format("  generationId = {} AND forecastTime >= TO_TIMESTAMP('{}','yyyymmddThh24MISS') AND forecastTime <= TO_TIMESTAMP('{}','yyyymmddThh24MISS')\n", generationId, sqlText(mConnection, startTime), sqlText(mConnection, endTime));
    sql += "ORDER BY\n";
    sql += "  fileId,messageIndex\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *contentInfo = new T::ContentInfo();

      contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
      contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
      contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
      contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
      contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
      contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
      contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
      contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
      contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
      contentInfo->setForecastTime(PQgetvalue(res, i, 10));
      contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
      contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
      contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
      contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
      contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
      contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
      contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
      contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
      contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
      contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
      contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

      std::string modificationTime = PQgetvalue(res, i, 22);
      contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 23);
      contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
      contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 24));

      contentInfoList.addContentInfo(contentInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given forecast time list. */

int PostgresqlImplementation::getContentByForecastTimeList(std::vector<T::ForecastTime>& forecastTimeList,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    // Nothing to search ("IN ()" is not valid SQL)
    if (forecastTimeList.empty())
      return Result::OK;

    std::set<std::string> searchList;

    for (auto& it : forecastTimeList)
    {
      std::string st = fmt::format("{};{};{};{};{}",it.mGenerationId,static_cast<int>(it.mGeometryId),static_cast<int>(it.mForecastType),static_cast<int>(it.mForecastNumber),it.mForecastTime);
      if (searchList.find(st) == searchList.end())
        searchList.insert(st);
    }

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += "  generationId IN (";

    const std::size_t pp = sql.size();
    for (auto& it : forecastTimeList)
    {
      if (sql.size() != pp)
        sql += ",";

      sql += fmt::format("{}", it.mGenerationId);
    }

    sql += ")\n";
    sql += "ORDER BY\n";
    sql += "  fileId,messageIndex\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      const std::string tmp = fmt::format("{};{};{};{};{}",PQgetvalue(res, i, 6),PQgetvalue(res, i, 7),PQgetvalue(res, i, 13),PQgetvalue(res, i, 14),PQgetvalue(res, i, 10));
      if (searchList.find(tmp) != searchList.end())
      {
        auto *contentInfo = new T::ContentInfo();

        contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
        contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
        contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
        contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
        contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
        contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
        contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
        contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
        contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
        contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
        contentInfo->setForecastTime(PQgetvalue(res, i, 10));
        contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
        contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
        contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
        contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
        contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
        contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
        contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
        contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
        contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
        contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
        contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

        std::string modificationTime = PQgetvalue(res, i, 22);
        contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

        std::string deletionTime = PQgetvalue(res, i, 23);
        contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
        contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 24));

        contentInfoList.addContentInfo(contentInfo);
      }
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given producer id. */

int PostgresqlImplementation::getContentByProducerId(T::ProducerId producerId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += fmt::format("  producerId={} AND ((fileId = {} AND messageIndex>={}) OR fileId > {})\n", producerId, startFileId, startMessageIndex, startFileId);
    sql += "ORDER BY\n";
    sql += "  fileId,messageIndex\n";
    sql += "LIMIT\n";
    sql += fmt::format("  {}\n", maxRecords);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *contentInfo = new T::ContentInfo();

      contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
      contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
      contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
      contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
      contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
      contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
      contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
      contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
      contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
      contentInfo->setForecastTime(PQgetvalue(res, i, 10));
      contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
      contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
      contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
      contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
      contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
      contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
      contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
      contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
      contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
      contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
      contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

      std::string modificationTime = PQgetvalue(res, i, 22);
      contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 23);
      contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
      contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 24));

      contentInfoList.addContentInfo(contentInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given source id. */

int PostgresqlImplementation::getContentBySourceId(T::SourceId sourceId,T::FileId startFileId,T::MessageIndex startMessageIndex,int maxRecords,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += fmt::format("  sourceId={} AND ((fileId = {} AND messageIndex>={}) OR fileId > {})\n", sourceId, startFileId, startMessageIndex, startFileId);
    sql += "ORDER BY\n";
    sql += "  fileId,messageIndex\n";
    sql += "LIMIT\n";
    sql += fmt::format("  {}\n", maxRecords);

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *contentInfo = new T::ContentInfo();

      contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
      contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
      contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
      contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
      contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
      contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
      contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
      contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
      contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
      contentInfo->setForecastTime(PQgetvalue(res, i, 10));
      contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
      contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
      contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
      contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
      contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
      contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
      contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
      contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
      contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
      contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
      contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

      std::string modificationTime = PQgetvalue(res, i, 22);
      contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 23);
      contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
      contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 24));

      contentInfoList.addContentInfo(contentInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: queries the database for content records matching the given file id. */

int PostgresqlImplementation::getContentByFileId(T::FileId fileId,T::ContentInfoList& contentInfoList)
{
  FUNCTION_TRACE
  try
  {
    contentInfoList.clear();

    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    sql += "SELECT\n";
    sql += "  fileId,\n";
    sql += "  messageIndex,\n";
    sql += "  fileType,\n";
    sql += "  filePosition,\n";
    sql += "  messageSize,\n";
    sql += "  producerId,\n";
    sql += "  generationId,\n";
    sql += "  geometryId,\n";
    sql += "  parameterId,\n";
    sql += "  parameterName,\n";
    sql += "  to_char(forecastTime,'yyyymmddThh24MISS'),\n";
    sql += "  levelId,\n";
    sql += "  level,\n";
    sql += "  forecastType,\n";
    sql += "  foracastNumber,\n";
    sql += "  flags,\n";
    sql += "  sourceId,\n";
    sql += "  aggregationId,\n";
    sql += "  aggregationPeriod,\n";
    sql += "  processingTypeId,\n";
    sql += "  processingTypeValue1,\n";
    sql += "  processingTypeValue2,\n";
    sql += "  to_char(modificationTime,'yyyymmddThh24MISS'),\n";
    sql += "  to_char(deletionTime,'yyyymmddThh24MISS'),\n";
    sql += "  storageId\n";
    sql += "FROM\n";
    sql += "  content\n";
    sql += "WHERE\n";
    sql += fmt::format("  fileId = {}\n", fileId);
    sql += "ORDER BY\n";
    sql += "  fileId,messageIndex\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_TUPLES_OK)
    {
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      Fmi::Exception exception(BCP,PQresultErrorMessage(res));
      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }

    int rowCount = PQntuples(res);

    for (int i = 0; i < rowCount; i++)
    {
      auto *contentInfo = new T::ContentInfo();

      contentInfo->mFileId = toInt64(PQgetvalue(res, i, 0));
      contentInfo->mMessageIndex = toInt32(PQgetvalue(res, i, 1));
      contentInfo->mFileType = toInt32(PQgetvalue(res, i, 2));
      contentInfo->mFilePosition = toInt64(PQgetvalue(res, i, 3));
      contentInfo->mMessageSize = toInt32(PQgetvalue(res, i, 4));
      contentInfo->mProducerId = toInt32(PQgetvalue(res, i, 5));
      contentInfo->mGenerationId = toInt64(PQgetvalue(res, i, 6));
      contentInfo->mGeometryId = toInt32(PQgetvalue(res, i, 7));
      contentInfo->mFmiParameterId = toInt32(PQgetvalue(res, i, 8));
      contentInfo->setFmiParameterName(PQgetvalue(res, i, 9));
      contentInfo->setForecastTime(PQgetvalue(res, i, 10));
      contentInfo->mFmiParameterLevelId = toInt32(PQgetvalue(res, i, 11));
      contentInfo->mParameterLevel = toInt32(PQgetvalue(res, i, 12));
      contentInfo->mForecastType = toInt32(PQgetvalue(res, i, 13));
      contentInfo->mForecastNumber = toInt32(PQgetvalue(res, i, 14));
      contentInfo->mFlags = toInt32(PQgetvalue(res, i, 15));
      contentInfo->mSourceId = toInt32(PQgetvalue(res, i, 16));
      contentInfo->mAggregationId = toInt32(PQgetvalue(res, i, 17));
      contentInfo->mAggregationPeriod = toInt32(PQgetvalue(res, i, 18));
      contentInfo->mProcessingTypeId = toInt32(PQgetvalue(res, i, 19));
      contentInfo->mProcessingTypeValue1 = toDouble(PQgetvalue(res, i, 20));
      contentInfo->mProcessingTypeValue2 = toDouble(PQgetvalue(res, i, 21));

      std::string modificationTime = PQgetvalue(res, i, 22);
      contentInfo->mModificationTime = utcTimeToTimeT(modificationTime);

      std::string deletionTime = PQgetvalue(res, i, 23);
      contentInfo->mDeletionTime = utcTimeToTimeT(deletionTime);
      contentInfo->mStorageId = toInt32(PQgetvalue(res, i, 24));

      contentInfoList.addContentInfo(contentInfo);
    }

    PQclear(res);

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: inserts an event row into the database and returns the new event id. */

T::EventId PostgresqlImplementation::addEvent(uint eventType,UInt64 id1,UInt64 id2,UInt64 id3,UInt64 flags,const char *eventData)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    std::string sql;

    time_t ct = time(nullptr);
    std::string currentTime = utcTimeFromTimeT(ct);

    sql += "INSERT INTO event\n";
    sql += "(\n";
    sql += "  eventId,\n";
    sql += "  eventType,\n";
    sql += "  eventTime,\n";
    sql += "  id1,\n";
    sql += "  id2,\n";
    sql += "  id3,\n";
    sql += "  flags,\n";
    sql += "  eventData\n";
    sql += ")\n";
    sql += "VALUES \n";
    sql += "(\n";
    sql += "  DEFAULT,\n";
    sql += fmt::format("  {},\n", eventType);
    sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, currentTime));
    sql += fmt::format("  {},\n", id1);
    sql += fmt::format("  {},\n", id2);
    sql += fmt::format("  {},\n", id3);
    sql += fmt::format("  {},\n", flags);
    if (eventData[0] == '\0')
      sql += "  ''\n";
    else
      sql += fmt::format("  '{}\n'\n", sqlText(mConnection, eventData));
    sql += ");\n";

    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);

    if ((ct - mEventTruncateCheckTime) > 600)
    {
      truncateEvents();
      mEventTruncateCheckTime = ct;
      boost::this_thread::sleep(boost::posix_time::seconds(1));
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief PostgreSQL backend: inserts a list of event records into the database. */

int PostgresqlImplementation::addEventInfoList(T::EventInfoList& eventInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return Result::NO_CONNECTION_TO_PERMANENT_STORAGE;

    uint len = eventInfoList.getLength();
    if (len == 0)
      return 0;

    uint c = 0;
    time_t ct = time(nullptr);

    std::string sql;

    sql += "INSERT INTO event\n";
    sql += "(\n";
    sql += "  eventId,\n";
    sql += "  eventType,\n";
    sql += "  eventTime,\n";
    sql += "  id1,\n";
    sql += "  id2,\n";
    sql += "  id3,\n";
    sql += "  flags,\n";
    sql += "  eventData\n";
    sql += ")\n";
    sql += "VALUES \n";

    const std::size_t pp = sql.size();

    T::EventInfo *event = eventInfoList.getFirstEvent();
    while (event != nullptr)
    {
      std::string eventTime = utcTimeFromTimeT(event->mEventTime);

      sql += "(\n";
      sql += "  DEFAULT,\n";
      sql += fmt::format("  {},\n", event->mType);
      sql += fmt::format("  TO_TIMESTAMP('{}','yyyymmddThh24MISS'),\n", sqlText(mConnection, eventTime));
      sql += fmt::format("  {},\n", event->mId1);
      sql += fmt::format("  {},\n", event->mId2);
      sql += fmt::format("  {},\n", event->mId3);
      sql += fmt::format("  {},\n", event->mFlags);
      if (event->mEventData.empty())
        sql += "  ''\n";
      else
        sql += fmt::format("  '{}\n'\n", sqlText(mConnection, event->mEventData));
      sql += ")\n";

      if (sql.size() > 990000 || (c+1) == len)
      {
        PGresult *res = PQexec(mConnection, sql.c_str());
        if (PQresultStatus(res) != PGRES_COMMAND_OK)
        {
          // The message is read before a closeConnection() makes the connection null
          Fmi::Exception exception(BCP,errorMessage(mConnection,res));
          if (PQresultStatus(res) == PGRES_FATAL_ERROR)
            closeConnection();

          //exception.addParameter("sql",sql);
          //exception.printError();
          PQclear(res);
          return Result::CONTENT_ADDITION_FAILED;
        }
        PQclear(res);
        sql.resize(pp);
      }
      else
      {
        sql += ",\n";
      }
      c++;
      event = event->nextItem;
    }

    if ((ct - mEventTruncateCheckTime) > 600)
    {
      truncateEvents();
      mEventTruncateCheckTime = ct;
      boost::this_thread::sleep(boost::posix_time::seconds(1));
    }

    return Result::OK;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief PostgreSQL backend: truncates old event rows from the event table. */

void PostgresqlImplementation::truncateEvents()
{
  FUNCTION_TRACE
  try
  {
    if (!isConnectionValid())
      return;

    std::string deletionTime = utcTimeFromTimeT(time(nullptr)-1200);

    std::string sql;
    sql = fmt::format("DELETE FROM event WHERE eventTime < TO_TIMESTAMP('{}','yyyymmddThh24MISS')\n", sqlText(mConnection, deletionTime));
    PGresult *res = PQexec(mConnection, sql.c_str());
    if (PQresultStatus(res) != PGRES_COMMAND_OK)
    {
      // The message is read before a closeConnection() makes the connection null
      Fmi::Exception exception(BCP,errorMessage(mConnection,res));
      if (PQresultStatus(res) == PGRES_FATAL_ERROR)
        closeConnection();

      exception.addParameter("sql",sql);
      PQclear(res);
      throw exception;
    }
    PQclear(res);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief The epoch forms of the time based content searches: the times are passed to the string forms
           (the base class versions only throw). */

int PostgresqlImplementation::_getContentListByGenerationIdAndTimeRange(T::SessionId sessionId,T::GenerationId generationId,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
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





int PostgresqlImplementation::_getContentListByGenerationNameAndTimeRange(T::SessionId sessionId,const std::string& generationName,time_t startTime,time_t endTime,T::ContentInfoList& contentInfoList)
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





int PostgresqlImplementation::_getContentListByParameter(T::SessionId sessionId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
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





int PostgresqlImplementation::_getContentListByParameterAndGenerationId(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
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





int PostgresqlImplementation::_getContentListByParameterAndGenerationName(T::SessionId sessionId,const std::string& generationName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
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





int PostgresqlImplementation::_getContentListByParameterAndProducerId(T::SessionId sessionId,T::ProducerId producerId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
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





int PostgresqlImplementation::_getContentListByParameterAndProducerName(T::SessionId sessionId,const std::string& producerName,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel minLevel,T::ParamLevel maxLevel,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t startTime,time_t endTime,uint requestFlags,T::ContentInfoList& contentInfoList)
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





int PostgresqlImplementation::_getContentListByParameterGenerationIdAndForecastTime(T::SessionId sessionId,T::GenerationId generationId,T::ParamKeyType parameterKeyType,std::string parameterKey,T::ParamLevelId parameterLevelId,T::ParamLevel level,T::ForecastType forecastType,T::ForecastNumber forecastNumber,T::GeometryId geometryId,time_t forecastTime,T::ContentInfoList& contentInfoList)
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
