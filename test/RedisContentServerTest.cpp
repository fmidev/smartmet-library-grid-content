// Tests for the Redis content server (ContentServer::RedisImplementation) against a private
// redis-server started for each test case (see ExternalServers.h). The tests are skipped with a
// warning if redis-server is not installed.

#define BOOST_TEST_MODULE RedisContentServerTest
#include <boost/test/included/unit_test.hpp>
#include <grid-files/grid/Typedefs.h>
#include <fmt/format.h>
#include <memory>
#include <string>
#include <vector>
#include "TestCommon.h"
#include "ContentFixtures.h"
#include "ExternalServers.h"
#include "contentServer/definition/ServiceResults.h"
#include "contentServer/redis/RedisImplementation.h"
#include "../src/contentServer/definition/ContentInfoList.h"
#include "../src/contentServer/definition/ForecastTime.h"
#include "../src/contentServer/definition/EventInfoList.h"
#include "contentServer/definition/EventInfo.h"
#include "../src/contentServer/definition/FileInfo.h"
#include "../src/contentServer/definition/GenerationInfo.h"
#include "../src/contentServer/definition/GeometryInfo.h"
#include "../src/contentServer/definition/GeometryInfoList.h"
#include "../src/contentServer/definition/ProducerInfo.h"

using namespace SmartMet;
using namespace GridTest;
namespace CS = ContentServer;

namespace
{
boost::unit_test::precondition redisAvailable()
{
  return boost::unit_test::precondition(
      [](boost::unit_test::test_unit_id) -> boost::test_tools::assertion_result
      {
        if (!redisServerProgram().empty())
          return true;
        std::cerr << "WARNING: redis-server is not installed, the Redis tests are skipped\n";
        boost::test_tools::assertion_result ret(false);
        ret.message() << "redis-server is not installed";
        return ret;
      });
}

// A private Redis server and a content server using it, with one producer and generation
struct World
{
  RedisServer redis;
  CS::RedisImplementation cs;
  T::ProducerInfo producer;
  T::GenerationInfo generation;

  explicit World(bool lockEnabled = false)
  {
    BOOST_TEST_REQUIRE(redis.running(), redis.error());
    cs.init("127.0.0.1", redis.port(), "test.", lockEnabled, "");

    producer = makeProducer("P");
    BOOST_TEST_REQUIRE(cs.addProducerInfo(SESSION, producer) == 0);
    generation = makeGeneration(producer.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(cs.addGenerationInfo(SESSION, generation) == 0);
  }

  ~World() { cs.shutdown(); }

  T::FileInfo addFile(const std::string &name, int messages = 1)
  {
    T::FileInfo f = makeFile(producer.mProducerId, generation.mGenerationId, name);
    T::ContentInfoList contents;
    for (int i = 0; i < messages; i++)
      contents.addContentInfo(makeContent(4, "T-K", 1, 0, BASE_TIME + 3600 * i, i));
    BOOST_TEST_REQUIRE(cs.addFileInfoWithContentList(SESSION, f, contents) == 0);
    BOOST_TEST_REQUIRE(f.mFileId != 0U);
    return f;
  }
};
}  // namespace

BOOST_AUTO_TEST_SUITE(redis, *redisAvailable())

BOOST_AUTO_TEST_CASE(add_and_read_a_file)
{
  World w;
  T::FileInfo f = w.addFile("a.grib", 2);

  T::FileInfo info;
  BOOST_TEST_REQUIRE(w.cs.getFileInfoByName(SESSION, "a.grib", info) == 0);
  BOOST_TEST(info.mFileId == f.mFileId);

  T::ContentInfoList contents;
  BOOST_TEST_REQUIRE(w.cs.getContentListByFileId(SESSION, f.mFileId, contents) == 0);
  BOOST_TEST(contents.getLength() == 2U);
}

BOOST_AUTO_TEST_CASE(renaming_a_file_to_a_registered_name)
{
  // The new name of the file must be checked, not the old one
  World w;
  T::FileInfo a = w.addFile("a.grib");
  T::FileInfo b = w.addFile("b.grib");

  T::FileInfo renamed = b;
  renamed.mName = "a.grib";
  BOOST_TEST(w.cs.setFileInfo(SESSION, renamed) == CS::Result::FILE_NAME_ALREADY_REGISTERED);

  T::FileInfo info;
  BOOST_TEST_REQUIRE(w.cs.getFileInfoByName(SESSION, "a.grib", info) == 0);
  BOOST_TEST(info.mFileId == a.mFileId);
  BOOST_TEST_REQUIRE(w.cs.getFileInfoByName(SESSION, "b.grib", info) == 0);
  BOOST_TEST(info.mFileId == b.mFileId);

  // A rename to a free name is registered under the new name
  renamed.mName = "c.grib";
  BOOST_TEST(w.cs.setFileInfo(SESSION, renamed) == 0);
  BOOST_TEST_REQUIRE(w.cs.getFileInfoByName(SESSION, "c.grib", info) == 0);
  BOOST_TEST(info.mFileId == b.mFileId);
  BOOST_TEST(w.cs.getFileInfoByName(SESSION, "b.grib", info) != 0);
}

BOOST_AUTO_TEST_CASE(lost_connection_with_the_database_lock)
{
  // When the Redis server goes away the requests must fail, not crash the process
  World w(true);
  T::ProducerInfoList list;
  BOOST_TEST_REQUIRE(w.cs.getProducerInfoList(SESSION, list) == 0);

  w.redis.stop();
  for (int i = 0; i < 3; i++)
  {
    int result = 0;
    try
    {
      result = w.cs.getProducerInfoList(SESSION, list);
    }
    catch (...)
    {
      result = -1;
    }
    BOOST_TEST(result != 0);
  }
}

BOOST_AUTO_TEST_CASE(rejected_writes_are_errors)
{
  // Redis answers a write it refuses (out of memory, read-only replica) with an error reply,
  // which must not be reported as success
  World w;
  BOOST_TEST_REQUIRE(w.redis.command("CONFIG SET maxmemory 1") == "+OK");

  T::GenerationInfo g = makeGeneration(w.producer.mProducerId, "P:2", BASE_TIME + 3600);
  BOOST_TEST(w.cs.addGenerationInfo(SESSION, g) != 0);
  T::ProducerInfo p = makeProducer("Q");
  BOOST_TEST(w.cs.addProducerInfo(SESSION, p) != 0);

  BOOST_TEST_REQUIRE(w.redis.command("CONFIG SET maxmemory 0") == "+OK");
  T::GenerationInfo info;
  BOOST_TEST(w.cs.getGenerationInfoByName(SESSION, "P:2", info) != 0);
  T::ProducerInfo pinfo;
  BOOST_TEST(w.cs.getProducerInfoByName(SESSION, "Q", pinfo) != 0);
}

BOOST_AUTO_TEST_CASE(content_of_a_file_with_a_big_id)
{
  // A sorted set score is a double: with file ids from 2^29 on, the keys of neighbouring
  // messages share a score. Deleting or updating one message must not touch the others.
  World w;
  BOOST_TEST_REQUIRE(w.redis.command("SET test.fileCounter 536870912") == "+OK");
  T::FileInfo f = w.addFile("big.grib", 4);
  BOOST_TEST_REQUIRE(f.mFileId > 536870912U);

  BOOST_TEST_REQUIRE(w.cs.deleteContentInfo(SESSION, f.mFileId, 1) == 0);
  T::ContentInfoList contents;
  BOOST_TEST_REQUIRE(w.cs.getContentListByFileId(SESSION, f.mFileId, contents) == 0);
  BOOST_TEST(contents.getLength() == 3U);

  T::ContentInfo info;
  BOOST_TEST_REQUIRE(w.cs.getContentInfo(SESSION, f.mFileId, 2, info) == 0);
  info.mFilePosition = 777;
  BOOST_TEST_REQUIRE(w.cs.setContentInfo(SESSION, info) == 0);
  T::ContentInfoList contents2;
  BOOST_TEST_REQUIRE(w.cs.getContentListByFileId(SESSION, f.mFileId, contents2) == 0);
  BOOST_TEST(contents2.getLength() == 3U);
  T::ContentInfo info2;
  BOOST_TEST_REQUIRE(w.cs.getContentInfo(SESSION, f.mFileId, 2, info2) == 0);
  BOOST_TEST(info2.mFilePosition == 777U);
}

BOOST_AUTO_TEST_CASE(geometries_of_a_generation_with_a_big_id)
{
  // The same for the geometry keys from generation id 2^21 on
  World w;
  BOOST_TEST_REQUIRE(w.redis.command("SET test.generationCounter 2097152") == "+OK");
  T::GenerationInfo g = makeGeneration(w.producer.mProducerId, "P:2", BASE_TIME + 3600);
  BOOST_TEST_REQUIRE(w.cs.addGenerationInfo(SESSION, g) == 0);
  BOOST_TEST_REQUIRE(g.mGenerationId > 2097152U);

  for (T::ParamLevelId level : {0, 1, 2, 3})
  {
    T::GeometryInfo geom;
    geom.mProducerId = w.producer.mProducerId;
    geom.mGenerationId = g.mGenerationId;
    geom.mGeometryId = 1008;
    geom.mLevelId = level;
    geom.mSourceId = 100;
    BOOST_TEST_REQUIRE(w.cs.addGeometryInfo(SESSION, geom) == 0);
  }
  BOOST_TEST_REQUIRE(w.cs.deleteGeometryInfoById(SESSION, g.mGenerationId, 1008, 1) == 0);
  T::GeometryInfoList list;
  BOOST_TEST_REQUIRE(w.cs.getGeometryInfoListByGenerationId(SESSION, g.mGenerationId, list) == 0);
  BOOST_TEST(list.getLength() == 3U);
}

BOOST_AUTO_TEST_CASE(deleting_a_file_by_one_of_its_forecast_times)
{
  // A file with messages for two forecast times is deleted because of one of them: the file
  // and all of its content are deleted, with one FILE_DELETED event
  World w;
  T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "twotimes.grib");
  T::ContentInfoList contents;
  for (int i = 0; i < 2; i++)
  {
    auto *c = makeContent(153, "T-K", 1, 0, BASE_TIME + 3600 * i, i);
    c->mProducerId = w.producer.mProducerId;
    c->mGenerationId = w.generation.mGenerationId;
    contents.addContentInfo(c);
  }
  BOOST_TEST_REQUIRE(w.cs.addFileInfoWithContentList(SESSION, f, contents) == 0);
  T::EventInfo last;
  BOOST_TEST_REQUIRE(w.cs.getLastEventInfo(SESSION, 0, last) == 0);

  std::vector<T::ForecastTime> times(1);
  times[0].mGenerationId = w.generation.mGenerationId;
  times[0].mGeometryId = 1008;
  times[0].mForecastType = 1;
  times[0].mForecastNumber = -1;
  times[0].mForecastTime = "20260101T000000";
  BOOST_TEST_REQUIRE(w.cs.deleteFileInfoListByForecastTimeList(SESSION, times) == 0);

  T::FileInfo deleted;
  BOOST_TEST(w.cs.getFileInfoById(SESSION, f.mFileId, deleted) != 0);
  T::ContentInfoList left;
  w.cs.getContentListByFileId(SESSION, f.mFileId, left);
  BOOST_TEST(left.getLength() == 0U);
  T::ContentInfoList all;
  BOOST_TEST_REQUIRE(w.cs.getContentList(SESSION, 0, 0, 1000, all) == 0);
  BOOST_TEST(all.getLength() == 0U);

  T::EventInfoList events;
  BOOST_TEST_REQUIRE(w.cs.getEventInfoList(SESSION, 0, last.mEventId + 1, 100, events) == 0);
  std::vector<uint> types;
  for (T::EventInfo *e = events.getFirstEvent(); e != nullptr; e = e->nextItem)
    types.push_back(e->mType);
  const std::vector<uint> expected = {static_cast<uint>(CS::EventType::FILE_DELETED)};
  BOOST_TEST(types == expected, boost::test_tools::per_element());
}

BOOST_AUTO_TEST_CASE(deleting_by_generation_and_forecast_time_deletes_matching_content)
{
  World w;
  checkDeleteByGenerationAndForecastTime(w.cs, w.producer.mProducerId, w.generation.mGenerationId);
}

BOOST_AUTO_TEST_SUITE_END()
