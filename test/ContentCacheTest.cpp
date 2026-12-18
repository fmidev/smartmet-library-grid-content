// Tests for the content cache (ContentServer::CacheImplementation).
//
// The cache mirrors a content storage (Redis in production, an in-memory content server here) and
// follows its event list. After every batch of modifications the test processes the events
// synchronously and checks that the cache answers exactly like the storage, in both the normal
// and the content swap mode. The storage can be told to fail reads of a generation, which is how
// a generation was lost in production (a failed read for GENERATION_ADDED).

#define BOOST_TEST_MODULE ContentCacheTest
#include <boost/test/data/monomorphic.hpp>
#include <boost/test/data/test_case.hpp>
#include <boost/test/included/unit_test.hpp>
#include <grid-files/identification/GridDef.h>
#include <fmt/format.h>
#include <grid-files/grid/Typedefs.h>
#include <atomic>
#include <functional>
#include <map>
#include <set>
#include <thread>
#include <algorithm>
#include <initializer_list>
#include <iterator>
#include <string>
#include <utility>
#include <vector>
#include "TestCommon.h"
#include "ContentFixtures.h"
#include "contentServer/cache/CacheImplementation.h"
#include "contentServer/definition/ServiceResults.h"
#include "contentServer/memory/MemoryImplementation.h"
#include "contentServer/merge/MergeImplementation.h"
#include "../src/contentServer/definition/EventInfo.h"
#include "../src/contentServer/definition/EventInfoList.h"
#include "../src/contentServer/definition/GeometryInfo.h"
#include "../src/contentServer/definition/GeometryInfoList.h"
#include "../src/contentServer/definition/ContentInfoList.h"
#include "../src/contentServer/definition/FileInfo.h"
#include "../src/contentServer/definition/FileInfoList.h"
#include "../src/contentServer/definition/GenerationInfo.h"
#include "../src/contentServer/definition/GenerationInfoList.h"
#include "../src/contentServer/definition/ProducerInfo.h"
#include "../src/contentServer/definition/ProducerInfoList.h"
#include "../src/contentServer/definition/ServiceInterface.h"

using namespace SmartMet;
using namespace GridTest;
namespace CS = ContentServer;
namespace bdata = boost::unit_test::data;

namespace
{
// Content storage whose generation reads can be made to fail
class Storage : public CS::MemoryImplementation
{
 public:
  Storage() { init(false, false, false, true, "/nonexistent", 0); }

  std::set<T::GenerationId> failingGenerations;

  // As a restart with the content loaded from a directory: a new start time and no events
  void restart()
  {
    mStartTime += 10;
    mEventInfoList.clear();
    mMaxEventId = 0;
  }

  // As if the events had been dropped from the retained window: the next event ids continue
  void loseEvents() { mEventInfoList.clear(); }

  // Called once when the producer list is read the next time, i.e. in the middle of a (re)load of
  // the cache, after the cache has taken the last event id
  std::function<void()> whenProducersAreRead;

  // Events not visible yet (Redis: INCR done but ZADD not yet; PostgreSQL: the transaction is
  // not committed yet) or never (a failed ZADD, a rolled-back PostgreSQL transaction)
  std::set<T::EventId> hiddenEvents;

  T::EventId lastEventId()
  {
    T::EventInfo e;
    getLastEventInfo(SESSION, 0, e);
    return e.mEventId;
  }

 protected:
  int _getProducerInfoList(T::SessionId sessionId, T::ProducerInfoList &producerInfoList) override
  {
    if (whenProducersAreRead)
    {
      auto f = whenProducersAreRead;
      whenProducersAreRead = nullptr;
      f();
    }
    return CS::MemoryImplementation::_getProducerInfoList(sessionId, producerInfoList);
  }

  int _getEventInfoList(T::SessionId sessionId,
                        uint requestingServerId,
                        T::EventId startEventId,
                        int maxRecords,
                        T::EventInfoList &eventInfoList) override
  {
    T::EventInfoList all;
    int result = CS::MemoryImplementation::_getEventInfoList(
        sessionId, requestingServerId, startEventId, maxRecords, all);
    eventInfoList.clear();
    for (T::EventInfo *it = all.getFirstEvent(); it != nullptr; it = it->nextItem)
      if (hiddenEvents.count(it->mEventId) == 0)
        eventInfoList.addEventInfo(it->duplicate());
    return result;
  }

  int _getGenerationInfoById(T::SessionId sessionId,
                             T::GenerationId generationId,
                             T::GenerationInfo &generationInfo) override
  {
    if (failingGenerations.count(generationId) > 0)
      return CS::Result::DATA_NOT_FOUND;
    return CS::MemoryImplementation::_getGenerationInfoById(sessionId, generationId, generationInfo);
  }
};

// Cache whose event processing and search structure update are driven by the test
class Cache : public CS::CacheImplementation
{
 public:
  explicit Cache(CS::ServiceInterface &storage, bool swap)
  {
    // (the default is true)
    setContentSwap(swap, 0, 0);
    init(SESSION, 1, &storage);
  }

  // Process the pending events without updating the search structures
  void processPendingEvents() { processEvents(true); }

  // Process all pending events and rebuild the search structures
  void sync()
  {
    processEvents(true);
    mContentUpdateTime = 0;
    mContentUpdateRequired = true;
    updateContent();
  }

  using CS::CacheImplementation::reloadData;

  int reloads = 0;
  void reloadData() override
  {
    reloads++;
    CS::CacheImplementation::reloadData();
  }

  std::set<T::FileId> cachedFiles() const { return {mCachedFiles.begin(), mCachedFiles.end()}; }
};

// Merge of several storages whose event processing is driven by the test
class Merge : public CS::MergeImplementation
{
 public:
  explicit Merge(CS::ContentServer_sptr_vec sources) { init(SESSION, 1, sources); }

  // The records the merge keeps, with the ones that are only marked as deleted
  std::string storedRecords()
  {
    return fmt::format("{} producers, {} generations, {} geometries, {} files, {} contents",
                       mProducerInfoList.getLength(),
                       mGenerationInfoList.getLength(),
                       mGeometryInfoList.getLength(),
                       mFileInfoList.getLength(),
                       mContentInfoList.getLength());
  }

  void sync()
  {
    processEvents(true);
    mContentUpdateTime = 0;
    mContentUpdateRequired = true;
    updateContent();
  }

  // The number of search structures published so far
  uint swapCount() const { return mContentSwapCounter; }

  int reloads = 0;
  void reloadData() override
  {
    reloads++;
    CS::MergeImplementation::reloadData();
  }
};

const std::vector<std::pair<T::FmiParamId, std::string>> PARAMS = {
    {153, "T-K"}, {139, "P-PA"}, {163, "RH-PRCNT"}};

struct GridDefInit
{
  GridDefInit()
  {
    if (exists(CONFIG))
      Identification::gridDef.init(CONFIG);
  }
};

std::string describe(CS::ServiceInterface &cs)
{
  // Everything the cache must agree on, as a comparable string
  std::string out;
  T::ProducerInfoList producers;
  cs.getProducerInfoList(SESSION, producers);
  for (uint i = 0; i < producers.getLength(); i++)
  {
    const T::ProducerInfo *p = producers.getProducerInfoByIndex(i);
    out += fmt::format("producer {} {}\n", p->mProducerId, p->mName);
  }
  T::GenerationInfoList generations;
  cs.getGenerationInfoList(SESSION, generations);
  std::vector<std::string> lines;
  for (uint i = 0; i < generations.getLength(); i++)
  {
    const T::GenerationInfo *g = generations.getGenerationInfoByIndex(i);
    lines.push_back(fmt::format("generation {} {} producer {} status {}\n",
                                g->mGenerationId,
                                g->mName,
                                g->mProducerId,
                                static_cast<int>(g->mStatus)));
    for (const auto &key : contentKeys(cs, g->mGenerationId))
      lines.push_back("  content " + key + "\n");
  }
  for (const auto &l : lines)
    out += l;
  T::FileInfoList files;
  cs.getFileInfoList(SESSION, 0, 1000000, files);
  std::vector<std::string> names;
  for (uint i = 0; i < files.getLength(); i++)
  {
    const T::FileInfo *f = files.getFileInfoByIndex(i);
    names.push_back(fmt::format("file {} {} generation {}\n", f->mFileId, f->mName, f->mGenerationId));
  }
  std::sort(names.begin(), names.end());
  for (const auto &n : names)
    out += n;
  return out;
}

void requireSame(Storage &storage, Cache &cache)
{
  const std::string expected = describe(storage);
  const std::string actual = describe(cache);
  BOOST_TEST(actual == expected);
  BOOST_TEST(contentCount(cache) == contentCount(storage));
  BOOST_TEST(fileCount(cache) == fileCount(storage));
  BOOST_TEST(generationCount(cache) == generationCount(storage));
}

const std::vector<bool> MODES = {false, true};

}  // namespace

BOOST_TEST_GLOBAL_FIXTURE(GridDefInit);

BOOST_DATA_TEST_CASE(initial_load, bdata::make(MODES), swap)
{
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  addFiles(storage, p.mProducerId, g.mGenerationId, "p", 5, PARAMS);

  Cache cache(storage, swap);
  cache.sync();
  BOOST_TEST(cache.isReady());
  requireSame(storage, cache);
  BOOST_TEST(contentCount(cache) == 15U);
}

BOOST_DATA_TEST_CASE(follows_additions_and_deletions, bdata::make(MODES), swap)
{
  Storage storage;
  Cache cache(storage, swap);
  cache.sync();
  BOOST_TEST(contentCount(cache) == 0U);

  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g1 = makeGeneration(p.mProducerId, "P:1", BASE_TIME, T::GenerationInfo::Status::Running);
  storage.addGenerationInfo(SESSION, g1);
  auto files1 = addFiles(storage, p.mProducerId, g1.mGenerationId, "g1", 3, PARAMS);
  cache.sync();
  requireSame(storage, cache);

  storage.setGenerationInfoStatusById(SESSION, g1.mGenerationId, T::GenerationInfo::Status::Ready);
  T::GenerationInfo g2 = makeGeneration(p.mProducerId, "P:2", BASE_TIME + 3600);
  storage.addGenerationInfo(SESSION, g2);
  addFiles(storage, p.mProducerId, g2.mGenerationId, "g2", 4, PARAMS);
  cache.sync();
  requireSame(storage, cache);

  storage.deleteFileInfoById(SESSION, files1[1]);
  cache.sync();
  requireSame(storage, cache);

  storage.deleteGenerationInfoById(SESSION, g1.mGenerationId);
  cache.sync();
  requireSame(storage, cache);
  BOOST_TEST(contentCount(cache) == 12U);

  storage.deleteProducerInfoById(SESSION, p.mProducerId);
  cache.sync();
  requireSame(storage, cache);
  BOOST_TEST(contentCount(cache) == 0U);
}

BOOST_DATA_TEST_CASE(follows_clear, bdata::make(MODES), swap)
{
  // Clearing the storage must empty the cache too, and the cache must follow the storage
  // also after that
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  addFiles(storage, p.mProducerId, g.mGenerationId, "p", 3, PARAMS);
  T::GeometryInfo geom;
  geom.mProducerId = p.mProducerId;
  geom.mGenerationId = g.mGenerationId;
  geom.mGeometryId = 1008;
  geom.mLevelId = 1;
  geom.mSourceId = 100;
  BOOST_TEST_REQUIRE(storage.addGeometryInfo(SESSION, geom) == 0);

  Cache cache(storage, swap);
  cache.sync();
  BOOST_TEST(contentCount(cache) == 9U);
  T::GeometryInfoList geometries;
  BOOST_TEST_REQUIRE(cache.getGeometryInfoList(SESSION, geometries) == 0);
  BOOST_TEST(geometries.getLength() == 1U);

  BOOST_TEST_REQUIRE(storage.clear(SESSION) == 0);
  cache.sync();
  requireSame(storage, cache);
  BOOST_TEST(producerCount(cache) == 0U);
  BOOST_TEST(contentCount(cache) == 0U);
  BOOST_TEST_REQUIRE(cache.getGeometryInfoList(SESSION, geometries) == 0);
  BOOST_TEST(geometries.getLength() == 0U);
  T::GeometryInfo found;
  BOOST_TEST(cache.getGeometryInfoById(SESSION, g.mGenerationId, 1008, 1, found) != 0);

  T::ProducerInfo p2 = makeProducer("Q");
  storage.addProducerInfo(SESSION, p2);
  T::GenerationInfo g2 = makeGeneration(p2.mProducerId, "Q:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g2);
  addFiles(storage, p2.mProducerId, g2.mGenerationId, "q", 2, PARAMS);
  cache.sync();
  requireSame(storage, cache);
  BOOST_TEST(contentCount(cache) == 6U);
}

BOOST_AUTO_TEST_CASE(cached_file_list_follows_the_data_server)
{
  // The data server (session 1) reports the files it has in its local cache; the files it no
  // longer reports must be dropped from the list
  Storage storage;
  Cache cache(storage, true);

  std::set<T::FileId> all;
  for (T::FileId id = 1; id <= 1000; id++)
    all.insert(id);
  BOOST_TEST_REQUIRE(cache.updateCachedFiles(1, all) == 0);
  BOOST_TEST(cache.cachedFiles().size() == 1000U);

  std::set<T::FileId> some = {3, 500, 1000, 1001};
  BOOST_TEST_REQUIRE(cache.updateCachedFiles(1, some) == 0);
  BOOST_TEST(cache.cachedFiles() == some, boost::test_tools::per_element());

  std::set<T::FileId> none;
  BOOST_TEST_REQUIRE(cache.updateCachedFiles(1, none) == 0);
  BOOST_TEST(cache.cachedFiles().empty());
}

BOOST_DATA_TEST_CASE(follows_content_replacement, bdata::make(MODES), swap)
{
  // A file registered again with new content (e.g. a rewritten file) must have its new content
  // in the cache, also when it is the most recently added file
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  auto files = addFiles(storage, p.mProducerId, g.mGenerationId, "p", 3, PARAMS);

  Cache cache(storage, swap);
  cache.sync();

  for (T::FileId fileId : {files[0], files.back()})
  {
    T::FileInfo old;
    BOOST_TEST_REQUIRE(storage.getFileInfoById(SESSION, fileId, old) == 0);
    T::FileInfo f = makeFile(p.mProducerId, g.mGenerationId, old.mName);
    T::ContentInfoList contents;
    contents.addContentInfo(makeContent(153, "T-K", 1, 0, BASE_TIME, 0));
    BOOST_TEST_REQUIRE(storage.addFileInfoWithContentList(SESSION, f, contents) == 0);
    cache.sync();
    BOOST_TEST_CONTEXT("file " << old.mName) { requireSame(storage, cache); }
  }
}

BOOST_DATA_TEST_CASE(repairs_a_generation_whose_addition_failed, bdata::make(MODES), swap)
{
  // In production a failed read for GENERATION_ADDED hid the generation from the cache until a
  // restart, and the newest model run was never served. The status change event (or a later
  // update) must repair it.
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g1 = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g1);
  addFiles(storage, p.mProducerId, g1.mGenerationId, "g1", 2, PARAMS);

  Cache cache(storage, swap);
  cache.sync();

  // The next generation id: make its read fail while the addition event is processed
  T::GenerationInfo g2 = makeGeneration(p.mProducerId, "P:2", BASE_TIME + 3600, T::GenerationInfo::Status::Running);
  storage.failingGenerations.insert(g1.mGenerationId + 1);
  storage.addGenerationInfo(SESSION, g2);
  BOOST_TEST_REQUIRE(g2.mGenerationId == g1.mGenerationId + 1);
  addFiles(storage, p.mProducerId, g2.mGenerationId, "g2", 2, PARAMS);
  {
    ExpectedErrors expected(fmt::format("the read of generation {} fails", g2.mGenerationId));
    cache.sync();
  }

  T::GenerationInfo info;
  BOOST_TEST(cache.getGenerationInfoById(SESSION, g2.mGenerationId, info) != 0,
             "the failed read should have hidden the generation");

  // The storage recovers and the model run completes
  storage.failingGenerations.clear();
  storage.setGenerationInfoStatusById(SESSION, g2.mGenerationId, T::GenerationInfo::Status::Ready);
  cache.sync();

  BOOST_TEST_REQUIRE(cache.getGenerationInfoById(SESSION, g2.mGenerationId, info) == 0);
  BOOST_TEST(static_cast<int>(info.mStatus) == static_cast<int>(T::GenerationInfo::Status::Ready));
  requireSame(storage, cache);

  T::GenerationInfo latest;
  BOOST_TEST(cache.getLastGenerationInfoByProducerIdAndStatus(
                 SESSION, p.mProducerId, T::GenerationInfo::Status::Ready, latest) == 0);
  BOOST_TEST(latest.mGenerationId == g2.mGenerationId);
}

BOOST_DATA_TEST_CASE(randomized_modifications, bdata::make(MODES), swap)
{
  Storage storage;
  Cache cache(storage, swap);
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);

  std::map<T::GenerationId, std::vector<T::FileId>> model;
  unsigned seed = 4711;
  auto rnd = [&seed]() { return seed = seed * 1103515245 + 12345, (seed >> 16) & 0x7fff; };

  for (int step = 0; step < 200; step++)
  {
    const unsigned op = rnd() % 10;
    if (op < 2 || model.empty())
    {
      T::GenerationInfo g = makeGeneration(p.mProducerId, fmt::format("P:{}", step), BASE_TIME + step);
      storage.addGenerationInfo(SESSION, g);
      model[g.mGenerationId];
    }
    else if (op < 7)
    {
      auto it = std::next(model.begin(), rnd() % model.size());
      auto files = addFiles(storage, p.mProducerId, it->first, fmt::format("f{}", step), 1 + rnd() % 3, PARAMS);
      it->second.insert(it->second.end(), files.begin(), files.end());
    }
    else if (op < 9)
    {
      auto it = std::next(model.begin(), rnd() % model.size());
      if (!it->second.empty())
      {
        const auto k = rnd() % it->second.size();
        storage.deleteFileInfoById(SESSION, it->second[k]);
        it->second.erase(it->second.begin() + k);
      }
    }
    else
    {
      auto it = std::next(model.begin(), rnd() % model.size());
      storage.deleteGenerationInfoById(SESSION, it->first);
      model.erase(it);
    }

    // Synchronize at irregular intervals so that several events are processed at once
    if (rnd() % 4 == 0)
    {
      cache.sync();
      BOOST_TEST_CONTEXT("step " << step) { requireSame(storage, cache); }
    }
  }
  cache.sync();
  requireSame(storage, cache);
}

BOOST_DATA_TEST_CASE(concurrent_updates_and_queries, bdata::make(MODES), swap)
{
  // A writer modifies the storage, a synchronizer thread applies the events to the cache and
  // readers query the cache at the same time. Meant to be run also under ThreadSanitizer.
  Storage storage;
  Cache cache(storage, swap);
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);

  std::atomic<bool> done{false};
  std::atomic<long> queries{0};

  // A generation may be deleted before the cache reads it for its addition event
  ExpectedErrors expected("generations deleted before the cache reads them");

  std::thread synchronizer(
      [&]
      {
        while (!done)
          cache.sync();
      });

  std::vector<std::thread> readers;
  for (int r = 0; r < 4; r++)
  {
    readers.emplace_back(
        [&]
        {
          while (!done)
          {
            T::GenerationInfoList generations;
            cache.getGenerationInfoList(SESSION, generations);
            for (uint i = 0; i < generations.getLength(); i++)
            {
              T::ContentInfoList list;
              cache.getContentListByGenerationId(
                  SESSION, generations.getGenerationInfoByIndex(i)->mGenerationId, 0, 0, 100000, 0, list);
            }
            uint count = 0;
            cache.getContentCount(SESSION, count);
            queries++;
          }
        });
  }

  std::vector<T::GenerationId> generations;
  for (int step = 0; step < 60; step++)
  {
    T::GenerationInfo g = makeGeneration(p.mProducerId, fmt::format("P:{}", step), BASE_TIME + step);
    storage.addGenerationInfo(SESSION, g);
    generations.push_back(g.mGenerationId);
    addFiles(storage, p.mProducerId, g.mGenerationId, fmt::format("f{}", step), 2, PARAMS);
    if (generations.size() > 5)
    {
      storage.deleteGenerationInfoById(SESSION, generations.front());
      generations.erase(generations.begin());
    }
  }

  done = true;
  synchronizer.join();
  for (auto &t : readers)
    t.join();

  cache.sync();
  requireSame(storage, cache);
  BOOST_TEST(queries > 0);
}

BOOST_AUTO_TEST_CASE(merge_maps_the_generation_of_geometry_events)
{
  // Two sources with the same raw ids (generation 1, geometry 1008): a geometry event of the
  // second source must change the second source's record in the merge, not the first one's
  auto s0 = std::make_shared<Storage>();
  auto s1 = std::make_shared<Storage>();
  T::GenerationInfo g[2];
  T::GeometryInfo geom[2];
  int n = 0;
  for (auto &storage : {s0, s1})
  {
    T::ProducerInfo p = makeProducer("P");
    BOOST_TEST_REQUIRE(storage->addProducerInfo(SESSION, p) == 0);
    g[n] = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(storage->addGenerationInfo(SESSION, g[n]) == 0);
    addFiles(*storage, p.mProducerId, g[n].mGenerationId, "p", 2, PARAMS);
    geom[n].mProducerId = p.mProducerId;
    geom[n].mGenerationId = g[n].mGenerationId;
    geom[n].mGeometryId = 1008;
    geom[n].mLevelId = 1;
    geom[n].mSourceId = 100;
    geom[n].mStatus = T::GeometryInfo::Status::Ready;
    BOOST_TEST_REQUIRE(storage->addGeometryInfo(SESSION, geom[n]) == 0);
    n++;
  }
  BOOST_TEST_REQUIRE(g[0].mGenerationId == g[1].mGenerationId);
  const T::GenerationId gen0 = g[0].mGenerationId;
  const T::GenerationId gen1 = (1ULL << 32) + g[1].mGenerationId;

  Merge merge({s0, s1});
  merge.sync();

  auto status = [&merge](T::GenerationId generationId)
  {
    T::GeometryInfo info;
    if (merge.getGeometryInfoById(SESSION, generationId, 1008, 1, info) != 0)
      return -1;
    BOOST_TEST(info.mGenerationId == generationId);
    return static_cast<int>(info.mStatus);
  };
  auto lastEventGeneration = [&merge]()
  {
    T::EventInfo e;
    BOOST_TEST_REQUIRE(merge.getLastEventInfo(SESSION, 0, e) == 0);
    return static_cast<T::GenerationId>(e.mId1);
  };
  const int ready = T::GeometryInfo::Status::Ready;
  const int running = T::GeometryInfo::Status::Running;
  const int disabled = T::GeometryInfo::Status::Disabled;

  BOOST_TEST_REQUIRE(status(gen0) == ready);
  BOOST_TEST_REQUIRE(status(gen1) == ready);
  BOOST_TEST_REQUIRE(contentKeys(merge, gen0).size() == 6U);
  BOOST_TEST_REQUIRE(contentKeys(merge, gen1).size() == 6U);

  // GEOMETRY_STATUS_CHANGED
  BOOST_TEST_REQUIRE(s1->setGeometryInfoStatusById(SESSION, g[1].mGenerationId, 1008, 1, running) == 0);
  merge.sync();
  BOOST_TEST(status(gen0) == ready);
  BOOST_TEST(status(gen1) == running);
  BOOST_TEST(lastEventGeneration() == gen1);

  // GEOMETRY_UPDATED
  geom[1].mStatus = T::GeometryInfo::Status::Disabled;
  BOOST_TEST_REQUIRE(s1->setGeometryInfo(SESSION, geom[1]) == 0);
  merge.sync();
  BOOST_TEST(status(gen0) == ready);
  BOOST_TEST(status(gen1) == disabled);
  BOOST_TEST(lastEventGeneration() == gen1);

  // GEOMETRY_DELETED
  BOOST_TEST_REQUIRE(s1->deleteGeometryInfoById(SESSION, g[1].mGenerationId, 1008, 1) == 0);
  merge.sync();
  BOOST_TEST(status(gen0) == ready);
  BOOST_TEST(status(gen1) == -1);
  BOOST_TEST(contentKeys(merge, gen0).size() == 6U);
  BOOST_TEST(lastEventGeneration() == gen1);

  // GEOMETRY_ADDED
  geom[1].mStatus = T::GeometryInfo::Status::Running;
  BOOST_TEST_REQUIRE(s1->addGeometryInfo(SESSION, geom[1]) == 0);
  merge.sync();
  BOOST_TEST(status(gen0) == ready);
  BOOST_TEST(status(gen1) == running);
  BOOST_TEST(lastEventGeneration() == gen1);
}

BOOST_AUTO_TEST_CASE(merge_of_several_sources_keeps_a_current_search_structure)
{
  // Without changes in the sources the merge must not rebuild its search structure at every
  // update, also when it merges several sources
  auto s0 = std::make_shared<Storage>();
  auto s1 = std::make_shared<Storage>();
  for (auto &storage : {s0, s1})
  {
    T::ProducerInfo p = makeProducer(storage == s0 ? "P" : "Q");
    BOOST_TEST_REQUIRE(storage->addProducerInfo(SESSION, p) == 0);
    T::GenerationInfo g = makeGeneration(p.mProducerId, p.mName + ":1", BASE_TIME);
    BOOST_TEST_REQUIRE(storage->addGenerationInfo(SESSION, g) == 0);
    addFiles(*storage, p.mProducerId, g.mGenerationId, p.mName, 2, PARAMS);
  }

  for (std::size_t sources : {1, 2})
  {
    BOOST_TEST_CONTEXT(sources << " sources")
    {
      CS::ContentServer_sptr_vec list = {s0};
      if (sources == 2)
        list.push_back(s1);
      Merge merge(list);
      merge.sync();
      BOOST_TEST_REQUIRE(contentCount(merge) == 6U * sources);
      const uint swaps = merge.swapCount();
      merge.sync();
      merge.sync();
      BOOST_TEST(merge.swapCount() == swaps);
    }
  }
}

BOOST_AUTO_TEST_CASE(merge_does_not_claim_to_add_a_producer)
{
  // The merge has no storage of its own: a producer cannot be added through it, and the request
  // must say so like the other modifying requests do
  auto s0 = std::make_shared<Storage>();
  Merge merge({s0});
  merge.sync();

  T::ProducerInfo p = makeProducer("P");
  BOOST_TEST(merge.addProducerInfo(SESSION, p) == CS::Result::NO_PERMANENT_STORAGE_DEFINED);
  T::GenerationInfo g = makeGeneration(1, "P:1", BASE_TIME);
  BOOST_TEST(merge.addGenerationInfo(SESSION, g) == CS::Result::NO_PERMANENT_STORAGE_DEFINED);
  BOOST_TEST(producerCount(merge) == 0U);
}

BOOST_AUTO_TEST_CASE(merge_does_not_claim_to_clear)
{
  // The merge cannot clear its sources: the request must not report success
  auto s0 = std::make_shared<Storage>();
  T::ProducerInfo p = makeProducer("P");
  BOOST_TEST_REQUIRE(s0->addProducerInfo(SESSION, p) == 0);
  Merge merge({s0});
  merge.sync();

  BOOST_TEST(merge.clear(SESSION) == CS::Result::NO_PERMANENT_STORAGE_DEFINED);
  merge.sync();
  BOOST_TEST(producerCount(merge) == 1U);
}

BOOST_DATA_TEST_CASE(reload_does_not_duplicate_the_records, bdata::make(MODES), swap)
{
  // A reload reads everything again; the records the cache already has must not be there twice
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  addFiles(storage, p.mProducerId, g.mGenerationId, "p", 4, PARAMS);

  Cache cache(storage, swap);
  cache.sync();
  BOOST_TEST_REQUIRE(contentCount(cache) == 12U);

  cache.reloadData();
  cache.sync();
  requireSame(storage, cache);
  BOOST_TEST(contentCount(cache) == 12U);
  BOOST_TEST(fileCount(cache) == 4U);
}

BOOST_DATA_TEST_CASE(file_added_during_the_load_is_not_added_twice, bdata::make(MODES), swap)
{
  // The cache takes the last event id before it reads the lists, so the lists can already have
  // a file whose FILE_ADDED event is processed after the load
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  addFiles(storage, p.mProducerId, g.mGenerationId, "p", 2, PARAMS);

  storage.whenProducersAreRead = [&]() { addFiles(storage, p.mProducerId, g.mGenerationId, "q", 2, PARAMS); };
  Cache cache(storage, swap);
  BOOST_TEST_REQUIRE(!storage.whenProducersAreRead);
  cache.sync();
  requireSame(storage, cache);
  BOOST_TEST(contentCount(cache) == 12U);
  BOOST_TEST(fileCount(cache) == 4U);
}

BOOST_AUTO_TEST_CASE(merge_follows_a_restarted_source)
{
  // A restarted content source has a new start time and numbers its events from one again. The
  // merge reloads it, and must then follow its events from the beginning, also when the source
  // had no events at the time of the reload.
  auto s0 = std::make_shared<Storage>();
  T::ProducerInfo p = makeProducer("P");
  BOOST_TEST_REQUIRE(s0->addProducerInfo(SESSION, p) == 0);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  BOOST_TEST_REQUIRE(s0->addGenerationInfo(SESSION, g) == 0);

  Merge merge({s0});
  merge.sync();
  addFiles(*s0, p.mProducerId, g.mGenerationId, "a", 4, PARAMS);
  merge.sync();
  BOOST_TEST_REQUIRE(fileCount(merge) == 4U);

  s0->restart();
  merge.sync();
  BOOST_TEST(fileCount(merge) == 4U);

  addFiles(*s0, p.mProducerId, g.mGenerationId, "b", 2, PARAMS);
  merge.sync();
  BOOST_TEST(fileCount(merge) == 6U);
  BOOST_TEST(contentCount(merge) == 18U);
}

BOOST_AUTO_TEST_CASE(merge_removes_the_deleted_records)
{
  // The records deleted in a source are first only marked as deleted in the merge. They must
  // be removed too, or the lists of the merge grow for as long as the process lives.
  auto s0 = std::make_shared<Storage>();
  Merge merge({s0});
  merge.sync();
  BOOST_TEST(merge.storedRecords() == "0 producers, 0 generations, 0 geometries, 0 files, 0 contents");

  T::ProducerInfo keep = makeProducer("KEEP");
  BOOST_TEST_REQUIRE(s0->addProducerInfo(SESSION, keep) == 0);
  T::GenerationInfo g0 = makeGeneration(keep.mProducerId, "KEEP:1", BASE_TIME);
  BOOST_TEST_REQUIRE(s0->addGenerationInfo(SESSION, g0) == 0);
  auto files = addFiles(*s0, keep.mProducerId, g0.mGenerationId, "k", 3, PARAMS);
  merge.sync();
  BOOST_TEST(merge.storedRecords() == "1 producers, 1 generations, 0 geometries, 3 files, 9 contents");

  // A deleted file
  BOOST_TEST_REQUIRE(s0->deleteFileInfoById(SESSION, files[0]) == 0);
  merge.sync();
  BOOST_TEST(merge.storedRecords() == "1 producers, 1 generations, 0 geometries, 2 files, 6 contents");

  // A producer that comes and goes with its generation, geometry, files and contents
  for (int round = 0; round < 3; round++)
  {
    T::ProducerInfo p = makeProducer("P");
    BOOST_TEST_REQUIRE(s0->addProducerInfo(SESSION, p) == 0);
    T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(s0->addGenerationInfo(SESSION, g) == 0);
    T::GeometryInfo geom;
    geom.mProducerId = p.mProducerId;
    geom.mGenerationId = g.mGenerationId;
    geom.mGeometryId = 1008;
    geom.mLevelId = 1;
    geom.mSourceId = 100;
    BOOST_TEST_REQUIRE(s0->addGeometryInfo(SESSION, geom) == 0);
    addFiles(*s0, p.mProducerId, g.mGenerationId, "p", 2, PARAMS);
    merge.sync();
    BOOST_TEST(merge.storedRecords() == "2 producers, 2 generations, 1 geometries, 4 files, 12 contents");

    BOOST_TEST_REQUIRE(s0->deleteProducerInfoById(SESSION, p.mProducerId) == 0);
    merge.sync();
    BOOST_TEST_CONTEXT("round " << round)
    {
      BOOST_TEST(merge.storedRecords() == "1 producers, 1 generations, 0 geometries, 2 files, 6 contents");
      BOOST_TEST(fileCount(merge) == 2U);
      BOOST_TEST(contentCount(merge) == 6U);
    }
  }
}

BOOST_DATA_TEST_CASE(updated_file_record_reaches_the_cache_and_the_merge, bdata::make(MODES), swap)
{
  // A file whose record changes (a new deletion time, a new size) keeps its id and its content.
  // The search structures must be rebuilt for such a change too.
  auto s0 = std::make_shared<Storage>();
  T::ProducerInfo p = makeProducer("P");
  BOOST_TEST_REQUIRE(s0->addProducerInfo(SESSION, p) == 0);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  BOOST_TEST_REQUIRE(s0->addGenerationInfo(SESSION, g) == 0);
  auto files = addFiles(*s0, p.mProducerId, g.mGenerationId, "a", 2, PARAMS);
  Merge merge({s0});
  merge.sync();
  Cache cache(*s0, swap);
  cache.sync();

  T::FileInfo f;
  BOOST_TEST_REQUIRE(s0->getFileInfoById(SESSION, files[0], f) == 0);
  f.mDeletionTime = BASE_TIME + 777;
  f.mSize = 4242;
  BOOST_TEST_REQUIRE(s0->setFileInfo(SESSION, f) == 0);
  merge.sync();
  cache.sync();
  T::FileInfo m;
  BOOST_TEST_REQUIRE(merge.getFileInfoById(SESSION, files[0], m) == 0);
  BOOST_TEST(m.mDeletionTime == BASE_TIME + 777);
  BOOST_TEST(m.mSize == 4242U);
  BOOST_TEST(contentCount(merge) == 6U);
  T::FileInfo c;
  BOOST_TEST_REQUIRE(cache.getFileInfoById(SESSION, files[0], c) == 0);
  BOOST_TEST(c.mDeletionTime == BASE_TIME + 777);
  BOOST_TEST(c.mSize == 4242U);
  BOOST_TEST(contentCount(cache) == 6U);
}

BOOST_AUTO_TEST_CASE(producer_parameter_lines_have_one_format)
{
  // The memory storage, the cache and the merge write the producer parameter lines (from which
  // the parameter mapping files are generated) in the same format: "geometry;1;levelId" and the
  // level with six digits
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  addFiles(storage, p.mProducerId, g.mGenerationId, "p", 1, {{153, "T-K"}});

  Cache cache(storage, false);
  cache.sync();
  auto source = std::make_shared<Storage>();
  source->addProducerInfo(SESSION, p);
  source->addGenerationInfo(SESSION, g);
  addFiles(*source, p.mProducerId, g.mGenerationId, "p", 1, {{153, "T-K"}});
  Merge merge({source});
  merge.sync();

  const auto key = T::ParamKeyTypeValue::FMI_NAME;
  std::set<std::string> expected;
  {
    std::set<std::string> lines;
    BOOST_TEST_REQUIRE(storage.getProducerParameterList(SESSION, key, key, lines) == 0);
    BOOST_TEST_REQUIRE(lines.size() == 1U);
    const std::string &line = *lines.begin();
    BOOST_TEST(line.find(";1008;1;") != std::string::npos, line);
    expected = lines;
  }
  for (CS::ServiceInterface *cs : std::vector<CS::ServiceInterface *>{&storage, &cache, &merge})
  {
    std::set<std::string> all;
    std::set<std::string> byId;
    BOOST_TEST_REQUIRE(cs->getProducerParameterList(SESSION, key, key, all) == 0);
    BOOST_TEST_REQUIRE(
        cs->getProducerParameterListByProducerId(SESSION, p.mProducerId, key, key, byId) == 0);
    BOOST_TEST(all == expected);
    BOOST_TEST(byId == expected);
  }
}

BOOST_DATA_TEST_CASE(cache_reloads_after_an_event_id_gap, bdata::make(MODES), swap)
{
  // Events lost from the window the storage retains leave a gap in the event ids: the cache
  // must reload everything instead of continuing from the next retained event
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  addFiles(storage, p.mProducerId, g.mGenerationId, "a", 2, PARAMS);

  Cache cache(storage, swap);
  cache.sync();
  requireSame(storage, cache);

  addFiles(storage, p.mProducerId, g.mGenerationId, "b", 2, PARAMS);
  storage.loseEvents();
  addFiles(storage, p.mProducerId, g.mGenerationId, "c", 2, PARAMS);
  cache.sync();
  cache.sync();
  requireSame(storage, cache);
  BOOST_TEST(fileCount(cache) == 6U);
}

BOOST_AUTO_TEST_CASE(merge_reloads_after_an_event_id_gap)
{
  auto s0 = std::make_shared<Storage>();
  T::ProducerInfo p = makeProducer("P");
  BOOST_TEST_REQUIRE(s0->addProducerInfo(SESSION, p) == 0);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  BOOST_TEST_REQUIRE(s0->addGenerationInfo(SESSION, g) == 0);

  Merge merge({s0});
  merge.sync();
  addFiles(*s0, p.mProducerId, g.mGenerationId, "a", 2, PARAMS);
  merge.sync();
  BOOST_TEST_REQUIRE(fileCount(merge) == 2U);

  addFiles(*s0, p.mProducerId, g.mGenerationId, "b", 2, PARAMS);
  s0->loseEvents();
  addFiles(*s0, p.mProducerId, g.mGenerationId, "c", 2, PARAMS);
  merge.sync();
  merge.sync();
  BOOST_TEST(fileCount(merge) == 6U);
  BOOST_TEST(contentCount(merge) == 18U);
}

BOOST_AUTO_TEST_CASE(cache_reloads_after_a_storage_clear_of_a_merge)
{
  // A merge reports a cleared source with STORAGE_CLEAR (it removes only the records of that
  // source). The cache over the merge must then reload, not keep the records of the source.
  auto s0 = std::make_shared<Storage>();
  auto s1 = std::make_shared<Storage>();
  T::ProducerInfo p = makeProducer("P");
  BOOST_TEST_REQUIRE(s0->addProducerInfo(SESSION, p) == 0);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  BOOST_TEST_REQUIRE(s0->addGenerationInfo(SESSION, g) == 0);
  addFiles(*s0, p.mProducerId, g.mGenerationId, "a", 2, PARAMS);
  T::ProducerInfo q = makeProducer("Q");
  BOOST_TEST_REQUIRE(s1->addProducerInfo(SESSION, q) == 0);
  T::GenerationInfo h = makeGeneration(q.mProducerId, "Q:1", BASE_TIME);
  BOOST_TEST_REQUIRE(s1->addGenerationInfo(SESSION, h) == 0);
  addFiles(*s1, q.mProducerId, h.mGenerationId, "b", 3, PARAMS);

  Merge merge({s0, s1});
  merge.sync();
  BOOST_TEST_REQUIRE(fileCount(merge) == 5U);

  Cache cache(merge, false);
  cache.sync();
  BOOST_TEST_REQUIRE(fileCount(cache) == 5U);

  BOOST_TEST_REQUIRE(s0->clear(SESSION) == 0);
  merge.sync();
  BOOST_TEST_REQUIRE(fileCount(merge) == 3U);
  cache.sync();
  cache.sync();
  BOOST_TEST(fileCount(cache) == 3U);
  BOOST_TEST(producerCount(cache) == 1U);
}

BOOST_DATA_TEST_CASE(cache_waits_for_a_missing_event, bdata::make(MODES), swap)
{
  // An event id can become visible after the next one (two Redis writers, PostgreSQL commits
  // out of order). The cache must not reload, nor apply the events after the missing one: it
  // waits for it and then applies the events in order.
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  addFiles(storage, p.mProducerId, g.mGenerationId, "a", 2, PARAMS);

  Cache cache(storage, swap);
  cache.sync();
  requireSame(storage, cache);

  const T::EventId missing = storage.lastEventId() + 1;
  storage.hiddenEvents.insert(missing);
  addFiles(storage, p.mProducerId, g.mGenerationId, "b", 2, PARAMS);
  addFiles(storage, p.mProducerId, g.mGenerationId, "c", 1, PARAMS);
  cache.sync();
  cache.sync();
  BOOST_TEST(cache.reloads == 0);
  BOOST_TEST(fileCount(cache) == 2U);

  storage.hiddenEvents.clear();
  cache.sync();
  BOOST_TEST(cache.reloads == 0);
  requireSame(storage, cache);
  BOOST_TEST(fileCount(cache) == 5U);
}

BOOST_DATA_TEST_CASE(cache_waits_for_a_missing_event_in_the_middle, bdata::make(MODES), swap)
{
  // The events before the missing one are applied, the ones after it are not
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);

  Cache cache(storage, swap);
  cache.sync();
  addFiles(storage, p.mProducerId, g.mGenerationId, "a", 2, PARAMS);
  storage.hiddenEvents.insert(storage.lastEventId() + 1);
  addFiles(storage, p.mProducerId, g.mGenerationId, "b", 2, PARAMS);
  cache.sync();
  BOOST_TEST(cache.reloads == 0);
  BOOST_TEST(fileCount(cache) == 2U);

  storage.hiddenEvents.clear();
  cache.sync();
  BOOST_TEST(cache.reloads == 0);
  requireSame(storage, cache);
}

BOOST_DATA_TEST_CASE(cache_reloads_when_a_missing_event_does_not_appear, bdata::make(MODES), swap)
{
  // A failed Redis ZADD or a rolled-back PostgreSQL transaction leaves a gap for good: after
  // the wait time everything is reloaded
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  addFiles(storage, p.mProducerId, g.mGenerationId, "a", 2, PARAMS);

  Cache cache(storage, swap);
  cache.sync();
  storage.hiddenEvents.insert(storage.lastEventId() + 1);
  addFiles(storage, p.mProducerId, g.mGenerationId, "b", 2, PARAMS);

  // Not within the wait time
  cache.sync();
  cache.sync();
  BOOST_TEST(cache.reloads == 0);
  BOOST_TEST(fileCount(cache) == 2U);

  // After it
  cache.setEventGapWaitTime(0);
  cache.sync();
  cache.sync();
  BOOST_TEST(cache.reloads == 1);
  requireSame(storage, cache);
  BOOST_TEST(fileCount(cache) == 4U);

  // and the later events are followed
  addFiles(storage, p.mProducerId, g.mGenerationId, "c", 1, PARAMS);
  cache.sync();
  BOOST_TEST(cache.reloads == 1);
  requireSame(storage, cache);
}

BOOST_AUTO_TEST_CASE(merge_waits_for_a_missing_event)
{
  auto s0 = std::make_shared<Storage>();
  T::ProducerInfo p = makeProducer("P");
  BOOST_TEST_REQUIRE(s0->addProducerInfo(SESSION, p) == 0);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  BOOST_TEST_REQUIRE(s0->addGenerationInfo(SESSION, g) == 0);

  Merge merge({s0});
  merge.sync();
  addFiles(*s0, p.mProducerId, g.mGenerationId, "a", 2, PARAMS);
  merge.sync();
  BOOST_TEST_REQUIRE(fileCount(merge) == 2U);

  s0->hiddenEvents.insert(s0->lastEventId() + 1);
  addFiles(*s0, p.mProducerId, g.mGenerationId, "b", 2, PARAMS);
  merge.sync();
  merge.sync();
  BOOST_TEST(merge.reloads == 0);
  BOOST_TEST(fileCount(merge) == 2U);

  s0->hiddenEvents.clear();
  merge.sync();
  BOOST_TEST(merge.reloads == 0);
  BOOST_TEST(fileCount(merge) == 4U);
  BOOST_TEST(contentCount(merge) == 12U);

  // A gap that stays reloads after the wait time
  s0->hiddenEvents.insert(s0->lastEventId() + 1);
  addFiles(*s0, p.mProducerId, g.mGenerationId, "c", 2, PARAMS);
  merge.setEventGapWaitTime(0);
  merge.sync();
  merge.sync();
  BOOST_TEST(merge.reloads == 1);
  BOOST_TEST(fileCount(merge) == 6U);
}

BOOST_AUTO_TEST_CASE(cache_over_a_cache_whose_events_were_truncated_reloads_at_once)
{
  // A cache keeps only the newest events (eventListMaxSize). A cache over it that fell behind
  // cannot get the dropped events anymore: it reloads at once, without waiting
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  addFiles(storage, p.mProducerId, g.mGenerationId, "a", 1, PARAMS);

  Cache first(storage, false);
  first.setEventListMaxLength(3);
  first.sync();
  addFiles(storage, p.mProducerId, g.mGenerationId, "b", 1, PARAMS);
  first.sync();
  Cache second(first, false);
  second.sync();
  BOOST_TEST_REQUIRE(fileCount(second) == 2U);

  addFiles(storage, p.mProducerId, g.mGenerationId, "c", 5, PARAMS);
  first.sync();
  second.sync();
  BOOST_TEST(second.reloads == 1);
  BOOST_TEST(fileCount(second) == 7U);
  BOOST_TEST(describe(second) == describe(storage));
}

namespace
{
// A file with contents in another geometry and on another level type: two pressure levels of
// T-K and a parameter without a name
void addUpperAirFile(Storage &storage,
                     T::ProducerId producerId,
                     T::GenerationId generationId,
                     const std::string &name,
                     time_t forecastTime)
{
  T::FileInfo f = makeFile(producerId, generationId, name);
  T::ContentInfoList contents;
  contents.addContentInfo(makeContent(153, "T-K", 2, 850, forecastTime, 0, 1010));
  contents.addContentInfo(makeContent(153, "T-K", 2, 500, forecastTime, 1, 1010));
  contents.addContentInfo(makeContent(999, "", 2, 500, forecastTime, 2, 1010));
  BOOST_TEST_REQUIRE(storage.addFileInfoWithContentList(SESSION, f, contents) == 0);
}

T::GeometrySummaryMap_sptr summaries(CS::ServiceInterface &cs)
{
  T::GeometrySummaryMap_sptr result;
  BOOST_TEST_REQUIRE(cs.getGeometrySummaries(SESSION, result) == 0);
  BOOST_TEST_REQUIRE(result != nullptr);
  return result;
}

// The summaries must tell the same as the requests of the content of each geometry, and there
// must be a summary of each geometry with contents
void requireSummariesMatch(CS::ServiceInterface &cs, const T::GeometrySummaryMap &summaries)
{
  const auto key = T::ParamKeyTypeValue::FMI_NAME;
  T::GenerationInfoList generations;
  BOOST_TEST_REQUIRE(cs.getGenerationInfoList(SESSION, generations) == 0);
  std::set<T::GeometrySummaryKey> expectedKeys;
  for (uint i = 0; i < generations.getLength(); i++)
  {
    std::set<T::GeometryId> geometries;
    const T::GenerationId gen = generations.getGenerationInfoByIndex(i)->mGenerationId;
    BOOST_TEST_REQUIRE(cs.getContentGeometryIdListByGenerationId(SESSION, gen, geometries) == 0);
    for (auto geom : geometries)
      expectedKeys.insert({gen, geom});
  }
  std::set<T::GeometrySummaryKey> keys;
  for (const auto &item : summaries)
    keys.insert(item.first);
  BOOST_TEST((keys == expectedKeys));

  for (const auto &item : summaries)
  {
    const T::GenerationId gen = item.first.first;
    const T::GeometryId geom = item.first.second;
    BOOST_TEST_CONTEXT("generation " << gen << " geometry " << geom)
    {
      const T::GeometrySummary &summary = *item.second;
      std::set<std::string> times;
      std::set<std::string> params;
      BOOST_TEST_REQUIRE(cs.getContentTimeListByGenerationAndGeometryId(SESSION, gen, geom, times) == 0);
      BOOST_TEST_REQUIRE(cs.getContentParamKeyListByGenerationAndGeometryId(SESSION, gen, geom, key, params) == 0);
      BOOST_TEST((summary.mTimes == times));
      BOOST_TEST((summary.mParamKeys == params));
      BOOST_TEST(!summary.mLevels.empty());

      for (const auto &level : summary.mLevels)
      {
        BOOST_TEST_CONTEXT("level type " << level.first)
        {
          std::set<std::string> levelTimes;
          std::set<std::string> levelParams;
          std::set<T::ParamLevel> levels;
          BOOST_TEST_REQUIRE(cs.getContentTimeListByGenerationGeometryAndLevelId(SESSION, gen, geom, level.first, levelTimes) == 0);
          BOOST_TEST_REQUIRE(cs.getContentParamKeyListByGenerationGeometryAndLevelId(SESSION, gen, geom, level.first, key, levelParams) == 0);
          BOOST_TEST_REQUIRE(cs.getContentLevelListByGenerationGeometryAndLevelId(SESSION, gen, geom, level.first, levels) == 0);
          BOOST_TEST((level.second.mTimes == levelTimes));
          BOOST_TEST((level.second.mParamKeys == levelParams));
          BOOST_TEST((level.second.mLevels == levels));
        }
      }
    }
  }
}

const T::GeometrySummary &summaryOf(const T::GeometrySummaryMap &map, T::GenerationId gen, T::GeometryId geom)
{
  auto it = map.find({gen, geom});
  BOOST_TEST_REQUIRE((it != map.end()));
  return *it->second;
}
}  // namespace

BOOST_DATA_TEST_CASE(geometry_summaries_match_the_content_requests, bdata::make(MODES), swap)
{
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g1 = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g1);
  addFiles(storage, p.mProducerId, g1.mGenerationId, "g1", 3, PARAMS);
  addUpperAirFile(storage, p.mProducerId, g1.mGenerationId, "g1_upper.grib", BASE_TIME + 3600);
  T::GenerationInfo g2 = makeGeneration(p.mProducerId, "P:2", BASE_TIME + 3600);
  storage.addGenerationInfo(SESSION, g2);
  addFiles(storage, p.mProducerId, g2.mGenerationId, "g2", 2, PARAMS);
  // A generation without contents has no summaries
  T::GenerationInfo g3 = makeGeneration(p.mProducerId, "P:3", BASE_TIME + 7200, T::GenerationInfo::Status::Running);
  storage.addGenerationInfo(SESSION, g3);

  Cache cache(storage, swap);
  cache.sync();
  auto map = summaries(cache);
  BOOST_TEST(map->size() == 3U);
  requireSummariesMatch(cache, *map);

  const auto &upper = summaryOf(*map, g1.mGenerationId, 1010);
  BOOST_TEST(upper.mLevels.size() == 1U);
  BOOST_TEST((upper.mParamKeys == std::set<std::string>{"FMI-999", "T-K"}));
  BOOST_TEST((upper.mLevels.at(2).mLevels == std::set<T::ParamLevel>{500, 850}));
  BOOST_TEST(summaryOf(*map, g1.mGenerationId, 1008).mTimes.size() == 3U);

  // The generations get their content time ranges in the same update
  T::GenerationInfo info;
  BOOST_TEST_REQUIRE(cache.getGenerationInfoById(SESSION, g1.mGenerationId, info) == 0);
  BOOST_TEST(info.mContentStartTime == BASE_TIME);
  BOOST_TEST(info.mContentEndTime == BASE_TIME + 2 * 3600);
  BOOST_TEST(info.mContentHash != 0U);
  BOOST_TEST_REQUIRE(cache.getGenerationInfoById(SESSION, g3.mGenerationId, info) == 0);
  BOOST_TEST(info.mContentStartTime == 0);
  BOOST_TEST(info.mContentHash == 0U);
}

BOOST_DATA_TEST_CASE(unchanged_geometry_summaries_are_shared, bdata::make(MODES), swap)
{
  // A summary is built again only when the contents of its geometry change
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g1 = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g1);
  addFiles(storage, p.mProducerId, g1.mGenerationId, "g1", 2, PARAMS);
  T::GenerationInfo g2 = makeGeneration(p.mProducerId, "P:2", BASE_TIME + 3600, T::GenerationInfo::Status::Running);
  storage.addGenerationInfo(SESSION, g2);
  addFiles(storage, p.mProducerId, g2.mGenerationId, "g2", 2, PARAMS);

  Cache cache(storage, swap);
  cache.sync();
  auto before = summaries(cache);

  // Contents added to the second generation in the same geometry: no change of any
  // modification time is needed
  addUpperAirFile(storage, p.mProducerId, g2.mGenerationId, "g2_upper.grib", BASE_TIME + 7200);
  addFiles(storage, p.mProducerId, g2.mGenerationId, "g2b", 3, {{153, "T-K"}});
  cache.sync();
  auto after = summaries(cache);
  requireSummariesMatch(cache, *after);

  BOOST_TEST(before->at({g1.mGenerationId, 1008}) == after->at({g1.mGenerationId, 1008}));
  BOOST_TEST(before->at({g2.mGenerationId, 1008}) != after->at({g2.mGenerationId, 1008}));
  BOOST_TEST(summaryOf(*after, g2.mGenerationId, 1008).mTimes.size() == 3U);
  BOOST_TEST(summaryOf(*after, g2.mGenerationId, 1010).mTimes.size() == 1U);

  // An update without changes keeps all of them
  cache.sync();
  auto again = summaries(cache);
  for (const auto &item : *after)
    BOOST_TEST(again->at(item.first) == item.second);

  // Deleted contents and generations
  storage.deleteGenerationInfoById(SESSION, g1.mGenerationId);
  cache.sync();
  auto deleted = summaries(cache);
  requireSummariesMatch(cache, *deleted);
  BOOST_TEST(deleted->count({g1.mGenerationId, 1008}) == 0U);
  BOOST_TEST(deleted->at({g2.mGenerationId, 1010}) == after->at({g2.mGenerationId, 1010}));
}

BOOST_DATA_TEST_CASE(geometry_summaries_keep_each_parameter_key_of_an_fmi_id, bdata::make(MODES), swap)
{
  // The contents of an FMI id with a name and without one have different parameter keys, and a
  // content without an FMI id has its name as the key
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  T::FileInfo f = makeFile(p.mProducerId, g.mGenerationId, "names.grib");
  T::ContentInfoList contents;
  contents.addContentInfo(makeContent(153, "T-K", 1, 0, BASE_TIME, 0));
  contents.addContentInfo(makeContent(153, "", 1, 0, BASE_TIME + 3600, 1));
  contents.addContentInfo(makeContent(0, "NAMED", 1, 0, BASE_TIME, 2));
  contents.addContentInfo(makeContent(0, "", 1, 0, BASE_TIME, 3));
  BOOST_TEST_REQUIRE(storage.addFileInfoWithContentList(SESSION, f, contents) == 0);

  Cache cache(storage, swap);
  cache.sync();
  auto map = summaries(cache);
  requireSummariesMatch(cache, *map);
  BOOST_TEST((summaryOf(*map, g.mGenerationId, 1008).mParamKeys ==
              std::set<std::string>{"FMI-153", "NAMED", "T-K"}));
}

BOOST_DATA_TEST_CASE(geometry_summary_follows_a_parameter_name_change, bdata::make(MODES), swap)
{
  // A content updated with only another parameter name changes the summary
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  auto files = addFiles(storage, p.mProducerId, g.mGenerationId, "g", 1, {{153, "T-K"}});

  Cache cache(storage, swap);
  cache.sync();
  BOOST_TEST((summaryOf(*summaries(cache), g.mGenerationId, 1008).mParamKeys == std::set<std::string>{"T-K"}));

  T::ContentInfo content;
  BOOST_TEST_REQUIRE(storage.getContentInfo(SESSION, files[0], 0, content) == 0);
  content.setFmiParameterName("T-C");
  BOOST_TEST_REQUIRE(storage.setContentInfo(SESSION, content) == 0);
  // A content changed in place does not change the hashes the content swap mode compares, so a
  // file of another geometry is added for a new search structure to be built
  addUpperAirFile(storage, p.mProducerId, g.mGenerationId, "g_upper.grib", BASE_TIME);
  cache.sync();
  auto map = summaries(cache);
  requireSummariesMatch(cache, *map);
  BOOST_TEST((summaryOf(*map, g.mGenerationId, 1008).mParamKeys == std::set<std::string>{"T-C"}));
}

BOOST_DATA_TEST_CASE(geometry_summaries_follow_the_deletions_of_the_requests, bdata::make(MODES), swap)
{
  // Without the content swap the events mark the deleted contents in the active search
  // structure, and the requests leave them out before the next update of the structure: so
  // must the summaries. With the swap the deletions wait for the next structure.
  Storage storage;
  T::ProducerInfo p = makeProducer("P");
  storage.addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  storage.addGenerationInfo(SESSION, g);
  auto files = addFiles(storage, p.mProducerId, g.mGenerationId, "g", 3, PARAMS);
  addUpperAirFile(storage, p.mProducerId, g.mGenerationId, "g_upper.grib", BASE_TIME);

  Cache cache(storage, swap);
  cache.sync();
  auto before = summaries(cache);

  T::FileInfo upper;
  BOOST_TEST_REQUIRE(storage.getFileInfoByName(SESSION, "g_upper.grib", upper) == 0);
  BOOST_TEST_REQUIRE(storage.deleteFileInfoById(SESSION, upper.mFileId) == 0);
  BOOST_TEST_REQUIRE(storage.deleteFileInfoById(SESSION, files[0]) == 0);
  BOOST_TEST_REQUIRE(storage.deleteContentInfo(SESSION, files[1], 0) == 0);
  cache.processPendingEvents();

  auto map = summaries(cache);
  requireSummariesMatch(cache, *map);
  if (swap)
    BOOST_TEST(map == before);
  else
  {
    BOOST_TEST(map->count({g.mGenerationId, 1010}) == 0U);
    BOOST_TEST(summaryOf(*map, g.mGenerationId, 1008).mTimes.size() == 2U);
  }

  // Without new deletions the same summaries are returned
  BOOST_TEST(summaries(cache) == map);

  cache.sync();
  auto after = summaries(cache);
  requireSummariesMatch(cache, *after);
  BOOST_TEST(after->count({g.mGenerationId, 1010}) == 0U);
}

BOOST_AUTO_TEST_CASE(merge_builds_geometry_summaries)
{
  auto s0 = std::make_shared<Storage>();
  auto s1 = std::make_shared<Storage>();
  T::GenerationId generations[2];
  int n = 0;
  for (auto &storage : {s0, s1})
  {
    T::ProducerInfo p = makeProducer(storage == s0 ? "P" : "Q");
    BOOST_TEST_REQUIRE(storage->addProducerInfo(SESSION, p) == 0);
    T::GenerationInfo g = makeGeneration(p.mProducerId, p.mName + ":1", BASE_TIME);
    BOOST_TEST_REQUIRE(storage->addGenerationInfo(SESSION, g) == 0);
    addFiles(*storage, p.mProducerId, g.mGenerationId, p.mName, 2, PARAMS);
    generations[n++] = g.mGenerationId;
  }

  Merge merge({s0, s1});
  merge.sync();
  auto before = summaries(merge);
  BOOST_TEST(before->size() == 2U);
  requireSummariesMatch(merge, *before);

  T::ProducerInfo q;
  BOOST_TEST_REQUIRE(s1->getProducerInfoByName(SESSION, "Q", q) == 0);
  addUpperAirFile(*s1, q.mProducerId, generations[1], "q_upper.grib", BASE_TIME);
  merge.sync();
  auto after = summaries(merge);
  BOOST_TEST(after->size() == 3U);
  requireSummariesMatch(merge, *after);
  BOOST_TEST(before->at({generations[0], 1008}) == after->at({generations[0], 1008}));
}
