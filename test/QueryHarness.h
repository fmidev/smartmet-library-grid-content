// In-process grid data stack for tests: content server + data server + query server.
//
// Production runs these services behind Redis and CORBA, which makes them hard to test. Here
// the content server is the in-memory implementation, the data server reads the GRIB files of
// smartmet-test-data directly, and the query server is configured with the grid engine test
// configuration (smartmet-library-grid-files-test): producers, parameter mappings, aliases and Lua
// functions. Files are registered the way filesys2smartmet registers them: one content record
// per message, with the metadata grid-files identifies.

#pragma once

#include <grid-files/grid/GridFile.h>
#include <grid-files/grid/Message.h>
#include <grid-files/identification/GridDef.h>
#include <grid-files/common/AutoWriteLock.h>
#include <grid-files/common/Typedefs.h>
#include <grid-files/grid/Typedefs.h>
#include <boost/test/included/unit_test.hpp>
#include <atomic>
#include <chrono>
#include <ctime>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include "TestCommon.h"
#include "contentServer/memory/MemoryImplementation.h"
#include "dataServer/implementation/ServiceImplementation.h"
#include "queryServer/implementation/ServiceImplementation.h"
#include "../src/contentServer/definition/ContentInfo.h"
#include "../src/contentServer/definition/ContentInfoList.h"
#include "../src/contentServer/definition/FileInfo.h"
#include "../src/contentServer/definition/GenerationInfo.h"
#include "../src/contentServer/definition/ProducerInfo.h"

namespace GridTest
{
using namespace SmartMet;

inline std::string engineFile(const std::string &name)
{
  return std::string(GRID_TEST_DIR) + "/engine/" + name;
}

// The memory content server does not keep the content change time the query server polls (the
// content cache does). A test that changes the content after start() calls contentChanged(), which
// returns when the query server has the changed producers.
class TestContentServer : public ContentServer::MemoryImplementation
{
 public:
  void contentChanged()
  {
    // The producer hashes are refreshed only when they are asked for
    T::ProducerInfoList producers;
    getProducerInfoList(0, producers);
    for (uint i = 0; i < producers.getLength(); i++)
    {
      UInt64 hash = 0;
      getHashByProducerId(0, producers.getProducerInfoByIndex(i)->mProducerId, hash);
    }
    changeTime = time(nullptr) + 10;

    // The update thread of the query server reads the producers once a second when the change
    // time is newer than its producers. Its second read starts after the first one is in use.
    const uint calls = producerListCalls;
    for (int i = 0; i < 200 && producerListCalls < calls + 2; i++)
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    BOOST_TEST_REQUIRE(producerListCalls >= calls + 2, "the query server did not read the producers");
  }

 // As a switch to another Redis: nothing of the old content is left, the ids start from one
  // again (the same ids can name other records), and the start time is newer
  void switchStorage()
  {
    AutoWriteLock lock(&mModificationLock);
    mFileInfoListByName.clear();
    mFileInfoList.clear();
    mProducerInfoList.clear();
    mGenerationInfoList.clear();
    mGeometryInfoList.clear();
    mEventInfoList.clear();
    for (int t = CONTENT_LIST_COUNT - 1; t >= 0; t--)
      mContentInfoList[t].clear();
    mMaxEventId = 0;
    mMaxFileId = 0;
    mMaxProducerId = 0;
    mMaxGenerationId = 0;
    mStartTime += 10;
  }

 protected:
  int _getContentChangeTime(T::SessionId sessionId, time_t &t) override
  {
    t = changeTime;
    return 0;
  }

  int _getProducerInfoList(T::SessionId sessionId, T::ProducerInfoList &producerInfoList) override
  {
    producerListCalls++;
    return ContentServer::MemoryImplementation::_getProducerInfoList(sessionId, producerInfoList);
  }

 private:
  std::atomic<uint> producerListCalls{0};
  std::atomic<time_t> changeTime{0};
};

// A data server whose full update can be run by the tests (no event thread is started)
class UpdatableDataServer : public DataServer::ServiceImplementation
{
 public:
  using DataServer::ServiceImplementation::fullUpdate;
};

class GridWorld
{
 public:
  GridWorld()
  {
    contentServer.init(false, false, false, true, "/nonexistent", 0);
    dataServer.init(0, 1, "test", "", "", &contentServer);
  }

  // Start the query server once the data has been registered. Like the grid engine does with
  // mapping_fmi_auto.csv, a mapping is generated for every registered parameter (the mappings
  // shipped with the test configuration were made for an older parameter identification).
  // The producer search file and the height conversion file are the ones of the test
  // configuration unless given
  // An alias mapping file (unit conversion aliases are generated from it with the unit
  // conversions) can be given too.
  void start(const std::string &producers = "",
             const std::string &heightConversions = "",
             const std::string &aliasMappings = "",
             const std::string &unitConversions = "")
  {
    if (!producers.empty())
      producerFile = std::make_unique<TempFile>(producers, "gridproducers");
    if (!heightConversions.empty())
      heightConversionFile = std::make_unique<TempFile>(heightConversions, "gridheights");

    std::string mappings;
    for (const auto &line : mappingLines)
      mappings += line + "\n";
    mappingFile = std::make_unique<TempFile>(mappings, "gridmapping");

    string_vec mappingFiles = {mappingFile->name(),
                               engineFile("mapping_fmi_test.csv"),
                               engineFile("mapping_newbase_test.csv")};
    string_vec mappingAliasFiles;
    if (!aliasMappings.empty())
    {
      aliasMappingFile = std::make_unique<TempFile>(aliasMappings, "gridaliasmapping");
      mappingFiles.push_back(aliasMappingFile->name());
      mappingAliasFiles.push_back(aliasMappingFile->name());
    }
    if (!unitConversions.empty())
      unitConversionFile = std::make_unique<TempFile>(unitConversions, "gridunits");
    string_vec aliasFiles = {engineFile("alias_demo.cfg"), engineFile("alias_newbase_extension.cfg")};
    string_vec producerAliasFiles = {engineFile("producerAlias_test.cfg")};
    string_vec luaFiles = {engineFile("function_basic.lua"),
                           engineFile("function_interpolation.lua"),
                           engineFile("function_conversion.lua"),
                           engineFile("function_newbase.lua"),
                           engineFile("function_demo.lua")};

    queryServer.init(&contentServer,
                     &dataServer,
                     CONFIG,
                     heightConversionFile ? heightConversionFile->name() : engineFile("height_conversions.csv"),
                     mappingFiles,
                     unitConversionFile ? unitConversionFile->name() : "",
                     mappingAliasFiles,
                     aliasFiles,
                     producerFile ? producerFile->name() : engineFile("producers_test.csv"),
                     producerAliasFiles,
                     luaFiles,
                     false,
                     true);
  }

  ~GridWorld()
  {
    queryServer.shutdown();
    dataServer.shutdown();
    contentServer.shutdown();
  }

  // Register a producer with one generation and the given GRIB files
  T::GenerationId addProducer(const std::string &producer,
                              const std::string &analysisTime,
                              const std::vector<std::string> &files,
                              bool swapMessageIndexes = false)
  {
    T::ProducerId producerId = producerIds[producer];
    if (producerId == 0)
    {
      T::ProducerInfo p;
      p.mName = producer;
      p.mTitle = producer;
      p.mSourceId = 100;
      BOOST_TEST_REQUIRE(contentServer.addProducerInfo(0, p) == 0);
      producerId = producerIds[producer] = p.mProducerId;
    }

    T::GenerationInfo g;
    g.mProducerId = producerId;
    g.mName = producer + ":" + analysisTime;
    g.mAnalysisTime = analysisTime;
    g.mStatus = T::GenerationInfo::Status::Ready;
    g.mSourceId = 100;
    BOOST_TEST_REQUIRE(contentServer.addGenerationInfo(0, g) == 0);
    addFiles(producer, g.mGenerationId, files, {}, swapMessageIndexes);
    return g.mGenerationId;
  }

  // The producers are registered again (after TestContentServer::switchStorage)
  void forgetProducers() { producerIds.clear(); }

  // Register GRIB files into a generation of the producer. With a filter only the accepted
  // messages are registered (the parameter mappings are generated for all of them, so that the
  // rest can be registered after start()). The message indexes of neighbouring messages of the
  // same parameter and time (two levels) can be swapped: other records under the same file id and
  // message index.
  void addFiles(const std::string &producer,
                T::GenerationId generationId,
                const std::vector<std::string> &files,
                const std::function<bool(const GRID::Message &)> &filter = {},
                bool swapMessageIndexes = false)
  {
    const T::ProducerId producerId = producerIds[producer];
    for (const auto &file : files)
    {
      GRID::GridFile gridFile;
      gridFile.read(file);

      std::map<uint, uint> messageIndexes;
      if (swapMessageIndexes)
      {
        std::map<std::string, std::vector<uint>> byParameter;
        for (uint i = 0; i < gridFile.getNumberOfMessages(); i++)
        {
          GRID::Message *message = gridFile.getMessageByIndex(i);
          const char *name = message->getFmiParameterName();
          byParameter[std::string(name != nullptr ? name : "") + " " +
                      std::to_string(message->getForecastTimeT())]
              .push_back(i);
        }
        for (const auto &p : byParameter)
          for (std::size_t j = 0; j + 1 < p.second.size(); j += 2)
          {
            messageIndexes[p.second[j]] = p.second[j + 1];
            messageIndexes[p.second[j + 1]] = p.second[j];
          }
      }

      T::FileInfo f;
      f.mProducerId = producerId;
      f.mGenerationId = generationId;
      f.mName = file;
      f.mFileType = gridFile.getFileType();
      f.mServerType = T::FileInfo::ServerType::Filesys;
      f.mSourceId = 100;

      T::ContentInfoList contents;
      T::ContentInfo ignored;
      for (uint i = 0; i < gridFile.getNumberOfMessages(); i++)
      {
        GRID::Message *message = gridFile.getMessageByIndex(i);
        const char *name = message->getFmiParameterName();
        const bool accepted = (!filter || filter(*message));
        auto *c = (accepted ? new T::ContentInfo() : &ignored);
        c->mMessageIndex = (messageIndexes.count(i) != 0 ? messageIndexes[i] : i);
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
        if (accepted)
          contents.addContentInfo(c);

        // producer;mapping name;FMI_NAME;name;geometry;FMI level type;level id;level;
        // area/time/level interpolation;group flags;search match;functions;precision
        if (name != nullptr && *name != '\0')
          mappingLines.insert(producer + ";" + name + ";2;" + name + ";" +
                              std::to_string(c->mGeometryId) + ";1;" +
                              std::to_string(c->mFmiParameterLevelId) + ";" +
                              std::to_string(c->mParameterLevel) + ";1;1;1;0;E;;;1;");
      }
      BOOST_TEST_REQUIRE(contentServer.addFileInfoWithContentList(0, f, contents) == 0);
    }
  }

  // The grid definitions are needed already when the services are constructed
  struct GridDefInit
  {
    GridDefInit() { Identification::gridDef.init(CONFIG); }
  } gridDefInit;

  const std::string &aliasMappingFileName() const { return aliasMappingFile->name(); }

  TestContentServer contentServer;
  UpdatableDataServer dataServer;
  QueryServer::ServiceImplementation queryServer;

 private:
  std::map<std::string, T::ProducerId> producerIds;
  std::set<std::string> mappingLines;
  std::unique_ptr<TempFile> mappingFile;
  std::unique_ptr<TempFile> producerFile;
  std::unique_ptr<TempFile> heightConversionFile;
  std::unique_ptr<TempFile> aliasMappingFile;
  std::unique_ptr<TempFile> unitConversionFile;
};

}  // namespace GridTest
