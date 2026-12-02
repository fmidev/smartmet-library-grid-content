// Tests for the data server (DataServer::ServiceImplementation) with an in-memory content
// server and the GRIB files of the ensemble fixtures (ensemble/make_ensemble.sh).
//
// No event processing thread is started: the data server loads a file when it is first asked for.

#define BOOST_TEST_MODULE DataServerTest
#include <boost/test/included/unit_test.hpp>
#include <grid-files/grid/GridFile.h>
#include <grid-files/grid/Message.h>
#include <grid-files/identification/GridDef.h>
#include <grid-files/grid/Typedefs.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <chrono>
#include <functional>
#include <optional>
#include <thread>
#include <ctime>
#include <string>
#include "TestCommon.h"
#include "ContentFixtures.h"
#include "contentServer/cache/CacheImplementation.h"
#include "contentServer/memory/MemoryImplementation.h"
#include "contentServer/merge/MergeImplementation.h"
#include <boost/test/data/monomorphic.hpp>
#include <boost/test/data/test_case.hpp>
#include <fmt/format.h>
#include <map>
#include <memory>
#include "dataServer/definition/GridData.h"
#include "dataServer/definition/ServiceResults.h"
#include "dataServer/implementation/ServiceImplementation.h"

using namespace SmartMet;
using namespace GridTest;

namespace
{
const std::string GRIB = std::filesystem::absolute("ensemble/control.grib").string();

class TestDataServer : public DataServer::ServiceImplementation
{
 public:
  using DataServer::ServiceImplementation::fullUpdate;
  using DataServer::ServiceImplementation::getGridFile;
  using DataServer::ServiceImplementation::processEvents;
  using DataServer::ServiceImplementation::copyToLocalCache;
};

void writeFile(const std::string &name, const std::string &contents)
{
  std::filesystem::create_directories(std::filesystem::path(name).parent_path());
  std::ofstream out(name, std::ios::binary | std::ios::trunc);
  out << contents;
  BOOST_TEST_REQUIRE(out.good(), "cannot write " << name);
}

std::string readFile(const std::string &name)
{
  std::ifstream in(name, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// The contents of all files in a directory
std::multiset<std::string> directoryContents(const std::string &dir)
{
  std::multiset<std::string> ret;
  for (const auto &entry : std::filesystem::directory_iterator(dir))
    ret.insert(readFile(entry.path().string()));
  return ret;
}

// A content server that can change its content right after the whole content list has been read
class TestContentServer : public ContentServer::MemoryImplementation
{
 public:
  std::function<void()> afterContentListRead;

  // As a restart with the content loaded from a directory: a new start time and the event ids
  // starting from one again
  void restart()
  {
    mStartTime += 10;
    mEventInfoList.clear();
    mMaxEventId = 0;
  }

 protected:
  int _getContentList(T::SessionId sessionId,
                      T::FileId startFileId,
                      T::MessageIndex startMessageIndex,
                      int maxRecords,
                      T::ContentInfoList &contentInfoList) override
  {
    int result = ContentServer::MemoryImplementation::_getContentList(
        sessionId, startFileId, startMessageIndex, maxRecords, contentInfoList);
    if (result == 0 && contentInfoList.getLength() == 0 && afterContentListRead)
    {
      auto action = afterContentListRead;
      afterContentListRead = nullptr;
      action();
    }
    return result;
  }
};

enum class Messages
{
  All,
  WithBrokenMessage,  // one more message (index messageCount) registered beyond the end of the file
  WithoutLastMessage  // the last message (lastMessage, index messageCount) is not registered
};

// A content server with one file, and a data server with the given data directory

struct World
{
  struct GridDefInit
  {
    GridDefInit() { Identification::gridDef.init(CONFIG); }
  } gridDefInit;

  TestContentServer contentServer;
  TestDataServer dataServer;
  T::FileId fileId = 0;

  // The number of the registered messages that can be read
  uint messageCount = 0;
  T::ContentInfo lastMessage;

  // fileName is the name of the file in the content server
  World(const std::string &dataDir, const std::string &fileName, Messages messages = Messages::All)
  {
    contentServer.init(false, false, false, true, "/nonexistent", 0);
    dataServer.init(0, 1, "test", "", dataDir, &contentServer);

    T::ProducerInfo p = makeProducer("P");
    BOOST_TEST_REQUIRE(contentServer.addProducerInfo(SESSION, p) == 0);
    T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(contentServer.addGenerationInfo(SESSION, g) == 0);

    GRID::GridFile gridFile;
    gridFile.read(GRIB);

    T::FileInfo f = makeFile(p.mProducerId, g.mGenerationId, fileName);
    f.mFileType = gridFile.getFileType();
    f.mServerType = T::FileInfo::ServerType::Filesys;

    T::ContentInfoList contents;
    for (uint i = 0; i < gridFile.getNumberOfMessages(); i++)
    {
      GRID::Message *message = gridFile.getMessageByIndex(i);
      auto *c = new T::ContentInfo();
      c->mMessageIndex = i;
      c->mFileType = message->getMessageType();
      c->mFilePosition = message->getFilePosition();
      c->mMessageSize = message->getMessageSize();
      c->setForecastTime(message->getForecastTime());
      c->mFmiParameterId = message->getFmiParameterId();
      c->setFmiParameterName(message->getFmiParameterName());
      c->mFmiParameterLevelId = message->getFmiParameterLevelId();
      c->mParameterLevel = message->getGridParameterLevel();
      c->mForecastType = message->getForecastType();
      c->mForecastNumber = message->getForecastNumber();
      c->mGeometryId = message->getGridGeometryId();
      c->mSourceId = 100;
      if (messages == Messages::WithoutLastMessage && i > 0 && i + 1 == gridFile.getNumberOfMessages())
      {
        lastMessage = *c;
        delete c;
      }
      else
        contents.addContentInfo(c);
    }
    BOOST_TEST_REQUIRE(contents.getLength() > 0U);
    messageCount = contents.getLength();
    if (messages == Messages::WithBrokenMessage)
    {
      auto *c = new T::ContentInfo(*contents.getContentInfoByIndex(0));
      c->mMessageIndex = messageCount;
      c->mFilePosition = 1000000000;
      c->setForecastTime("20300101T000000");
      contents.addContentInfo(c);
    }
    BOOST_TEST_REQUIRE(contentServer.addFileInfoWithContentList(SESSION, f, contents) == 0);
    fileId = f.mFileId;
    lastMessage.mFileId = f.mFileId;
    lastMessage.mProducerId = p.mProducerId;
    lastMessage.mGenerationId = g.mGenerationId;
  }

  ~World()
  {
    dataServer.shutdown();
    contentServer.shutdown();
  }
};
}  // namespace

BOOST_AUTO_TEST_SUITE(data_server, *fixtures({CONFIG}))

BOOST_AUTO_TEST_CASE(grid_data_of_a_file)
{
  requireFixture(CONFIG);
  World w("", GRIB);

  T::GridData data;
  BOOST_TEST_REQUIRE(w.dataServer.getGridData(SESSION, w.fileId, 0, data) == 0);
  BOOST_TEST(data.mFileId == w.fileId);
  BOOST_TEST(data.mColumns > 0U);
  BOOST_TEST(data.mValues.size() == static_cast<std::size_t>(data.mColumns) * data.mRows);

  uint count = 0;
  BOOST_TEST_REQUIRE(w.dataServer.getGridFileCount(SESSION, count) == 0);
  BOOST_TEST(count == 1U);
}

BOOST_AUTO_TEST_CASE(access_time_follows_the_requests)
{
  // The files not accessed for a while are removed from the memory, so every request must
  // refresh the access time, also when the file has no deletion time
  requireFixture(CONFIG);
  World w("", GRIB);

  T::GridData data;
  BOOST_TEST_REQUIRE(w.dataServer.getGridData(SESSION, w.fileId, 0, data) == 0);

  GRID::GridFile_sptr file = w.dataServer.getGridFile(w.fileId);
  BOOST_TEST_REQUIRE(file.get() != nullptr);
  BOOST_TEST(file->getDeletionTime() == 0);

  file->setAccessTime(1000);
  const time_t now = time(nullptr);
  T::GridData data2;
  BOOST_TEST_REQUIRE(w.dataServer.getGridData(SESSION, w.fileId, 0, data2) == 0);
  BOOST_TEST(file->getAccessTime() >= now);
}

BOOST_AUTO_TEST_CASE(file_name_of_the_grid_data)
{
  // The file name is given as it is in the content server, i.e. without the data directory
  requireFixture(CONFIG);
  const std::string dir = std::filesystem::absolute(".").lexically_normal().parent_path().string();

  struct Case
  {
    std::string dataDir;
    std::string fileName;
  };
  for (const auto &c : {Case{"", GRIB}, Case{"/", GRIB}, Case{dir, "ensemble/control.grib"}})
  {
    BOOST_TEST_CONTEXT("data directory '" << c.dataDir << "'")
    {
      World w(c.dataDir, c.fileName);
      T::GridData data;
      BOOST_TEST_REQUIRE(w.dataServer.getGridData(SESSION, w.fileId, 0, data) == 0);
      BOOST_TEST(data.mFileName == c.fileName);
    }
  }
}

BOOST_AUTO_TEST_CASE(file_name_relative_to_the_data_directory)
{
  // A file which is not yet in the memory is loaded when it is asked for. Its name is relative
  // to the data directory, not to the current directory.
  requireFixture(CONFIG);
  // The data directory must not be "/" (which means no data directory), so it is not derived
  // from the parents of the current directory: the CI build runs in /src/test.
  const std::string dir = std::filesystem::absolute("ensemble").lexically_normal().string();
  const std::string name = "control.grib";
  BOOST_TEST_REQUIRE(std::filesystem::exists(dir + "/" + name));
  BOOST_TEST_REQUIRE(!std::filesystem::exists(name));

  World w(dir, name);
  T::GridData data;
  BOOST_TEST(w.dataServer.getGridData(SESSION, w.fileId, 0, data) == 0);
  BOOST_TEST(data.mFileName == name);
}

BOOST_AUTO_TEST_CASE(local_cache_of_a_file_replaced_by_an_older_one)
{
  // A corrected file of the same size with an older modification time (copied in with cp -p or
  // rsync -t) replaces the cached faulty file
  TempDir tmp("datacache");
  const std::string cache = tmp.name() + "/cache";
  std::filesystem::create_directories(cache);
  const std::string name = tmp.name() + "/src/x.grib";
  writeFile(name, "BAD!");

  TestDataServer server;
  server.setFileCache(true, cache.c_str());
  server.copyToLocalCache(1, name);
  BOOST_TEST_REQUIRE((directoryContents(cache) == std::multiset<std::string>{"BAD!"}));

  writeFile(name, "GOOD");
  std::filesystem::last_write_time(
      name, std::filesystem::file_time_type::clock::now() - std::chrono::hours(1));

  server.copyToLocalCache(1, name);
  BOOST_TEST((directoryContents(cache) == std::multiset<std::string>{"GOOD"}));

  // An unchanged file is not copied again
  for (const auto &entry : std::filesystem::directory_iterator(cache))
    writeFile(entry.path().string(), "COPY");
  for (const auto &entry : std::filesystem::directory_iterator(cache))
    std::filesystem::last_write_time(entry.path(), std::filesystem::last_write_time(name));
  server.copyToLocalCache(1, name);
  BOOST_TEST((directoryContents(cache) == std::multiset<std::string>{"COPY"}));
}

BOOST_AUTO_TEST_CASE(local_cache_copy_keeps_an_old_mapping_intact)
{
  // A grid file of the faulty run may still have the cached copy memory mapped with the message
  // positions of the faulty file. Copying the corrected file must not write into that mapping:
  // the copy replaces the cache file with a new file
  TempDir tmp("datacache");
  const std::string cache = tmp.name() + "/cache";
  std::filesystem::create_directories(cache);
  const std::string name = tmp.name() + "/src/x.grib";
  writeFile(name, "BAD!");

  TestDataServer server;
  server.setFileCache(true, cache.c_str());
  server.copyToLocalCache(1, name);
  BOOST_TEST_REQUIRE((directoryContents(cache) == std::multiset<std::string>{"BAD!"}));
  const std::string cached = std::filesystem::directory_iterator(cache)->path().string();

  int fd = open(cached.c_str(), O_RDONLY);
  BOOST_TEST_REQUIRE(fd >= 0);
  void *ptr = mmap(nullptr, 4, PROT_READ, MAP_SHARED, fd, 0);
  close(fd);
  BOOST_TEST_REQUIRE(ptr != MAP_FAILED);

  writeFile(name, "GOOD");
  std::filesystem::last_write_time(
      name, std::filesystem::file_time_type::clock::now() - std::chrono::hours(1));
  server.copyToLocalCache(1, name);

  BOOST_TEST((directoryContents(cache) == std::multiset<std::string>{"GOOD"}));
  BOOST_TEST(std::string(static_cast<const char *>(ptr), 4) == "BAD!");
  munmap(ptr, 4);
}

BOOST_AUTO_TEST_CASE(nonexistent_file_fails_on_first_access)
{
  // A file registered in the content server but missing from the disk is accepted by the
  // update (no stat per file), but the first request for its data fails with FILE_NOT_FOUND
  requireFixture(CONFIG);
  TempDir tmp("datamissing");
  World w("", tmp.name() + "/missing.grib");
  w.dataServer.fullUpdate();

  int result = 0;
  try
  {
    T::GridData data;
    result = w.dataServer.getGridData(SESSION, w.fileId, 0, data);
  }
  catch (...)
  {
    result = 1;
  }
  BOOST_TEST(result == DataServer::Result::FILE_NOT_FOUND);
  BOOST_TEST(w.dataServer.getGridFile(w.fileId).get() == nullptr);
}

BOOST_AUTO_TEST_CASE(file_with_a_message_position_error_gets_a_deletion_time)
{
  // A message registered beyond the end of the file (the file was mapped while it was still
  // being written) makes the whole file unusable. The file is then marked to be deleted within
  // a minute, so that it is loaded again, also when it had no deletion time.
  requireFixture(CONFIG);
  World w("", GRIB, Messages::WithBrokenMessage);

  T::GridData data;
  BOOST_TEST_REQUIRE(w.dataServer.getGridData(SESSION, w.fileId, 0, data) == 0);
  GRID::GridFile_sptr file = w.dataServer.getGridFile(w.fileId);
  BOOST_TEST_REQUIRE(file.get() != nullptr);
  BOOST_TEST(file->getDeletionTime() == 0);

  int result = 0;
  try
  {
    T::GridData broken;
    result = w.dataServer.getGridData(SESSION, w.fileId, w.messageCount, broken);
  }
  catch (...)
  {
    result = -1;
  }
  BOOST_TEST(result != 0);
  BOOST_TEST_REQUIRE(file->hasMessagePositionError());

  const time_t now = time(nullptr);
  BOOST_TEST(w.dataServer.getGridFile(w.fileId).get() == nullptr);
  BOOST_TEST(file->getDeletionTime() >= now);
  BOOST_TEST(file->getDeletionTime() <= time(nullptr) + 60);
}

BOOST_AUTO_TEST_CASE(content_added_during_a_full_update_is_not_lost)
{
  // A message registered while the full update reads the content list is not in the list. Its
  // event must still be processed after the update.
  requireFixture(CONFIG);
  World w("", GRIB, Messages::WithoutLastMessage);
  w.contentServer.afterContentListRead = [&]
  { BOOST_TEST_REQUIRE(w.contentServer.addContentInfo(SESSION, w.lastMessage) == 0); };

  w.dataServer.fullUpdate();
  BOOST_TEST(!w.contentServer.afterContentListRead);
  w.dataServer.processEvents();

  T::GridData data;
  BOOST_TEST(w.dataServer.getGridData(SESSION, w.fileId, 0, data) == 0);
  T::GridData last;
  BOOST_TEST(w.dataServer.getGridData(SESSION, w.fileId, w.messageCount, last) == 0);
  BOOST_TEST(!last.mValues.empty());
}

BOOST_AUTO_TEST_CASE(local_cache_of_files_with_similar_names)
{
  // "/" and "_" in the file name must not map two files into the same cache file
  TempDir tmp("datacache");
  const std::string cache = tmp.name() + "/cache";
  std::filesystem::create_directories(cache);
  const std::string a = tmp.name() + "/src/a/b_c";
  const std::string b = tmp.name() + "/src/a_b/c";
  writeFile(a, "AAAA");
  writeFile(b, "BBBB");

  TestDataServer server;
  server.setFileCache(true, cache.c_str());
  server.copyToLocalCache(1, a);
  server.copyToLocalCache(2, b);

  BOOST_TEST((directoryContents(cache) == std::multiset<std::string>{"AAAA", "BBBB"}));
}

BOOST_AUTO_TEST_CASE(local_cache_of_a_long_file_name)
{
  // A path longer than a file name may be (or than 1000 characters) is cached as well
  TempDir tmp("datacache");
  const std::string cache = tmp.name() + "/cache";
  std::filesystem::create_directories(cache);
  std::string name = tmp.name() + "/src";
  for (int i = 0; i < 5; i++)
    name += "/" + std::string(240, 'a' + i);
  name += "/x.grib";
  writeFile(name, "LONG");

  TestDataServer server;
  server.setFileCache(true, cache.c_str());
  server.copyToLocalCache(1, name);

  BOOST_TEST((directoryContents(cache) == std::multiset<std::string>{"LONG"}));
}

BOOST_AUTO_TEST_CASE(local_cache_of_a_rewritten_file)
{
  // A file rewritten with the same size after it was cached is copied again
  TempDir tmp("datacache");
  const std::string cache = tmp.name() + "/cache";
  std::filesystem::create_directories(cache);
  const std::string name = tmp.name() + "/src/x.grib";
  writeFile(name, "OLD!");

  TestDataServer server;
  server.setFileCache(true, cache.c_str());
  server.copyToLocalCache(1, name);
  BOOST_TEST_REQUIRE((directoryContents(cache) == std::multiset<std::string>{"OLD!"}));

  // The copy was made a minute ago, the source was rewritten now
  for (const auto &entry : std::filesystem::directory_iterator(cache))
    std::filesystem::last_write_time(
        entry.path(), std::filesystem::file_time_type::clock::now() - std::chrono::minutes(1));
  writeFile(name, "NEW!");

  server.copyToLocalCache(1, name);
  BOOST_TEST((directoryContents(cache) == std::multiset<std::string>{"NEW!"}));
}

BOOST_AUTO_TEST_CASE(rectangle_value_vector_size_is_limited)
{
  // A rectangle of more values than the configured limit is refused before any allocation
  requireFixture(CONFIG);
  World w("", GRIB);
  w.dataServer.setMaxRectangleValues(100);

  double_vec modificationParameters;
  T::ParamValue_vec values;
  BOOST_TEST(w.dataServer.getGridValueVectorByRectangle(
                 SESSION, w.fileId, 0, T::CoordinateTypeValue::GRID_COORDINATES, 10, 10, 0, 0, 1,
                 1, 0, 0, modificationParameters, values) == 0);
  BOOST_TEST(values.size() == 100U);

  values.clear();
  BOOST_TEST(w.dataServer.getGridValueVectorByRectangle(
                 SESSION, w.fileId, 0, T::CoordinateTypeValue::GRID_COORDINATES, 11, 10, 0, 0, 1,
                 1, 0, 0, modificationParameters, values) == DataServer::Result::TOO_MANY_VALUES);
  BOOST_TEST(values.empty());

  // The default limit is 10^8 values
  World w2("", GRIB);
  BOOST_TEST(w2.dataServer.getGridValueVectorByRectangle(
                 SESSION, w2.fileId, 0, T::CoordinateTypeValue::GRID_COORDINATES, 100000,
                 100000, 0, 0, 1, 1, 0, 0, modificationParameters, values) ==
             DataServer::Result::TOO_MANY_VALUES);
}

BOOST_AUTO_TEST_CASE(content_server_restart_with_new_events_is_detected)
{
  // A content server restarted while the data server stays up numbers its events from one
  // again. When it already has events, the restart is seen only from its newer start time: the
  // data server must make a full update instead of waiting for event ids above the old ones.
  requireFixture(CONFIG);
  World w("", GRIB);
  w.dataServer.fullUpdate();
  w.dataServer.processEvents();
  uint count = 0;
  BOOST_TEST_REQUIRE(w.dataServer.getGridFileCount(SESSION, count) == 0);
  BOOST_TEST_REQUIRE(count == 1U);

  w.contentServer.restart();
  T::FileInfo first;
  BOOST_TEST_REQUIRE(w.contentServer.getFileInfoById(SESSION, w.fileId, first) == 0);
  T::ContentInfoList contents;
  BOOST_TEST_REQUIRE(w.contentServer.getContentListByFileId(SESSION, w.fileId, contents) == 0);
  T::FileInfo second = first;
  second.mFileId = 0;
  second.mName = GRIB + ".second";
  T::ContentInfoList secondContents;
  for (uint i = 0; i < contents.getLength(); i++)
    secondContents.addContentInfo(new T::ContentInfo(*contents.getContentInfoByIndex(i)));
  BOOST_TEST_REQUIRE(w.contentServer.addFileInfoWithContentList(SESSION, second, secondContents) == 0);

  w.dataServer.processEvents();
  w.dataServer.processEvents();
  BOOST_TEST_REQUIRE(w.dataServer.getGridFileCount(SESSION, count) == 0);
  BOOST_TEST(count == 2U);
}

BOOST_AUTO_TEST_SUITE_END()

namespace
{
const std::vector<std::pair<T::FmiParamId, std::string>> PARAMS = {{153, "T-K"}, {139, "P-PA"}};

// A Redis-like content storage. Its events carry the start time of the process that wrote them,
// while getLastEventInfo reports the start time of the reading process (as RedisImplementation
// does). It can be switched to another Redis: other records with other ids, and a newer start
// time of the reader (RedisImplementation::setConnection with reloadRequired).
class RedisLikeStorage : public ContentServer::MemoryImplementation
{
 public:
  RedisLikeStorage()
  {
    init(false, false, false, true, "/nonexistent", 0);
    readerTime = mStartTime;
  }

  time_t readerTime = 0;
  int producerListReads = 0;

  // Events not visible yet (two Redis writers: INCR done, ZADD not yet)
  std::set<T::EventId> hiddenEvents;

  // Called once at the next event fetch, before the events are read
  std::function<void()> beforeEventFetch;

  T::EventId lastEventId() const { return mMaxEventId; }

  // Another writer process (filesys2smartmet restarted, another ingest tool) writes the next
  // events
  void writerRestart() { mStartTime += 5; }

  // The other Redis has nothing of this one: the event, producer, generation and file ids
  // continue from the given ones and may overlap with the old ones
  void switchRedis(T::EventId lastEventId, T::FileId lastFileId)
  {
    mFileInfoListByName.clear();
    mFileInfoList.clear();
    mProducerInfoList.clear();
    mGenerationInfoList.clear();
    mGeometryInfoList.clear();
    mEventInfoList.clear();
    for (int t = CONTENT_LIST_COUNT - 1; t >= 0; t--)
      mContentInfoList[t].clear();
    mMaxEventId = lastEventId;
    mMaxFileId = lastFileId;
    mMaxProducerId = 0;
    mMaxGenerationId = 0;
    readerTime += 10;
  }

 protected:
  int _getLastEventInfo(T::SessionId sessionId, uint requestingServerId, T::EventInfo &eventInfo) override
  {
    int result = ContentServer::MemoryImplementation::_getLastEventInfo(sessionId, requestingServerId, eventInfo);
    eventInfo.mServerTime = readerTime;
    return result;
  }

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
    T::EventInfoList all;
    int result = ContentServer::MemoryImplementation::_getEventInfoList(
        sessionId, requestingServerId, startEventId, maxRecords, all);
    eventInfoList.clear();
    for (T::EventInfo *it = all.getFirstEvent(); it != nullptr; it = it->nextItem)
      if (hiddenEvents.count(it->mEventId) == 0)
        eventInfoList.addEventInfo(it->duplicate());
    return result;
  }

  int _getProducerInfoList(T::SessionId sessionId, T::ProducerInfoList &producerInfoList) override
  {
    producerListReads++;
    return ContentServer::MemoryImplementation::_getProducerInfoList(sessionId, producerInfoList);
  }
};

class CountingCache : public ContentServer::CacheImplementation
{
 public:
  explicit CountingCache(ContentServer::ServiceInterface &storage)
  {
    setContentSwap(false, 0, 0);
    init(SESSION, 1, &storage);
  }

  int reloads = 0;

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
    reloads++;
    ContentServer::CacheImplementation::reloadData();
  }
};

class CountingMerge : public ContentServer::MergeImplementation
{
 public:
  explicit CountingMerge(ContentServer::ContentServer_sptr_vec sources) { init(SESSION, 1, sources); }

  int reloads = 0;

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
    reloads++;
    ContentServer::MergeImplementation::reloadData();
  }
};

class CountingDataServer : public TestDataServer
{
 public:
  int fullUpdates = 0;

  void fullUpdate() override
  {
    fullUpdates++;
    TestDataServer::fullUpdate();
  }

  // The files the data server holds: id -> name
  std::map<T::FileId, std::string> files()
  {
    std::map<T::FileId, std::string> ret;
    for (T::FileId id = 1; id < 3000; id++)
    {
      auto file = mGridFileManager.getFileByIdNoMapping(id);
      if (file)
        ret[id] = file->getFileName();
    }
    BOOST_TEST(ret.size() == mGridFileManager.getFileCount());
    return ret;
  }
};

// The files of a content server: id -> name
std::map<T::FileId, std::string> filesOf(ContentServer::ServiceInterface &cs)
{
  std::map<T::FileId, std::string> ret;
  T::FileInfoList files;
  BOOST_TEST_REQUIRE(cs.getFileInfoList(SESSION, 0, 1000000, files) == 0);
  for (uint i = 0; i < files.getLength(); i++)
    ret[files.getFileInfoByIndex(i)->mFileId] = files.getFileInfoByIndex(i)->mName;
  return ret;
}

std::set<std::string> namesOf(const std::map<T::FileId, std::string> &files)
{
  std::set<std::string> ret;
  for (const auto &f : files)
    ret.insert(f.second);
  return ret;
}

void addData(ContentServer::ServiceInterface &cs, const std::string &prefix, int files)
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
  addFiles(cs, p.mProducerId, g.mGenerationId, prefix, files, PARAMS);
}

// Redis -> content cache -> content cache or merge -> data server, as in a grid engine whose
// content source is another content server (a cache over HTTP or CORBA, or a merge)
struct Chain
{
  struct GridDefInit
  {
    GridDefInit() { Identification::gridDef.init(CONFIG); }
  } gridDefInit;

  RedisLikeStorage redis;
  std::shared_ptr<CountingCache> cache;
  std::unique_ptr<CountingCache> middleCache;
  std::unique_ptr<CountingMerge> middleMerge;
  ContentServer::ServiceInterface *middle = nullptr;
  CountingDataServer dataServer;

  explicit Chain(bool merge)
  {
    addData(redis, "a", 3);
    cache = std::make_shared<CountingCache>(redis);
    if (merge)
    {
      middleMerge = std::make_unique<CountingMerge>(ContentServer::ContentServer_sptr_vec{cache});
      middle = middleMerge.get();
    }
    else
    {
      middleCache = std::make_unique<CountingCache>(static_cast<ContentServer::ServiceInterface &>(*cache));
      middle = middleCache.get();
    }
    dataServer.init(0, 1, "test", "", "", middle);
    sync();
    redis.producerListReads = 0;
    dataServer.fullUpdates = 0;
  }

  ~Chain()
  {
    dataServer.shutdown();
    if (middleCache)
      middleCache->shutdown();
    if (middleMerge)
      middleMerge->shutdown();
    cache->shutdown();
  }

  int middleReloads() const { return middleMerge ? middleMerge->reloads : middleCache->reloads; }

  void sync()
  {
    // The order of the event threads does not matter, each step is repeated
    for (int i = 0; i < 3; i++)
    {
      cache->sync();
      if (middleMerge)
        middleMerge->sync();
      else
        middleCache->sync();
      dataServer.processEvents();
    }
  }

  // Every node holds the records of the Redis, the data server the files of the node it uses
  void requireFollowsRedis(const std::string &when)
  {
    BOOST_TEST_CONTEXT(when)
    {
      const auto expected = namesOf(filesOf(redis));
      BOOST_TEST(namesOf(filesOf(*cache)) == expected);
      BOOST_TEST(filesOf(*cache) == filesOf(redis));
      BOOST_TEST(namesOf(filesOf(*middle)) == expected);
      BOOST_TEST(dataServer.files() == filesOf(*middle));
      BOOST_TEST(contentCount(*middle) == contentCount(redis));
    }
  }
};

const std::vector<bool> MIDDLE_IS_MERGE = {false, true};
}  // namespace

BOOST_DATA_TEST_CASE(new_writer_process_does_not_reload_the_chain, boost::unit_test::data::make(MIDDLE_IS_MERGE), merge)
{
  // The events of a Redis carry the start time of the process that wrote them. A new writer
  // process is not a restart of the content server: nothing must be reloaded.
  requireFixture(CONFIG);
  Chain c(merge);
  c.requireFollowsRedis("start");

  c.redis.writerRestart();
  addData(c.redis, "b", 2);
  c.sync();
  c.redis.writerRestart();
  addData(c.redis, "c", 1);
  c.sync();

  BOOST_TEST(c.cache->reloads == 0);
  BOOST_TEST(c.middleReloads() == 0);
  BOOST_TEST(c.dataServer.fullUpdates == 0);
  BOOST_TEST(c.redis.producerListReads == 0);
  c.requireFollowsRedis("after new writers");
  BOOST_TEST(c.dataServer.files().size() == 6U);
}

BOOST_DATA_TEST_CASE(switch_to_another_redis_reloads_the_chain_once,
                     boost::unit_test::data::make(MIDDLE_IS_MERGE) *
                         boost::unit_test::data::make(std::vector<T::EventId>{0, 1000}),
                     merge,
                     lastEventId)
{
  // The primary and secondary Redis have their own event, file and content ids, which may be
  // below, above or among the old ones. After a switch every node must drop all it has and
  // read everything from the new Redis, once, and then follow its events.
  requireFixture(CONFIG);
  Chain c(merge);
  addData(c.redis, "b", 2);
  c.sync();
  c.requireFollowsRedis("before the switch");
  BOOST_TEST_REQUIRE(c.dataServer.files().size() == 5U);

  // File ids from one again: the same ids are other files now
  c.redis.switchRedis(lastEventId, 0);
  addData(c.redis, "other", 2);
  c.sync();

  BOOST_TEST(c.cache->reloads == 1);
  BOOST_TEST(c.middleReloads() == 1);
  BOOST_TEST(c.dataServer.fullUpdates == 1);
  BOOST_TEST(c.redis.producerListReads == 1);
  c.requireFollowsRedis("after the switch");
  BOOST_TEST(c.dataServer.files().size() == 2U);

  // The events of the new Redis are followed
  addData(c.redis, "more", 3);
  c.sync();
  BOOST_TEST(c.cache->reloads == 1);
  BOOST_TEST(c.middleReloads() == 1);
  BOOST_TEST(c.dataServer.fullUpdates == 1);
  c.requireFollowsRedis("after new events");
  BOOST_TEST(c.dataServer.files().size() == 5U);
}

BOOST_AUTO_TEST_CASE(corrected_run_is_added_only_after_the_faulty_one_is_deleted)
{
  // A faulty run is removed and then loaded again, corrected, with the same file names. The
  // events must be applied in order also when the delete becomes visible only after the add (two
  // writers): the data server must never map a file of the corrected run while the old one is
  // there, and must not keep the old mappings.
  requireFixture(CONFIG);
  Chain c(false);
  T::ProducerInfo p;
  BOOST_TEST_REQUIRE(c.redis.getProducerInfoByName(SESSION, "P", p) == 0);
  T::GenerationInfo faulty = makeGeneration(p.mProducerId, "P:2", BASE_TIME + 3600);
  BOOST_TEST_REQUIRE(c.redis.addGenerationInfo(SESSION, faulty) == 0);
  auto faultyFiles = addFiles(c.redis, p.mProducerId, faulty.mGenerationId, "run", 2, PARAMS);
  c.sync();
  c.requireFollowsRedis("faulty run loaded");
  const auto before = c.dataServer.files();
  for (auto id : faultyFiles)
    BOOST_TEST_REQUIRE(before.count(id) == 1U);

  const T::EventId deleteEvent = c.redis.lastEventId() + 1;
  c.redis.hiddenEvents.insert(deleteEvent);
  BOOST_TEST_REQUIRE(c.redis.deleteGenerationInfoById(SESSION, faulty.mGenerationId) == 0);
  T::GenerationInfo corrected = makeGeneration(p.mProducerId, "P:2", BASE_TIME + 3600);
  BOOST_TEST_REQUIRE(c.redis.addGenerationInfo(SESSION, corrected) == 0);
  auto correctedFiles = addFiles(c.redis, p.mProducerId, corrected.mGenerationId, "run", 2, PARAMS);
  c.sync();

  // Nothing after the delete is applied before it
  BOOST_TEST(c.dataServer.files() == before);
  for (auto id : correctedFiles)
    BOOST_TEST(c.dataServer.files().count(id) == 0U);

  c.redis.hiddenEvents.clear();
  c.sync();
  c.requireFollowsRedis("corrected run loaded");
  const auto after = c.dataServer.files();
  for (auto id : faultyFiles)
    BOOST_TEST(after.count(id) == 0U);
  for (auto id : correctedFiles)
    BOOST_TEST(after.count(id) == 1U);
  BOOST_TEST(c.cache->reloads == 0);
  BOOST_TEST(c.middleReloads() == 0);
  BOOST_TEST(c.dataServer.fullUpdates == 0);
}

namespace
{
// The ensemble GRIBs have three messages of the same size, each file its own constant value
const std::string CONTROL = std::filesystem::absolute("ensemble/control.grib").string();    // 4
const std::string MEMBER1 = std::filesystem::absolute("ensemble/member1.grib").string();    // 1
const std::string CONTROL2 = std::filesystem::absolute("ensemble/control2.grib").string();  // 5

// The content records of the messages of a GRIB file, at positions shifted by offset bytes
void addContentRecords(const std::string &grib, T::FilePosition offset, T::ContentInfoList &contents)
{
  GRID::GridFile gridFile;
  gridFile.read(grib);
  for (uint i = 0; i < gridFile.getNumberOfMessages(); i++)
  {
    GRID::Message *message = gridFile.getMessageByIndex(i);
    auto *c = new T::ContentInfo();
    c->mMessageIndex = i;
    c->mFileType = message->getMessageType();
    c->mFilePosition = message->getFilePosition() + offset;
    c->mMessageSize = message->getMessageSize();
    c->setForecastTime(message->getForecastTime());
    c->mFmiParameterId = message->getFmiParameterId();
    c->setFmiParameterName(message->getFmiParameterName());
    c->mFmiParameterLevelId = message->getFmiParameterLevelId();
    c->mParameterLevel = message->getGridParameterLevel();
    c->mForecastType = message->getForecastType();
    c->mForecastNumber = message->getForecastNumber();
    c->mGeometryId = message->getGridGeometryId();
    c->mSourceId = 100;
    contents.addContentInfo(c);
  }
}

// A file is replaced by renaming a new file over it, never rewritten in place
void replaceFile(const std::string &name, const std::string &contents)
{
  writeFile(name + ".new", contents);
  std::filesystem::rename(name + ".new", name);
}

class ReregisteringContentServer : public TestContentServer
{
 public:
  // The next added file gets this id (as when the ids of a deleted run are given again)
  void giveFileIdAgain(T::FileId fileId) { mMaxFileId = fileId - 1; }
};

// A content server with the first version of a file (the messages of the control forecast,
// value 4), and a data server following its events. The second version has the messages of
// another forecast first: the messages of the second control forecast (value 5) are after them.
struct ChangingFile
{
  struct GridDefInit
  {
    GridDefInit() { Identification::gridDef.init(CONFIG); }
  } gridDefInit;

  TempDir dir{"datachange"};
  const std::string name = dir.name() + "/x.grib";
  ReregisteringContentServer contentServer;
  TestDataServer dataServer;
  T::ProducerInfo producer;
  T::GenerationInfo generation;
  T::FileId fileId = 0;

  ChangingFile()
  {
    contentServer.init(false, false, false, true, "/nonexistent", 0);
    dataServer.init(0, 1, "test", "", "", &contentServer);
    producer = makeProducer("P");
    BOOST_TEST_REQUIRE(contentServer.addProducerInfo(SESSION, producer) == 0);
    generation = makeGeneration(producer.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(contentServer.addGenerationInfo(SESSION, generation) == 0);

    writeFile(name, readFile(CONTROL));
    fileId = registerFile(CONTROL, 0);
    dataServer.fullUpdate();
    dataServer.processEvents();
  }

  ~ChangingFile()
  {
    dataServer.shutdown();
    contentServer.shutdown();
  }

  T::FileId registerFile(const std::string &grib, T::FilePosition offset)
  {
    T::FileInfo f = makeFile(producer.mProducerId, generation.mGenerationId, name);
    f.mFileType = T::FileTypeValue::Grib2;
    f.mServerType = T::FileInfo::ServerType::Filesys;
    T::ContentInfoList contents;
    addContentRecords(grib, offset, contents);
    BOOST_TEST_REQUIRE(contentServer.addFileInfoWithContentList(SESSION, f, contents) == 0);
    return f.mFileId;
  }

  void writeSecondVersion() { replaceFile(name, readFile(MEMBER1) + readFile(CONTROL2)); }

  T::FileId registerSecondVersion()
  {
    return registerFile(CONTROL2, std::filesystem::file_size(MEMBER1));
  }

  // The value of a message, or nothing if the request fails
  std::optional<double> value(T::MessageIndex index)
  {
    T::GridData data;
    int result = -1;
    try
    {
      result = dataServer.getGridData(SESSION, fileId, index, data);
    }
    catch (...)
    {
      result = -1;
    }
    if (result != 0 || data.mValues.empty())
      return std::nullopt;
    return data.mValues[0];
  }

  void requireValues(double expected, const std::string &when)
  {
    BOOST_TEST_CONTEXT(when)
    {
      for (T::MessageIndex i = 0; i < 3; i++)
      {
        auto v = value(i);
        BOOST_TEST_REQUIRE(v.has_value(), "message " << i);
        BOOST_TEST(*v == expected, "message " << i);
      }
    }
  }
};

double firstValueOf(GRID::GridFile &gridFile, uint index)
{
  T::ParamValue_vec values;
  GRID::Message *message = gridFile.getMessageByIndex(index);
  BOOST_TEST_REQUIRE(message != nullptr);
  message->getGridValueVector(values);
  BOOST_TEST_REQUIRE(!values.empty());
  return values[0];
}
}  // namespace

BOOST_AUTO_TEST_CASE(updated_file_is_read_at_its_new_message_positions)
{
  // A file registered again under the same name (FILE_UPDATED, the same file id) has its
  // messages at other positions: the data server must read them there, not keep the old
  // message list and mapping. A request in flight keeps the old version.
  requireFixture(CONFIG);
  ChangingFile c;
  c.requireValues(4, "first version");
  GRID::GridFile_sptr old = c.dataServer.getGridFile(c.fileId);
  BOOST_TEST_REQUIRE(old.get() != nullptr);
  BOOST_TEST_REQUIRE(old->isMemoryMapped());

  c.writeSecondVersion();
  BOOST_TEST_REQUIRE(c.registerSecondVersion() == c.fileId);
  c.dataServer.processEvents();

  c.requireValues(5, "second version");
  BOOST_TEST(firstValueOf(*old, 0) == 4);
}

BOOST_AUTO_TEST_CASE(file_added_again_with_the_same_id_is_read_at_its_new_message_positions)
{
  // A deleted file added again with the same name and id (FILE_DELETED, FILE_ADDED) must be
  // read at its new message positions, also within the time a deleted file is still served
  requireFixture(CONFIG);
  ChangingFile c;
  c.requireValues(4, "first version");

  BOOST_TEST_REQUIRE(c.contentServer.deleteFileInfoById(SESSION, c.fileId) == 0);
  c.writeSecondVersion();
  c.contentServer.giveFileIdAgain(c.fileId);
  BOOST_TEST_REQUIRE(c.registerSecondVersion() == c.fileId);
  c.dataServer.processEvents();

  c.requireValues(5, "second version");
}

BOOST_AUTO_TEST_CASE(switch_during_an_event_fetch_applies_no_events_of_the_new_redis)
{
  // A data server reading a Redis directly: the Redis is switched between the check of its
  // start time and the event fetch. The fetched events are of the new Redis, whose file ids
  // name other files, and must not be applied to the files of the old one.
  requireFixture(CONFIG);
  struct GridDefInit
  {
    GridDefInit() { Identification::gridDef.init(CONFIG); }
  } gridDefInit;
  RedisLikeStorage redis;
  addData(redis, "a", 3);
  CountingDataServer dataServer;
  dataServer.init(0, 1, "test", "", "", &redis);
  dataServer.fullUpdate();
  dataServer.processEvents();
  BOOST_TEST_REQUIRE(dataServer.files() == filesOf(redis));
  addData(redis, "b", 1);
  dataServer.fullUpdates = 0;

  redis.beforeEventFetch = [&]
  {
    redis.switchRedis(1000, 0);
    addData(redis, "other", 5);
  };
  dataServer.processEvents();
  const auto now = dataServer.files();
  for (const auto &f : now)
    BOOST_TEST(f.second.find("other") == std::string::npos,
               f.second << " of the new Redis beside the files of the old one");
  BOOST_TEST(dataServer.fullUpdates == 0);

  dataServer.processEvents();
  BOOST_TEST(dataServer.fullUpdates == 1);
  BOOST_TEST(dataServer.files() == filesOf(redis));
  dataServer.shutdown();
}

BOOST_AUTO_TEST_CASE(data_server_on_a_redis_applies_a_late_delete_first)
{
  // A data server reading a Redis directly (no content cache): the delete of a faulty run
  // becomes visible only after the corrected run with the same file names was added (two
  // writers). The add must wait for the delete, and the delete must not be skipped.
  requireFixture(CONFIG);
  struct GridDefInit
  {
    GridDefInit() { Identification::gridDef.init(CONFIG); }
  } gridDefInit;
  RedisLikeStorage redis;
  addData(redis, "a", 2);
  CountingDataServer dataServer;
  dataServer.init(0, 1, "test", "", "", &redis);
  dataServer.fullUpdate();
  dataServer.processEvents();

  T::ProducerInfo p;
  BOOST_TEST_REQUIRE(redis.getProducerInfoByName(SESSION, "P", p) == 0);
  T::GenerationInfo faulty = makeGeneration(p.mProducerId, "P:2", BASE_TIME + 3600);
  BOOST_TEST_REQUIRE(redis.addGenerationInfo(SESSION, faulty) == 0);
  auto faultyFiles = addFiles(redis, p.mProducerId, faulty.mGenerationId, "run", 2, PARAMS);
  dataServer.processEvents();
  const auto before = dataServer.files();
  BOOST_TEST_REQUIRE(before == filesOf(redis));
  dataServer.fullUpdates = 0;

  const T::EventId deleteEvent = redis.lastEventId() + 1;
  redis.hiddenEvents.insert(deleteEvent);
  BOOST_TEST_REQUIRE(redis.deleteGenerationInfoById(SESSION, faulty.mGenerationId) == 0);
  T::GenerationInfo corrected = makeGeneration(p.mProducerId, "P:2", BASE_TIME + 3600);
  BOOST_TEST_REQUIRE(redis.addGenerationInfo(SESSION, corrected) == 0);
  auto correctedFiles = addFiles(redis, p.mProducerId, corrected.mGenerationId, "run", 2, PARAMS);
  dataServer.processEvents();
  dataServer.processEvents();

  // Nothing after the delete is applied before it
  BOOST_TEST(dataServer.files() == before);

  redis.hiddenEvents.clear();
  dataServer.processEvents();
  const auto after = dataServer.files();
  BOOST_TEST(after == filesOf(redis));
  for (auto id : faultyFiles)
    BOOST_TEST(after.count(id) == 0U, "file " << id << " of the faulty run is kept");
  for (auto id : correctedFiles)
    BOOST_TEST(after.count(id) == 1U);
  BOOST_TEST(dataServer.fullUpdates == 0);
  dataServer.shutdown();
}

BOOST_AUTO_TEST_CASE(data_server_on_a_redis_reloads_after_a_lost_event)
{
  // An event that never appears (a failed write) is waited for, and then everything is read
  // again
  requireFixture(CONFIG);
  struct GridDefInit
  {
    GridDefInit() { Identification::gridDef.init(CONFIG); }
  } gridDefInit;
  RedisLikeStorage redis;
  addData(redis, "a", 2);
  CountingDataServer dataServer;
  dataServer.init(0, 1, "test", "", "", &redis);
  dataServer.setEventGapWaitTime(1);
  dataServer.fullUpdate();
  dataServer.processEvents();
  dataServer.fullUpdates = 0;

  redis.hiddenEvents.insert(redis.lastEventId() + 1);
  addData(redis, "b", 2);
  dataServer.processEvents();
  BOOST_TEST(dataServer.fullUpdates == 0);
  std::this_thread::sleep_for(std::chrono::milliseconds(2100));
  dataServer.processEvents();
  BOOST_TEST(dataServer.fullUpdates == 1);
  BOOST_TEST(dataServer.files() == filesOf(redis));
  dataServer.shutdown();
}
