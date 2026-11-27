// Tests for the in-memory content server (ContentServer::MemoryImplementation) through the public
// ContentServer::ServiceInterface: registration of producers, generations, files and content,
// lookups and searches, cascading deletes and the event list that the content caches follow.

#define BOOST_TEST_MODULE ContentServerMemoryTest
#include <boost/test/included/unit_test.hpp>
#include <grid-files/identification/GridDef.h>
#include <fmt/format.h>
#include <grid-files/grid/Typedefs.h>
#include <filesystem>
#include <map>
#include <memory>
#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "TestCommon.h"
#include "ContentFixtures.h"
#include "contentServer/definition/EventInfo.h"
#include "contentServer/definition/ServiceResults.h"
#include "contentServer/memory/MemoryImplementation.h"
#include "../src/contentServer/definition/ContentInfo.h"
#include "../src/contentServer/definition/ContentInfoList.h"
#include "../src/contentServer/definition/EventInfoList.h"
#include "../src/contentServer/definition/FileAndContent.h"
#include "../src/contentServer/definition/FileInfo.h"
#include "../src/contentServer/definition/GenerationInfo.h"
#include "../src/contentServer/definition/GenerationInfoList.h"
#include "../src/contentServer/definition/ProducerInfo.h"
#include "../src/contentServer/definition/ServiceInterface.h"

using namespace SmartMet;
using namespace GridTest;
namespace CS = ContentServer;

namespace
{
std::unique_ptr<CS::MemoryImplementation> newServer()
{
  auto cs = std::make_unique<CS::MemoryImplementation>();
  // no load/save/sync, events enabled
  cs->init(false, false, false, true, "/nonexistent", 0);
  return cs;
}

std::vector<uint> eventTypes(CS::ServiceInterface &cs, T::EventId startId = 0)
{
  T::EventInfoList list;
  BOOST_TEST_REQUIRE(cs.getEventInfoList(SESSION, 0, startId, 100000, list) == 0);
  std::vector<uint> types;
  for (T::EventInfo *e = list.getFirstEvent(); e != nullptr; e = e->nextItem)
    types.push_back(e->mType);
  return types;
}

T::EventId lastEventId(CS::ServiceInterface &cs)
{
  T::EventInfo e;
  cs.getLastEventInfo(SESSION, 0, e);
  return e.mEventId;
}

// Parameter name searches use the FMI parameter definitions
struct GridDefInit
{
  GridDefInit()
  {
    if (exists(CONFIG))
      Identification::gridDef.init(CONFIG);
  }
};

const std::vector<std::pair<T::FmiParamId, std::string>> PARAMS = {
    {153, "T-K"}, {139, "P-PA"}, {163, "RH-PRCNT"}};

// A producer with two generations of 4 forecast times x 3 parameters
struct World
{
  std::unique_ptr<CS::MemoryImplementation> cs = newServer();
  T::ProducerId producer = 0;
  T::GenerationId gen1 = 0;
  T::GenerationId gen2 = 0;
  std::vector<T::FileId> files1;
  std::vector<T::FileId> files2;

  World()
  {
    T::ProducerInfo p = makeProducer("ECMWF");
    BOOST_TEST_REQUIRE(cs->addProducerInfo(SESSION, p) == 0);
    producer = p.mProducerId;

    T::GenerationInfo g1 = makeGeneration(producer, "ECMWF:20260101T000000", BASE_TIME);
    BOOST_TEST_REQUIRE(cs->addGenerationInfo(SESSION, g1) == 0);
    gen1 = g1.mGenerationId;

    T::GenerationInfo g2 = makeGeneration(producer, "ECMWF:20260101T120000", BASE_TIME + 43200);
    BOOST_TEST_REQUIRE(cs->addGenerationInfo(SESSION, g2) == 0);
    gen2 = g2.mGenerationId;

    files1 = addFiles(*cs, producer, gen1, "gen1", 4, PARAMS);
    files2 = addFiles(*cs, producer, gen2, "gen2", 4, PARAMS);
  }
};
}  // namespace

BOOST_TEST_GLOBAL_FIXTURE(GridDefInit);

BOOST_AUTO_TEST_CASE(registration_and_lookups)
{
  World w;
  auto &cs = *w.cs;

  BOOST_TEST(producerCount(cs) == 1U);
  BOOST_TEST(generationCount(cs) == 2U);
  BOOST_TEST(fileCount(cs) == 8U);
  BOOST_TEST(contentCount(cs) == 24U);

  // ids are assigned by the server
  BOOST_TEST(w.producer > 0U);
  BOOST_TEST(w.gen1 > 0U);
  BOOST_TEST(w.gen2 != w.gen1);

  T::ProducerInfo p;
  BOOST_TEST(cs.getProducerInfoByName(SESSION, "ECMWF", p) == 0);
  BOOST_TEST(p.mProducerId == w.producer);
  BOOST_TEST(cs.getProducerInfoByName(SESSION, "nonexistent", p) == CS::Result::DATA_NOT_FOUND);

  T::GenerationInfo g;
  BOOST_TEST(cs.getGenerationInfoByName(SESSION, "ECMWF:20260101T120000", g) == 0);
  BOOST_TEST(g.mGenerationId == w.gen2);

  T::FileInfo f;
  BOOST_TEST(cs.getFileInfoByName(SESSION, "gen1_002.grib", f) == 0);
  BOOST_TEST(f.mFileId == w.files1[2]);
  BOOST_TEST(f.mGenerationId == w.gen1);

  T::ContentInfoList list;
  BOOST_TEST(cs.getContentListByFileId(SESSION, w.files1[2], list) == 0);
  BOOST_TEST(list.getLength() == 3U);
  for (uint i = 0; i < list.getLength(); i++)
  {
    // the server fills the file data into the content records
    const T::ContentInfo *c = list.getContentInfoByIndex(i);
    BOOST_TEST(c->mFileId == w.files1[2]);
    BOOST_TEST(c->mProducerId == w.producer);
    BOOST_TEST(c->mGenerationId == w.gen1);
    BOOST_TEST(c->mForecastTimeUTC == BASE_TIME + 2 * 3600);
  }

  BOOST_TEST(contentKeys(cs, w.gen1).size() == 12U);
  BOOST_TEST(contentKeys(cs, w.gen2).size() == 12U);
}

BOOST_AUTO_TEST_CASE(duplicates_and_inconsistent_records_are_rejected)
{
  World w;
  auto &cs = *w.cs;

  T::ProducerInfo p = makeProducer("ECMWF");
  BOOST_TEST(cs.addProducerInfo(SESSION, p) == CS::Result::PRODUCER_NAME_ALREADY_REGISTERED);

  // a file must refer to an existing producer and generation of that producer
  T::ProducerInfo other = makeProducer("OTHER");
  BOOST_TEST_REQUIRE(cs.addProducerInfo(SESSION, other) == 0);

  T::ContentInfoList empty;
  T::FileInfo f = makeFile(other.mProducerId, w.gen1, "mismatch.grib");
  BOOST_TEST(cs.addFileInfoWithContentList(SESSION, f, empty) ==
             CS::Result::PRODUCER_AND_GENERATION_DO_NOT_MATCH);

  T::FileInfo f2 = makeFile(w.producer, 999999, "nogeneration.grib");
  BOOST_TEST(cs.addFileInfoWithContentList(SESSION, f2, empty) == CS::Result::UNKNOWN_GENERATION_ID);

  BOOST_TEST(fileCount(cs) == 8U);
}

BOOST_AUTO_TEST_CASE(parameter_and_time_searches, *fixtures({CONFIG}))
{
  requireFixture(CONFIG);
  World w;
  auto &cs = *w.cs;

  // All forecast times of P-PA in generation 1
  T::ContentInfoList list;
  BOOST_TEST(cs.getContentListByParameterAndGenerationId(SESSION,
                                                         w.gen1,
                                                         T::ParamKeyTypeValue::FMI_NAME,
                                                         "P-PA",
                                                         1,
                                                         0,
                                                         0,
                                                         -1,
                                                         -1,
                                                         -1,
                                                         BASE_TIME,
                                                         BASE_TIME + 10 * 3600,
                                                         0,
                                                         list) == 0);
  BOOST_TEST(list.getLength() == 4U);
  for (uint i = 0; i < list.getLength(); i++)
    BOOST_TEST(list.getContentInfoByIndex(i)->mFmiParameterId == 139U);

  // Time range limited search
  T::ContentInfoList list2;
  BOOST_TEST(cs.getContentListByGenerationIdAndTimeRange(
                 SESSION, w.gen2, BASE_TIME + 3600, BASE_TIME + 2 * 3600, list2) == 0);
  BOOST_TEST(list2.getLength() == 6U);

  time_t start = 0;
  time_t end = 0;
  BOOST_TEST(cs.getContentTimeRangeByGenerationId(SESSION, w.gen1, start, end) == 0);
  BOOST_TEST(start == BASE_TIME);
  BOOST_TEST(end == BASE_TIME + 3 * 3600);

  std::set<std::string> times;
  BOOST_TEST(cs.getContentTimeListByGenerationId(SESSION, w.gen1, times) == 0);
  BOOST_TEST(times.size() == 4U);

  T::GenerationInfo latest;
  BOOST_TEST(cs.getLastGenerationInfoByProducerIdAndStatus(
                 SESSION, w.producer, T::GenerationInfo::Status::Ready, latest) == 0);
  BOOST_TEST(latest.mGenerationId == w.gen2);
}

BOOST_AUTO_TEST_CASE(time_range_follows_new_content)
{
  // The content time range of a generation must include content added after it was first asked
  World w;
  auto &cs = *w.cs;
  time_t start = 0;
  time_t end = 0;
  BOOST_TEST_REQUIRE(cs.getContentTimeRangeByProducerAndGenerationId(SESSION, w.producer, w.gen1, start, end) == 0);
  BOOST_TEST(end == BASE_TIME + 3 * 3600);

  T::FileInfo f = makeFile(w.producer, w.gen1, "gen1_late.grib");
  T::ContentInfoList contents;
  contents.addContentInfo(makeContent(153, "T-K", 1, 0, BASE_TIME + 10 * 3600, 0));
  BOOST_TEST_REQUIRE(cs.addFileInfoWithContentList(SESSION, f, contents) == 0);

  BOOST_TEST_REQUIRE(cs.getContentTimeRangeByProducerAndGenerationId(SESSION, w.producer, w.gen1, start, end) == 0);
  BOOST_TEST(start == BASE_TIME);
  BOOST_TEST(end == BASE_TIME + 10 * 3600);
}

BOOST_AUTO_TEST_CASE(set_content_info_stores_the_new_values)
{
  World w;
  T::ContentInfo info;
  BOOST_TEST_REQUIRE(w.cs->getContentInfo(SESSION, w.files1[0], 0, info) == 0);
  info.mFilePosition = 123456;
  info.mMessageSize = 789;
  BOOST_TEST_REQUIRE(w.cs->setContentInfo(SESSION, info) == 0);

  T::ContentInfo changed;
  BOOST_TEST_REQUIRE(w.cs->getContentInfo(SESSION, w.files1[0], 0, changed) == 0);
  BOOST_TEST(changed.mFilePosition == 123456U);
  BOOST_TEST(changed.mMessageSize == 789U);

  T::ContentInfoList list;
  BOOST_TEST_REQUIRE(w.cs->getContentListByFileId(SESSION, w.files1[0], list) == 0);
  BOOST_TEST_REQUIRE(list.getLength() > 0U);
  BOOST_TEST(list.getContentInfoByIndex(0)->mFilePosition == 123456U);
}

BOOST_AUTO_TEST_CASE(cascading_deletes)
{
  World w;
  auto &cs = *w.cs;

  // Deleting a file deletes its content
  BOOST_TEST(cs.deleteFileInfoById(SESSION, w.files1[0]) == 0);
  BOOST_TEST(fileCount(cs) == 7U);
  BOOST_TEST(contentCount(cs) == 21U);
  T::ContentInfoList list;
  cs.getContentListByFileId(SESSION, w.files1[0], list);
  BOOST_TEST(list.getLength() == 0U);

  // Deleting a generation deletes its files and content
  BOOST_TEST(cs.deleteGenerationInfoById(SESSION, w.gen1) == 0);
  BOOST_TEST(generationCount(cs) == 1U);
  BOOST_TEST(fileCount(cs) == 4U);
  BOOST_TEST(contentCount(cs) == 12U);
  BOOST_TEST(contentKeys(cs, w.gen1).empty());

  // Deleting the producer deletes everything below it
  BOOST_TEST(cs.deleteProducerInfoById(SESSION, w.producer) == 0);
  BOOST_TEST(producerCount(cs) == 0U);
  BOOST_TEST(generationCount(cs) == 0U);
  BOOST_TEST(fileCount(cs) == 0U);
  BOOST_TEST(contentCount(cs) == 0U);
}

BOOST_AUTO_TEST_CASE(events_follow_the_modifications)
{
  auto cs = newServer();
  const T::EventId start = lastEventId(*cs);

  T::ProducerInfo p = makeProducer("P");
  cs->addProducerInfo(SESSION, p);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME, T::GenerationInfo::Status::Running);
  cs->addGenerationInfo(SESSION, g);
  auto files = addFiles(*cs, p.mProducerId, g.mGenerationId, "p", 2, PARAMS);
  cs->setGenerationInfoStatusById(SESSION, g.mGenerationId, T::GenerationInfo::Status::Ready);
  cs->deleteFileInfoById(SESSION, files[0]);
  cs->deleteGenerationInfoById(SESSION, g.mGenerationId);

  const std::vector<uint> expected = {CS::EventType::PRODUCER_ADDED,
                                      CS::EventType::GENERATION_ADDED,
                                      CS::EventType::FILE_ADDED,
                                      CS::EventType::FILE_ADDED,
                                      CS::EventType::GENERATION_STATUS_CHANGED,
                                      CS::EventType::FILE_DELETED,
                                      CS::EventType::GENERATION_DELETED};
  const auto types = eventTypes(*cs, start + 1);
  BOOST_TEST(types == expected, boost::test_tools::per_element());

  // Event ids increase by one
  T::EventInfoList list;
  cs->getEventInfoList(SESSION, 0, start + 1, 1000, list);
  T::EventId prev = start;
  for (T::EventInfo *e = list.getFirstEvent(); e != nullptr; e = e->nextItem)
  {
    BOOST_TEST(e->mEventId == prev + 1);
    prev = e->mEventId;
  }
  BOOST_TEST(lastEventId(*cs) == prev);
}

BOOST_AUTO_TEST_CASE(readding_a_file_replaces_its_content_and_reports_an_update)
{
  // Re-registering a file with the same name keeps the file id, replaces the content and must
  // be reported as FILE_UPDATED so that the content caches reload the content of the file.
  // This must also hold for the most recently added file.
  World w;
  auto &cs = *w.cs;

  for (T::FileId fileId : {w.files1[1], w.files2.back()})
  {
    T::FileInfo old;
    BOOST_TEST_REQUIRE(cs.getFileInfoById(SESSION, fileId, old) == 0);

    const T::EventId before = lastEventId(cs);
    T::FileInfo f = makeFile(old.mProducerId, old.mGenerationId, old.mName);
    T::ContentInfoList contents;
    contents.addContentInfo(makeContent(9, "WS-MS", 1, 0, BASE_TIME, 0));
    BOOST_TEST_REQUIRE(cs.addFileInfoWithContentList(SESSION, f, contents) == 0);

    BOOST_TEST_CONTEXT("file " << old.mName)
    {
      BOOST_TEST(f.mFileId == fileId);
      T::ContentInfoList list;
      cs.getContentListByFileId(SESSION, fileId, list);
      BOOST_TEST_REQUIRE(list.getLength() == 1U);
      BOOST_TEST(list.getContentInfoByIndex(0)->mFmiParameterId == 9U);

      const auto types = eventTypes(cs, before + 1);
      BOOST_TEST_REQUIRE(types.size() == 1U);
      BOOST_TEST(types[0] == static_cast<uint>(CS::EventType::FILE_UPDATED));
    }
  }
  BOOST_TEST(fileCount(cs) == 8U);
  BOOST_TEST(contentCount(cs) == 24U - 6U + 2U);
}

BOOST_AUTO_TEST_CASE(batch_additions_report_every_new_file)
{
  // Every new file of a batch must be reported as FILE_ADDED, and an existing file of the batch
  // as FILE_UPDATED when its content is replaced
  World w;
  auto &cs = *w.cs;

  std::vector<T::FileAndContent> batch(4);
  for (int i = 0; i < 3; i++)
  {
    batch[i].mFileInfo = makeFile(w.producer, w.gen2, fmt::format("batch_{}.grib", i));
    batch[i].mContentInfoList.addContentInfo(makeContent(153, "T-K", 1, 0, BASE_TIME + 3600 * i, 0));
  }
  T::FileInfo existing;
  BOOST_TEST_REQUIRE(cs.getFileInfoById(SESSION, w.files2[0], existing) == 0);
  batch[3].mFileInfo = makeFile(w.producer, w.gen2, existing.mName);
  batch[3].mContentInfoList.addContentInfo(makeContent(153, "T-K", 1, 0, BASE_TIME, 0));

  const T::EventId before = lastEventId(cs);
  BOOST_TEST_REQUIRE(cs.addFileInfoListWithContent(SESSION, 1, batch) == 0);

  std::vector<uint> expected(3, static_cast<uint>(CS::EventType::FILE_ADDED));
  expected.push_back(static_cast<uint>(CS::EventType::FILE_UPDATED));
  const auto types = eventTypes(cs, before + 1);
  BOOST_TEST(types == expected, boost::test_tools::per_element());

  BOOST_TEST(fileCount(cs) == 11U);
  BOOST_TEST(contentCount(cs) == 24U + 3U - 3U + 1U);
}

BOOST_AUTO_TEST_CASE(batch_additions_do_not_keep_the_records_of_the_caller)
{
  // The server must store its own copies of the records of a batch: the caller may change or
  // destroy the batch after the call
  World w;
  auto &cs = *w.cs;

  {
    std::vector<T::FileAndContent> batch(3);
    for (int i = 0; i < 3; i++)
    {
      batch[i].mFileInfo = makeFile(w.producer, w.gen2, fmt::format("batch_{}.grib", i));
      batch[i].mContentInfoList.addContentInfo(
          makeContent(153, "T-K", 1, 0, BASE_TIME + 3600 * (10 + i), 0));
    }
    BOOST_TEST_REQUIRE(cs.addFileInfoListWithContent(SESSION, 0, batch) == 0);

    for (auto &ff : batch)
    {
      T::ContentInfo *c = ff.mContentInfoList.getContentInfoByIndex(0);
      c->mFmiParameterId = 999;
      c->mFmiParameterLevelId = 99;
      c->setForecastTime(BASE_TIME - 86400);
    }
  }

  // The parameter searches use another list than the searches by file
  T::ContentInfoList list;
  BOOST_TEST(cs.getContentListByParameterAndGenerationId(SESSION,
                                                         w.gen2,
                                                         T::ParamKeyTypeValue::FMI_ID,
                                                         "153",
                                                         1,
                                                         0,
                                                         0,
                                                         -1,
                                                         -1,
                                                         -1,
                                                         BASE_TIME + 10 * 3600,
                                                         BASE_TIME + 12 * 3600,
                                                         0,
                                                         list) == 0);
  BOOST_TEST_REQUIRE(list.getLength() == 3U);
  for (uint i = 0; i < 3; i++)
  {
    const T::ContentInfo *c = list.getContentInfoByIndex(i);
    BOOST_TEST(c->mFmiParameterId == 153U);
    BOOST_TEST(c->mForecastTimeUTC == BASE_TIME + 3600 * (10 + i));
  }

  // A change to a file of the batch is seen also when the file is searched by its name
  T::FileInfo file;
  BOOST_TEST_REQUIRE(cs.getFileInfoByName(SESSION, "batch_1.grib", file) == 0);
  file.mSourceId = 555;
  BOOST_TEST_REQUIRE(cs.setFileInfo(SESSION, file) == 0);
  T::FileInfo byName;
  BOOST_TEST_REQUIRE(cs.getFileInfoByName(SESSION, "batch_1.grib", byName) == 0);
  BOOST_TEST(byName.mSourceId == 555U);
}

BOOST_AUTO_TEST_CASE(deleting_files_by_forecast_time_deletes_all_their_content)
{
  // A file with messages for two forecast times: when the file is deleted because of one
  // of the times (deleteFileInfoListByForecastTimeList), no content may be left pointing to the
  // deleted file. (deleteFileInfoListByGenerationIdAndForecastTime deletes only the matching
  // content, see below.)
  World w;
  auto &cs = *w.cs;
  const time_t t1 = BASE_TIME + 20 * 3600;
  const time_t t2 = BASE_TIME + 26 * 3600;

  {
    {
      T::FileInfo f = makeFile(w.producer, w.gen1, "twotimes.grib");
      T::ContentInfoList contents;
      contents.addContentInfo(makeContent(153, "T-K", 1, 0, t1, 0));
      contents.addContentInfo(makeContent(153, "T-K", 1, 0, t2, 1));
      BOOST_TEST_REQUIRE(cs.addFileInfoWithContentList(SESSION, f, contents) == 0);
      BOOST_TEST(fileCount(cs) == 9U);
      BOOST_TEST(contentCount(cs) == 26U);

      const T::EventId before = lastEventId(cs);
      {
        std::vector<T::ForecastTime> times(1);
        times[0].mGenerationId = w.gen1;
        times[0].mGeometryId = 1008;
        times[0].mForecastType = 1;
        times[0].mForecastNumber = -1;
        times[0].mForecastTime = "20260101T200000";
        BOOST_TEST_REQUIRE(cs.deleteFileInfoListByForecastTimeList(SESSION, times) == 0);
      }

      T::FileInfo deleted;
      BOOST_TEST(cs.getFileInfoById(SESSION, f.mFileId, deleted) != 0);
      T::ContentInfoList left;
      BOOST_TEST(cs.getContentListByFileId(SESSION, f.mFileId, left) == 0);
      BOOST_TEST(left.getLength() == 0U);
      BOOST_TEST(fileCount(cs) == 8U);
      BOOST_TEST(contentCount(cs) == 24U);

      const std::vector<uint> expected = {static_cast<uint>(CS::EventType::FILE_DELETED)};
      const auto types = eventTypes(cs, before + 1);
      BOOST_TEST(types == expected, boost::test_tools::per_element());
    }
  }
}

BOOST_AUTO_TEST_CASE(deleting_by_generation_and_forecast_time_deletes_matching_content)
{
  World w;
  checkDeleteByGenerationAndForecastTime(*w.cs, w.producer, w.gen1);
}

BOOST_AUTO_TEST_CASE(content_directory_round_trip)
{
  // A content server saving its content to a directory, and another one loading it (the
  // "file" content source of the grid engine). The loaded server must have the same records.
  char tmpl[] = "/tmp/gridcontent-XXXXXX";
  const std::string dir = mkdtemp(tmpl);

  std::string before;
  {
    CS::MemoryImplementation saver;
    saver.init(false, true, false, true, dir, 0);
    T::ProducerInfo p = makeProducer("P");
    BOOST_TEST_REQUIRE(saver.addProducerInfo(SESSION, p) == 0);
    T::GenerationInfo g1 = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(saver.addGenerationInfo(SESSION, g1) == 0);
    T::GenerationInfo g2 = makeGeneration(p.mProducerId, "P:2", BASE_TIME + 3600);
    BOOST_TEST_REQUIRE(saver.addGenerationInfo(SESSION, g2) == 0);
    addFiles(saver, p.mProducerId, g1.mGenerationId, "g1", 3, PARAMS);
    addFiles(saver, p.mProducerId, g2.mGenerationId, "g2", 2, PARAMS);
    BOOST_TEST(generationCount(saver) == 2U);
    before = fmt::format("{} {} {} {}", producerCount(saver), generationCount(saver), fileCount(saver), contentCount(saver));
    for (auto gen : {g1.mGenerationId, g2.mGenerationId})
      for (const auto &k : contentKeys(saver, gen))
        before += " " + k;
  }

  CS::MemoryImplementation loader;
  loader.init(true, false, false, false, dir, 0);
  std::string after = fmt::format("{} {} {} {}", producerCount(loader), generationCount(loader), fileCount(loader), contentCount(loader));
  T::GenerationInfoList generations;
  loader.getGenerationInfoList(SESSION, generations);
  std::vector<T::GenerationId> ids;
  for (uint i = 0; i < generations.getLength(); i++)
    ids.push_back(generations.getGenerationInfoByIndex(i)->mGenerationId);
  std::sort(ids.begin(), ids.end());
  for (auto gen : ids)
    for (const auto &k : contentKeys(loader, gen))
      after += " " + k;

  BOOST_TEST(after == before);
  std::filesystem::remove_all(dir);
}

BOOST_AUTO_TEST_CASE(many_records_stay_consistent)
{
  // A larger randomized sequence of additions and deletions compared against a simple model
  auto cs = newServer();
  T::ProducerInfo p = makeProducer("P");
  cs->addProducerInfo(SESSION, p);

  std::map<T::GenerationId, std::vector<T::FileId>> model;
  unsigned seed = 12345;
  auto rnd = [&seed]() { return seed = seed * 1103515245 + 12345, (seed >> 16) & 0x7fff; };

  for (int step = 0; step < 300; step++)
  {
    const unsigned op = rnd() % 10;
    if (op < 3 || model.empty())
    {
      T::GenerationInfo g = makeGeneration(p.mProducerId, fmt::format("P:{}", step), BASE_TIME + step);
      BOOST_TEST_REQUIRE(cs->addGenerationInfo(SESSION, g) == 0);
      model[g.mGenerationId];
    }
    else if (op < 8)
    {
      auto it = std::next(model.begin(), rnd() % model.size());
      auto files = addFiles(*cs, p.mProducerId, it->first, fmt::format("f{}", step), 1 + rnd() % 3, PARAMS);
      it->second.insert(it->second.end(), files.begin(), files.end());
    }
    else if (op < 9)
    {
      auto it = std::next(model.begin(), rnd() % model.size());
      if (!it->second.empty())
      {
        const auto k = rnd() % it->second.size();
        BOOST_TEST_REQUIRE(cs->deleteFileInfoById(SESSION, it->second[k]) == 0);
        it->second.erase(it->second.begin() + k);
      }
    }
    else
    {
      auto it = std::next(model.begin(), rnd() % model.size());
      BOOST_TEST_REQUIRE(cs->deleteGenerationInfoById(SESSION, it->first) == 0);
      model.erase(it);
    }
  }

  std::size_t files = 0;
  for (const auto &g : model)
  {
    files += g.second.size();
    BOOST_TEST(contentKeys(*cs, g.first).size() == 3 * g.second.size());
    uint count = 0;
    cs->getFileInfoCountByGenerationId(SESSION, g.first, count);
    BOOST_TEST(count == g.second.size());
  }
  BOOST_TEST(generationCount(*cs) == model.size());
  BOOST_TEST(fileCount(*cs) == files);
  BOOST_TEST(contentCount(*cs) == 3 * files);
}

BOOST_AUTO_TEST_CASE(producer_can_be_renamed)
{
  // setProducerInfo with a new name that no producer has; a name of another producer is refused
  auto cs = newServer();
  T::ProducerInfo a = makeProducer("A");
  BOOST_TEST_REQUIRE(cs->addProducerInfo(SESSION, a) == 0);
  T::ProducerInfo c = makeProducer("C");
  BOOST_TEST_REQUIRE(cs->addProducerInfo(SESSION, c) == 0);

  a.mName = "B";
  BOOST_TEST_REQUIRE(cs->setProducerInfo(SESSION, a) == 0);
  T::ProducerInfo info;
  BOOST_TEST_REQUIRE(cs->getProducerInfoByName(SESSION, "B", info) == 0);
  BOOST_TEST(info.mProducerId == a.mProducerId);
  BOOST_TEST(cs->getProducerInfoByName(SESSION, "A", info) != 0);

  a.mName = "C";
  BOOST_TEST(cs->setProducerInfo(SESSION, a) == CS::Result::PRODUCER_NAME_ALREADY_REGISTERED);
  a.mName = "B";
  a.mTitle = "new title";
  BOOST_TEST(cs->setProducerInfo(SESSION, a) == 0);
}

BOOST_AUTO_TEST_CASE(automatic_producer_id_skips_explicit_ids)
{
  // A producer added with an explicit id must not be given again as an automatic id
  auto cs = newServer();
  T::ProducerInfo a = makeProducer("A");
  a.mProducerId = 1;
  BOOST_TEST_REQUIRE(cs->addProducerInfo(SESSION, a) == 0);
  T::ProducerInfo c = makeProducer("C");
  c.mProducerId = 3;
  BOOST_TEST_REQUIRE(cs->addProducerInfo(SESSION, c) == 0);

  T::ProducerInfo b = makeProducer("B");
  BOOST_TEST_REQUIRE(cs->addProducerInfo(SESSION, b) == 0);
  BOOST_TEST(b.mProducerId != a.mProducerId);
  BOOST_TEST(b.mProducerId != c.mProducerId);
  BOOST_TEST(producerCount(*cs) == 3U);

  T::ProducerInfo info;
  BOOST_TEST_REQUIRE(cs->getProducerInfoByName(SESSION, "B", info) == 0);
  BOOST_TEST(info.mProducerId == b.mProducerId);
  BOOST_TEST_REQUIRE(cs->getProducerInfoById(SESSION, a.mProducerId, info) == 0);
  BOOST_TEST(info.mName == "A");
}

BOOST_AUTO_TEST_CASE(producers_by_parameter)
{
  // The producers that have content for a parameter, on any level type
  auto cs = newServer();
  T::ProducerInfo p = makeProducer("P");
  BOOST_TEST_REQUIRE(cs->addProducerInfo(SESSION, p) == 0);
  T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
  BOOST_TEST_REQUIRE(cs->addGenerationInfo(SESSION, g) == 0);
  addFiles(*cs, p.mProducerId, g.mGenerationId, "p", 2, PARAMS);

  T::ProducerInfo q = makeProducer("Q");
  BOOST_TEST_REQUIRE(cs->addProducerInfo(SESSION, q) == 0);
  T::GenerationInfo g2 = makeGeneration(q.mProducerId, "Q:1", BASE_TIME);
  BOOST_TEST_REQUIRE(cs->addGenerationInfo(SESSION, g2) == 0);
  addFiles(*cs, q.mProducerId, g2.mGenerationId, "q", 2, {{139, "P-PA"}});

  withFmiErrors(
      [&]
      {
        T::ProducerInfoList list;
        BOOST_TEST_REQUIRE(
            cs->getProducerInfoListByParameter(SESSION, T::ParamKeyTypeValue::FMI_ID, "153", list) == 0);
        BOOST_TEST_REQUIRE(list.getLength() == 1U);
        BOOST_TEST(list.getProducerInfoByIndex(0)->mName == "P");

        BOOST_TEST_REQUIRE(
            cs->getProducerInfoListByParameter(SESSION, T::ParamKeyTypeValue::FMI_ID, "139", list) == 0);
        BOOST_TEST(list.getLength() == 2U);

        BOOST_TEST_REQUIRE(
            cs->getProducerInfoListByParameter(SESSION, T::ParamKeyTypeValue::FMI_ID, "999", list) == 0);
        BOOST_TEST(list.getLength() == 0U);
      });
}

BOOST_AUTO_TEST_CASE(content_directory_has_the_changed_records)
{
  // A change that keeps the number of the records (a new generation status, a renamed producer,
  // a file registered again with other content) must reach the saved files too
  char tmpl[] = "/tmp/gridcontent-XXXXXX";
  const std::string dir = mkdtemp(tmpl);

  T::GenerationId generationId = 0;
  T::ProducerId producerId = 0;
  T::FileId fileId = 0;
  {
    CS::MemoryImplementation saver;
    saver.init(false, true, false, true, dir, 0);
    T::ProducerInfo p = makeProducer("P");
    BOOST_TEST_REQUIRE(saver.addProducerInfo(SESSION, p) == 0);
    T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME, T::GenerationInfo::Status::Running);
    BOOST_TEST_REQUIRE(saver.addGenerationInfo(SESSION, g) == 0);
    auto files = addFiles(saver, p.mProducerId, g.mGenerationId, "g1", 2, PARAMS);
    generationId = g.mGenerationId;
    producerId = p.mProducerId;
    fileId = files[1];

    BOOST_TEST_REQUIRE(saver.setGenerationInfoStatusById(SESSION, generationId, T::GenerationInfo::Status::Ready) == 0);
    p.mTitle = "new title";
    BOOST_TEST_REQUIRE(saver.setProducerInfo(SESSION, p) == 0);

    // The last file again, with three other content records
    T::FileInfo f = makeFile(p.mProducerId, g.mGenerationId, "g1_001.grib");
    T::ContentInfoList contents;
    for (T::MessageIndex i = 0; i < 3; i++)
      contents.addContentInfo(makeContent(154, "TD-K", 1, 0, BASE_TIME + 7200, i));
    BOOST_TEST_REQUIRE(saver.addFileInfoWithContentList(SESSION, f, contents) == 0);
    BOOST_TEST_REQUIRE(f.mFileId == fileId);
    BOOST_TEST(contentCount(saver) == 6U);
  }

  CS::MemoryImplementation loader;
  loader.init(true, false, false, false, dir, 0);
  T::GenerationInfo g;
  BOOST_TEST_REQUIRE(loader.getGenerationInfoById(SESSION, generationId, g) == 0);
  BOOST_TEST(static_cast<int>(g.mStatus) == static_cast<int>(T::GenerationInfo::Status::Ready));
  T::ProducerInfo p;
  BOOST_TEST_REQUIRE(loader.getProducerInfoById(SESSION, producerId, p) == 0);
  BOOST_TEST(p.mTitle == "new title");
  T::ContentInfoList contents;
  BOOST_TEST_REQUIRE(loader.getContentListByFileId(SESSION, fileId, contents) == 0);
  BOOST_TEST_REQUIRE(contents.getLength() == 3U);
  BOOST_TEST(contents.getContentInfoByIndex(0)->mFmiParameterId == 154);
  std::filesystem::remove_all(dir);
}

namespace
{
// A content server following the files of a content directory (the "file" content source), with
// the synchronization run by the test instead of the background thread
class SyncedServer : public CS::MemoryImplementation
{
 public:
  explicit SyncedServer(const std::string &dir)
  {
    init(true, false, false, true, dir, 0);
    mContentSyncEnabled = true;
  }

  using CS::MemoryImplementation::syncContentList;
  using CS::MemoryImplementation::syncFileList;
  using CS::MemoryImplementation::syncGeometryList;
};
}  // namespace

BOOST_AUTO_TEST_CASE(synchronization_keeps_the_content_that_is_still_in_the_file)
{
  char tmpl[] = "/tmp/gridcontent-XXXXXX";
  const std::string dir = mkdtemp(tmpl);
  {
    CS::MemoryImplementation saver;
    saver.init(false, true, false, true, dir, 0);
    T::ProducerInfo p = makeProducer("P");
    BOOST_TEST_REQUIRE(saver.addProducerInfo(SESSION, p) == 0);
    T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(saver.addGenerationInfo(SESSION, g) == 0);
    auto files = addFiles(saver, p.mProducerId, g.mGenerationId, "a", 2, PARAMS);

    SyncedServer cs(dir);
    BOOST_TEST_REQUIRE(contentCount(cs) == 6U);

    // One file more: its content is added and nothing is deleted
    addFiles(saver, p.mProducerId, g.mGenerationId, "b", 1, PARAMS);
    BOOST_TEST_REQUIRE(cs.syncFileList());
    T::EventId before = lastEventId(cs);
    BOOST_TEST_REQUIRE(cs.syncContentList());
    BOOST_TEST(contentCount(cs) == 9U);
    BOOST_TEST(contentKeys(cs, g.mGenerationId) == contentKeys(saver, g.mGenerationId), boost::test_tools::per_element());
    const std::vector<uint> added(3, uint(CS::EventType::CONTENT_ADDED));
    BOOST_TEST(eventTypes(cs, before + 1) == added, boost::test_tools::per_element());

    // A deleted file: only its content is deleted
    BOOST_TEST_REQUIRE(saver.deleteFileInfoById(SESSION, files[0]) == 0);
    BOOST_TEST_REQUIRE(cs.syncContentList());
    BOOST_TEST(contentCount(cs) == 6U);
    BOOST_TEST(contentKeys(cs, g.mGenerationId) == contentKeys(saver, g.mGenerationId), boost::test_tools::per_element());
  }
  std::filesystem::remove_all(dir);
}

BOOST_AUTO_TEST_CASE(synchronization_in_parts_adds_the_content_to_the_searches)
{
  // When the content file has more new records than the event list can take, the synchronization
  // stops and continues later. The records added before the stop must be found by parameter too.
  char tmpl[] = "/tmp/gridcontent-XXXXXX";
  const std::string dir = mkdtemp(tmpl);
  {
    CS::MemoryImplementation saver;
    saver.init(false, true, false, true, dir, 0);
    T::ProducerInfo p = makeProducer("P");
    BOOST_TEST_REQUIRE(saver.addProducerInfo(SESSION, p) == 0);
    T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(saver.addGenerationInfo(SESSION, g) == 0);
    addFiles(saver, p.mProducerId, g.mGenerationId, "a", 1, PARAMS);

    SyncedServer cs(dir);
    cs.setEventListMaxLength(1000);
    BOOST_TEST_REQUIRE(contentCount(cs) == 3U);

    // 20 files with 3 parameters each: 60 new records
    addFiles(saver, p.mProducerId, g.mGenerationId, "b", 20, PARAMS);

    BOOST_TEST_REQUIRE(cs.syncFileList());
    cs.setEventListMaxLength(40);  // at most 30 events at a time
    int rounds = 1;
    while (!cs.syncContentList() && rounds < 10)
      rounds++;
    BOOST_TEST(rounds == 2);
    BOOST_TEST(contentCount(cs) == 63U);

    T::ContentInfoList list;
    BOOST_TEST(cs.getContentListByParameterAndGenerationId(SESSION,
                                                           g.mGenerationId,
                                                           T::ParamKeyTypeValue::FMI_ID,
                                                           "153",
                                                           1,
                                                           0,
                                                           0,
                                                           -1,
                                                           -1,
                                                           -1,
                                                           BASE_TIME,
                                                           BASE_TIME + 100 * 3600,
                                                           0,
                                                           list) == 0);
    BOOST_TEST(list.getLength() == 21U);
  }
  std::filesystem::remove_all(dir);
}

BOOST_AUTO_TEST_CASE(synchronized_geometry_event_has_the_level_id)
{
  // The content caches read an added geometry with the three ids of the event
  char tmpl[] = "/tmp/gridcontent-XXXXXX";
  const std::string dir = mkdtemp(tmpl);
  {
    CS::MemoryImplementation saver;
    saver.init(false, true, false, true, dir, 0);
    T::ProducerInfo p = makeProducer("P");
    BOOST_TEST_REQUIRE(saver.addProducerInfo(SESSION, p) == 0);
    T::GenerationInfo g = makeGeneration(p.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(saver.addGenerationInfo(SESSION, g) == 0);

    SyncedServer cs(dir);
    BOOST_TEST_REQUIRE(generationCount(cs) == 1U);

    T::GeometryInfo geom;
    geom.mProducerId = p.mProducerId;
    geom.mGenerationId = g.mGenerationId;
    geom.mGeometryId = 1008;
    geom.mLevelId = 2;
    geom.mSourceId = 100;
    BOOST_TEST_REQUIRE(saver.addGeometryInfo(SESSION, geom) == 0);

    BOOST_TEST_REQUIRE(cs.syncGeometryList());
    T::EventInfo e;
    BOOST_TEST_REQUIRE(cs.getLastEventInfo(SESSION, 0, e) == 0);
    BOOST_TEST_REQUIRE(e.mType == uint(CS::EventType::GEOMETRY_ADDED));
    BOOST_TEST(e.mId1 == g.mGenerationId);
    BOOST_TEST(e.mId2 == 1008U);
    BOOST_TEST(e.mId3 == 2U);
    T::GeometryInfo found;
    BOOST_TEST(cs.getGeometryInfoById(SESSION, e.mId1, e.mId2, e.mId3, found) == 0);
  }
  std::filesystem::remove_all(dir);
}

BOOST_AUTO_TEST_CASE(deleting_unknown_ids_by_list_sends_no_events)
{
  World w;
  const T::EventId start = lastEventId(*w.cs);

  std::set<T::GenerationId> generations = {w.gen1, 999999};
  BOOST_TEST_REQUIRE(w.cs->deleteGenerationInfoListByIdList(SESSION, generations) == 0);
  std::set<T::FileId> files = {w.files2[0], 888888};
  BOOST_TEST_REQUIRE(w.cs->deleteFileInfoListByFileIdList(SESSION, files) == 0);

  const std::vector<uint> expected = {CS::EventType::GENERATION_DELETED,
                                      CS::EventType::FILE_DELETED};
  const auto types = eventTypes(*w.cs, start + 1);
  BOOST_TEST(types == expected, boost::test_tools::per_element());
  BOOST_TEST(generationCount(*w.cs) == 1U);
  BOOST_TEST(fileCount(*w.cs) == 3U);
}
