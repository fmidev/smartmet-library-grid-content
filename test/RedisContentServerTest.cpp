// Tests for the Redis content server (ContentServer::RedisImplementation) against a private
// redis-server started for each test case (see ExternalServers.h). The tests are skipped with a
// warning if redis-server is not installed.

#define BOOST_TEST_MODULE RedisContentServerTest
#include <boost/test/included/unit_test.hpp>
#include <grid-files/grid/Typedefs.h>
#include <fmt/format.h>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <functional>
#include <set>
#include <thread>
#include <memory>
#include <string>
#include <vector>
#include "TestCommon.h"
#include "ContentFixtures.h"
#include "ExternalServers.h"
#include "contentServer/definition/ServiceResults.h"
#include "contentServer/redis/RedisImplementation.h"
#include "contentServer/cache/CacheImplementation.h"
#include "contentServer/merge/MergeImplementation.h"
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

namespace
{
// Producer P with generation P:1 and the given files of one message
void fill(CS::ServiceInterface &cs, const std::string &prefix, int files)
{
  T::ProducerInfo p;
  if (cs.getProducerInfoByName(SESSION, "P", p) != 0)
  {
    p = makeProducer("P");
    BOOST_TEST_REQUIRE(cs.addProducerInfo(SESSION, p) == 0);
  }
  T::GenerationInfo g;
  if (cs.getGenerationInfoByName(SESSION, "P:1", g) != 0)
  {
    g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(cs.addGenerationInfo(SESSION, g) == 0);
  }
  addFiles(cs, p.mProducerId, g.mGenerationId, prefix, files, {{153, "T-K"}});
}

std::set<std::string> fileNames(CS::ServiceInterface &cs)
{
  std::set<std::string> ret;
  T::FileInfoList files;
  BOOST_TEST_REQUIRE(cs.getFileInfoList(SESSION, 0, 1000000, files) == 0);
  for (uint i = 0; i < files.getLength(); i++)
    ret.insert(files.getFileInfoByIndex(i)->mName);
  return ret;
}

// A Redis content server whose connection is lost and taken again (to the secondary Redis)
// just before the events are fetched, as when another thread's request failed meanwhile
class SwitchingRedis : public CS::RedisImplementation
{
 public:
  std::function<void()> beforeEventFetch;

 protected:
  int _getEventInfoList(T::SessionId sessionId,
                        uint requestingServerId,
                        T::EventId startEventId,
                        int maxRecords,
                        T::EventInfoList &eventInfoList) override
  {
    if (beforeEventFetch)
    {
      auto action = beforeEventFetch;
      beforeEventFetch = nullptr;
      action();
    }
    return CS::RedisImplementation::_getEventInfoList(
        sessionId, requestingServerId, startEventId, maxRecords, eventInfoList);
  }
};

// A content cache over the Redis, recording its event processing and reloads
class LoggingCache : public CS::CacheImplementation
{
 public:
  explicit LoggingCache(CS::ServiceInterface &storage)
  {
    setContentSwap(false, 0, 0);
    init(SESSION, 1, &storage);
    log.clear();
  }

  std::vector<std::string> log;

  void sync()
  {
    processEvents(true);
    mContentUpdateTime = 0;
    mContentUpdateRequired = true;
    updateContent();
  }

  int reloads() const { return static_cast<int>(std::count(log.begin(), log.end(), "reload")); }

 protected:
  void reloadData() override
  {
    log.push_back("reload");
    CS::CacheImplementation::reloadData();
  }

  void processEvent(T::EventInfo &eventInfo) override
  {
    log.push_back("event");
    CS::CacheImplementation::processEvent(eventInfo);
  }
};

// A content merge over the Redis, recording its event processing and reloads
class LoggingMerge : public CS::MergeImplementation
{
 public:
  explicit LoggingMerge(CS::ServiceInterface &storage)
  {
    CS::ContentServer_sptr_vec sources = {
        CS::ContentServer_sptr(&storage, [](CS::ServiceInterface *) {})};
    init(SESSION, 1, sources);
    log.clear();
  }

  std::vector<std::string> log;

  void sync()
  {
    processEvents(true);
    mContentUpdateTime = 0;
    mContentUpdateRequired = true;
    updateContent();
  }

 protected:
  void reloadData() override
  {
    log.push_back("reload");
    CS::MergeImplementation::reloadData();
  }

  void processEvent(uint s, T::EventInfo &eventInfo) override
  {
    log.push_back("event");
    CS::MergeImplementation::processEvent(s, eventInfo);
  }
};

// A primary and a secondary Redis with their own content (the secondary has more events), and
// a content server reading the primary, or the secondary when the primary is down
struct TwoRedis
{
  RedisServer primary;
  RedisServer secondary;
  SwitchingRedis reader;

  explicit TwoRedis(bool reloadRequired, bool initReader = true)
  {
    BOOST_TEST_REQUIRE(primary.running(), primary.error());
    BOOST_TEST_REQUIRE(secondary.running(), secondary.error());
    {
      CS::RedisImplementation writer;
      writer.init("127.0.0.1", primary.port(), "test.", false, "");
      fill(writer, "primary", 3);
      writer.shutdown();
    }
    {
      CS::RedisImplementation writer;
      writer.init("127.0.0.1", secondary.port(), "test.", false, "");
      fill(writer, "secondary", 10);
      writer.shutdown();
    }
    this->reloadRequired = reloadRequired;
    if (initReader)
      initialize();
  }

  bool reloadRequired = true;

  void initialize()
  {
    reader.init("127.0.0.1", primary.port(), "test.", "127.0.0.1", secondary.port(), false,
                reloadRequired, "");
  }

  ~TwoRedis() { reader.shutdown(); }

  std::set<std::string> primaryFiles()
  {
    return {"primary_000.grib", "primary_001.grib", "primary_002.grib"};
  }

  std::set<std::string> secondaryFiles()
  {
    std::set<std::string> ret;
    for (int i = 0; i < 10; i++)
      ret.insert(fmt::format("secondary_{:03d}.grib", i));
    return ret;
  }
};

void waitForTheNextSecond()
{
  const time_t now = time(nullptr);
  while (time(nullptr) == now)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
}
}  // namespace

BOOST_AUTO_TEST_SUITE(redis_switch, *redisAvailable())

BOOST_AUTO_TEST_CASE(switch_to_the_secondary_reloads_the_cache)
{
  // The primary goes down: the content cache must drop everything it read from the primary
  // and load everything from the secondary, whose ids are its own
  TwoRedis r(true);
  LoggingCache cache(r.reader);
  cache.sync();
  BOOST_TEST_REQUIRE(fileNames(cache) == r.primaryFiles());

  waitForTheNextSecond();
  r.primary.stop();
  for (int i = 0; i < 3; i++)
    cache.sync();

  BOOST_TEST(cache.reloads() == 1);
  BOOST_TEST(fileNames(cache) == r.secondaryFiles());
}

BOOST_AUTO_TEST_CASE(switch_within_the_second_of_the_connection_reloads_the_cache)
{
  // The reconnect to the secondary happens within the same second as the first connection:
  // the start time must still change
  for (int attempt = 0; attempt < 5; attempt++)
  {
    TwoRedis r(true, false);
    waitForTheNextSecond();
    const time_t start = time(nullptr);
    r.initialize();
    LoggingCache cache(r.reader);
    cache.sync();
    BOOST_TEST_REQUIRE(fileNames(cache) == r.primaryFiles());
    T::EventInfo before;
    r.reader.getLastEventInfo(SESSION, 0, before);

    r.primary.stop();
    T::EventInfo after;
    for (int i = 0; i < 3; i++)
    {
      if (r.reader.getLastEventInfo(SESSION, 0, after) == 0)
        break;
    }
    if (time(nullptr) != start)
      continue;  // not within the second, try again

    BOOST_TEST(after.mServerTime > before.mServerTime);
    for (int i = 0; i < 3; i++)
      cache.sync();
    BOOST_TEST(cache.reloads() == 1);
    BOOST_TEST(fileNames(cache) == r.secondaryFiles());
    return;
  }
  BOOST_FAIL("the reconnect was never made within the second of the connection");
}

BOOST_AUTO_TEST_CASE(switch_during_an_event_fetch_applies_no_events_of_the_secondary)
{
  // The connection is taken to the secondary between the check of the start time and the event
  // fetch: the fetched events are the secondary's and must not be applied to the primary's data
  TwoRedis r(true);
  LoggingCache cache(r.reader);
  cache.sync();
  BOOST_TEST_REQUIRE(fileNames(cache) == r.primaryFiles());

  {
    CS::RedisImplementation writer;
    writer.init("127.0.0.1", r.primary.port(), "test.", false, "");
    fill(writer, "late", 1);
    writer.shutdown();
  }
  waitForTheNextSecond();
  r.reader.beforeEventFetch = [&]
  {
    r.primary.stop();
    T::ProducerInfoList list;
    r.reader.getProducerInfoList(SESSION, list);  // fails and closes the connection
  };
  cache.log.clear();
  for (int i = 0; i < 3; i++)
  {
    cache.sync();
    BOOST_TEST_CONTEXT("sync " << i)
    {
      const auto names = fileNames(cache);
      std::set<std::string> mixed;
      for (const auto &name : names)
        if (r.secondaryFiles().count(name) != 0)
          mixed.insert(name);
      BOOST_TEST((mixed.empty() || names == r.secondaryFiles()),
                 "the secondary's files beside the primary's");
    }
  }

  BOOST_TEST_REQUIRE(!cache.log.empty());
  BOOST_TEST(cache.log.front() == "reload", "an event of the secondary was applied before the reload");
  BOOST_TEST(cache.reloads() == 1);
  BOOST_TEST(fileNames(cache) == r.secondaryFiles());
}

BOOST_AUTO_TEST_CASE(switch_during_an_event_fetch_applies_no_events_of_the_secondary_in_a_merge)
{
  // The same for a content merge reading the Redis directly
  TwoRedis r(true);
  LoggingMerge merge(r.reader);
  merge.sync();
  BOOST_TEST_REQUIRE(fileNames(merge) == r.primaryFiles());

  {
    CS::RedisImplementation writer;
    writer.init("127.0.0.1", r.primary.port(), "test.", false, "");
    fill(writer, "late", 1);
    writer.shutdown();
  }
  waitForTheNextSecond();
  r.reader.beforeEventFetch = [&]
  {
    r.primary.stop();
    T::ProducerInfoList list;
    r.reader.getProducerInfoList(SESSION, list);  // fails and closes the connection
  };
  merge.log.clear();
  for (int i = 0; i < 3; i++)
    merge.sync();

  BOOST_TEST_REQUIRE(!merge.log.empty());
  BOOST_TEST(merge.log.front() == "reload", "an event of the secondary was applied before the reload");
  BOOST_TEST(fileNames(merge) == r.secondaryFiles());
  merge.shutdown();
}

BOOST_AUTO_TEST_CASE(switch_without_reload_required_is_not_detected)
{
  // DOCUMENTS THE CURRENT BEHAVIOUR, this is not a fix: with reloadRequired = false a switch to
  // the secondary does not change the start time, so the cache does not reload and keeps the
  // primary's records (the secondary's events may be applied over them by id).
  TwoRedis r(false);
  LoggingCache cache(r.reader);
  cache.sync();
  BOOST_TEST_REQUIRE(fileNames(cache) == r.primaryFiles());

  waitForTheNextSecond();
  r.primary.stop();
  for (int i = 0; i < 3; i++)
    cache.sync();

  BOOST_TEST(cache.reloads() == 0);
  BOOST_TEST(fileNames(cache) != r.secondaryFiles());
  for (const auto &name : r.primaryFiles())
    BOOST_TEST(fileNames(cache).count(name) == 1U, name << " of the primary is kept");
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(redis_clear, *redisAvailable())

BOOST_AUTO_TEST_CASE(clear_by_another_process_reloads_the_readers_at_once)
{
  // A Redis cleared by another process (the CLEAR event is deleted with the other events and
  // the ids start from one again) must be seen by the readers as a restart: a content cache
  // reloads at once, also when nothing is added after the clear
  World w;
  w.addFile("a.grib");
  w.addFile("b.grib");
  CS::RedisImplementation reader;
  reader.init("127.0.0.1", w.redis.port(), "test.", false, "");
  LoggingCache cache(reader);
  cache.sync();
  BOOST_TEST_REQUIRE(fileNames(cache) == (std::set<std::string>{"a.grib", "b.grib"}));
  T::EventInfo before;
  reader.getLastEventInfo(SESSION, 0, before);

  BOOST_TEST_REQUIRE(w.cs.clear(SESSION) == 0);
  T::EventInfo after;
  reader.getLastEventInfo(SESSION, 0, after);
  BOOST_TEST(after.mServerTime > before.mServerTime);

  cache.sync();
  BOOST_TEST(cache.reloads() == 1);
  BOOST_TEST(fileNames(cache).empty());

  // New content after the clear is followed
  fill(w.cs, "new", 2);
  cache.sync();
  BOOST_TEST(cache.reloads() == 1);
  BOOST_TEST(fileNames(cache) == (std::set<std::string>{"new_000.grib", "new_001.grib"}));
  reader.shutdown();
}

BOOST_AUTO_TEST_SUITE_END()

namespace
{
// Remove the last event of the Redis as if its writer had incremented the event counter but
// not added the event yet. Returns the event in CSV, to be added later.
std::string hideLastEvent(World &w)
{
  T::EventInfo last;
  BOOST_TEST_REQUIRE(w.cs.getLastEventInfo(SESSION, 0, last) == 0);
  T::EventInfoList list;
  BOOST_TEST_REQUIRE(w.cs.getEventInfoList(SESSION, 0, last.mEventId, 1, list) == 0);
  BOOST_TEST_REQUIRE(list.getLength() == 1U);
  BOOST_TEST_REQUIRE(list.getFirstEvent()->mEventData.empty());
  const std::string csv = list.getFirstEvent()->getCsv();
  BOOST_TEST_REQUIRE(csv.find(' ') == std::string::npos);
  BOOST_TEST_REQUIRE(w.redis.command(fmt::format("ZREMRANGEBYSCORE test.events {} {}",
                                                 last.mEventId, last.mEventId)) == ":1");
  return csv;
}

void showEvent(World &w, const std::string &csv)
{
  const std::string id = csv.substr(0, csv.find(';'));
  BOOST_TEST_REQUIRE(w.redis.command("ZADD test.events " + id + " " + csv) == ":1");
}
}  // namespace

BOOST_AUTO_TEST_SUITE(redis_event_window, *redisAvailable())

BOOST_AUTO_TEST_CASE(reload_between_the_event_counter_and_the_event)
{
  // A content cache (re)loads its data while a writer has incremented the event counter but
  // not added the event yet: it must not replay the whole event log, and the event must be
  // applied when it appears
  World w;
  w.addFile("a.grib");
  w.addFile("b.grib");
  T::GenerationInfo g = makeGeneration(w.producer.mProducerId, "P:2", BASE_TIME + 3600);
  BOOST_TEST_REQUIRE(w.cs.addGenerationInfo(SESSION, g) == 0);
  const std::string hidden = hideLastEvent(w);

  CS::RedisImplementation reader;
  reader.init("127.0.0.1", w.redis.port(), "test.", false, "");

  LoggingCache cache(reader);
  cache.sync();
  BOOST_TEST(cache.log.empty(), "the event log was replayed: " << cache.log.size() << " events");

  showEvent(w, hidden);
  cache.log.clear();
  cache.sync();
  BOOST_TEST(cache.log == std::vector<std::string>{"event"}, boost::test_tools::per_element());
  BOOST_TEST(cache.reloads() == 0);
  T::GenerationInfo info;
  BOOST_TEST(cache.getGenerationInfoByName(SESSION, "P:2", info) == 0);
  reader.shutdown();
}

BOOST_AUTO_TEST_CASE(merge_reload_between_the_event_counter_and_the_event)
{
  // The same for a content merge reading the Redis directly
  World w;
  w.addFile("a.grib");
  w.addFile("b.grib");
  T::GenerationInfo g = makeGeneration(w.producer.mProducerId, "P:2", BASE_TIME + 3600);
  BOOST_TEST_REQUIRE(w.cs.addGenerationInfo(SESSION, g) == 0);
  const std::string hidden = hideLastEvent(w);

  CS::RedisImplementation reader;
  reader.init("127.0.0.1", w.redis.port(), "test.", false, "");
  LoggingMerge merge(reader);
  merge.sync();
  BOOST_TEST(merge.log.empty(), "the event log was replayed: " << merge.log.size() << " events");

  showEvent(w, hidden);
  merge.log.clear();
  merge.sync();
  BOOST_TEST(merge.log == std::vector<std::string>{"event"}, boost::test_tools::per_element());
  merge.shutdown();
  reader.shutdown();
}

BOOST_AUTO_TEST_SUITE_END()
