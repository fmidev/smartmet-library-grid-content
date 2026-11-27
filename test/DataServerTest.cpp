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
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <chrono>
#include <functional>
#include <ctime>
#include <string>
#include "TestCommon.h"
#include "ContentFixtures.h"
#include "contentServer/memory/MemoryImplementation.h"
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

