// Tests for the PostgreSQL content server (ContentServer::PostgresqlImplementation) against a
// private PostgreSQL cluster created in a temporary directory for each test case (see
// ExternalServers.h). The tests are skipped with a warning if PostgreSQL is not installed.

#define BOOST_TEST_MODULE PostgresqlContentServerTest
#include <boost/test/included/unit_test.hpp>
#include <grid-files/grid/Typedefs.h>
#include <fmt/format.h>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "TestCommon.h"
#include "ContentFixtures.h"
#include "ExternalServers.h"
#include "contentServer/definition/ServiceResults.h"
#include "contentServer/postgresql/PostgresqlImplementation.h"
#include "../src/contentServer/definition/ContentInfoList.h"
#include "../src/contentServer/definition/ForecastTime.h"
#include "../src/contentServer/definition/EventInfoList.h"
#include "contentServer/definition/EventInfo.h"
#include "../src/contentServer/definition/FileAndContent.h"
#include "../src/contentServer/definition/FileInfo.h"
#include "../src/contentServer/definition/FileInfoList.h"
#include "../src/contentServer/definition/GenerationInfo.h"
#include "../src/contentServer/definition/GeometryInfo.h"
#include "../src/contentServer/definition/GeometryInfoList.h"
#include "../src/contentServer/definition/ProducerInfo.h"
#include "../src/contentServer/definition/ProducerInfoList.h"
#include "../src/contentServer/definition/GenerationInfoList.h"

using namespace SmartMet;
using namespace GridTest;
namespace CS = ContentServer;

namespace
{
boost::unit_test::precondition postgresAvailable()
{
  return boost::unit_test::precondition(
      [](boost::unit_test::test_unit_id) -> boost::test_tools::assertion_result
      {
        if (!postgresBinDir().empty())
          return true;
        std::cerr << "WARNING: PostgreSQL is not installed, the PostgreSQL tests are skipped\n";
        boost::test_tools::assertion_result ret(false);
        ret.message() << "PostgreSQL is not installed";
        return ret;
      });
}

// A private PostgreSQL cluster and a content server using it, with one producer and generation
struct World
{
  PostgresServer pg;
  CS::PostgresqlImplementation cs;
  T::ProducerInfo producer;
  T::GenerationInfo generation;

  // The tables are made by the content server, or by the given SQL file
  explicit World(const std::string &sqlFile = "")
  {
    BOOST_TEST_REQUIRE(pg.running(), pg.error());
    if (!sqlFile.empty())
    {
      const std::string error = pg.runSqlFile(sqlFile);
      BOOST_TEST_REQUIRE(error.empty(), error);
    }
    cs.init(pg.connectionString().c_str(), "", sqlFile.empty());

    producer = makeProducer("P");
    BOOST_TEST_REQUIRE(cs.addProducerInfo(SESSION, producer) == 0);
    generation = makeGeneration(producer.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(cs.addGenerationInfo(SESSION, generation) == 0);
  }

  ~World() { cs.shutdown(); }
};

// The texts of an exception and of all its nested exceptions
std::string exceptionText(const Fmi::Exception &e)
{
  std::string text;
  for (const Fmi::Exception *p = &e; p != nullptr; p = p->getPrevException())
    text += std::string(p->what()) + "\n";
  return text;
}
}  // namespace

BOOST_AUTO_TEST_SUITE(postgresql, *postgresAvailable())

BOOST_AUTO_TEST_CASE(add_a_producer_and_a_generation)
{
  World w;
  T::ProducerInfo p;
  BOOST_TEST_REQUIRE(w.cs.getProducerInfoByName(SESSION, "P", p) == 0);
  BOOST_TEST(p.mProducerId == w.producer.mProducerId);
  T::GenerationInfo g;
  BOOST_TEST_REQUIRE(w.cs.getGenerationInfoByName(SESSION, "P:1", g) == 0);
  BOOST_TEST(g.mGenerationId == w.generation.mGenerationId);
}

BOOST_AUTO_TEST_CASE(error_text_of_a_failed_insert)
{
  // The exception of a refused statement tells why it was refused
  World w;
  T::ProducerInfo p = makeProducer(std::string(60, 'x'));  // the name column is VARCHAR(40)
  std::string text;
  try
  {
    w.cs.addProducerInfo(SESSION, p);
  }
  catch (const Fmi::Exception &e)
  {
    text = exceptionText(e);
  }
  BOOST_TEST(text.find("value too long") != std::string::npos, text);

  // The content server still works
  T::ProducerInfo found;
  BOOST_TEST(w.cs.getProducerInfoByName(SESSION, "P", found) == 0);
}

BOOST_AUTO_TEST_CASE(geometry_list_by_producer_and_source)
{
  World w;
  T::GeometryInfo geom;
  geom.mProducerId = w.producer.mProducerId;
  geom.mGenerationId = w.generation.mGenerationId;
  geom.mGeometryId = 1008;
  geom.mLevelId = 1;
  geom.mSourceId = 100;
  BOOST_TEST_REQUIRE(w.cs.addGeometryInfo(SESSION, geom) == 0);

  T::GeometryInfoList list;
  BOOST_TEST(w.cs.getGeometryInfoListByProducerId(SESSION, w.producer.mProducerId, list) == 0);
  BOOST_TEST(list.getLength() == 1U);

  T::GeometryInfoList list2;
  BOOST_TEST(w.cs.getGeometryInfoListBySourceId(SESSION, 100, list2) == 0);
  BOOST_TEST(list2.getLength() == 1U);
}

BOOST_AUTO_TEST_CASE(add_and_read_a_file)
{
  World w;
  T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "a.grib");
  f.mSize = 123;
  f.mStorageId = 7;
  BOOST_TEST_REQUIRE(w.cs.addFileInfo(SESSION, f) == 0);

  T::FileInfo info;
  BOOST_TEST_REQUIRE(w.cs.getFileInfoById(SESSION, f.mFileId, info) == 0);
  BOOST_TEST(info.mName == "a.grib");
}

BOOST_AUTO_TEST_CASE(file_size_status_and_storage_are_read_back)
{
  World w;
  T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "a.grib");
  f.mSize = 123;
  f.mStorageId = 7;
  f.mStatus = 1;
  BOOST_TEST_REQUIRE(w.cs.addFileInfo(SESSION, f) == 0);

  T::FileInfo info;
  BOOST_TEST_REQUIRE(w.cs.getFileInfoById(SESSION, f.mFileId, info) == 0);
  BOOST_TEST(info.mSize == 123U);
  BOOST_TEST(info.mStorageId == 7U);
  BOOST_TEST(info.mStatus == 1);

  BOOST_TEST_REQUIRE(w.cs.getFileInfoByName(SESSION, "a.grib", info) == 0);
  BOOST_TEST(info.mSize == 123U);

  T::FileInfoList list;
  BOOST_TEST_REQUIRE(w.cs.getFileInfoListByGenerationId(SESSION, w.generation.mGenerationId, 0, 100, list) == 0);
  BOOST_TEST_REQUIRE(list.getLength() == 1U);
  BOOST_TEST(list.getFileInfoByIndex(0)->mSize == 123U);
  BOOST_TEST(list.getFileInfoByIndex(0)->mStorageId == 7U);
}

BOOST_AUTO_TEST_CASE(failed_content_insert_adds_nothing)
{
  // The file and its content are inserted in one transaction: if the content cannot be
  // inserted, the error is returned and neither the file nor an event is left behind
  World w;
  T::EventInfo before;
  w.cs.getLastEventInfo(SESSION, 0, before);
  ExpectedErrors expected("two content inserts are refused: value too long");

  T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "bad.grib");
  T::ContentInfoList contents;
  auto *c = makeContent(4, std::string(60, 'x'), 1, 0, BASE_TIME, 0);  // VARCHAR(50)
  c->mProducerId = w.producer.mProducerId;
  c->mGenerationId = w.generation.mGenerationId;
  contents.addContentInfo(c);
  BOOST_TEST(w.cs.addFileInfoWithContentList(SESSION, f, contents) != 0);

  T::FileInfo info;
  BOOST_TEST(w.cs.getFileInfoByName(SESSION, "bad.grib", info) != 0);
  T::EventInfo after;
  w.cs.getLastEventInfo(SESSION, 0, after);
  BOOST_TEST(after.mEventId == before.mEventId);

  // The same for a batch of files
  std::vector<T::FileAndContent> batch(2);
  for (int i = 0; i < 2; i++)
  {
    batch[i].mFileInfo = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "batch" + std::to_string(i));
    auto *bc = makeContent(4, i == 0 ? "T-K" : std::string(60, 'x'), 1, 0, BASE_TIME, 0);
    bc->mProducerId = w.producer.mProducerId;
    bc->mGenerationId = w.generation.mGenerationId;
    batch[i].mContentInfoList.addContentInfo(bc);
  }
  BOOST_TEST(w.cs.addFileInfoListWithContent(SESSION, 0, batch) != 0);
  BOOST_TEST(w.cs.getFileInfoByName(SESSION, "batch0", info) != 0);
  w.cs.getLastEventInfo(SESSION, 0, after);
  BOOST_TEST(after.mEventId == before.mEventId);

  // The content server still works
  T::FileInfo good = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "good.grib");
  BOOST_TEST(w.cs.addFileInfo(SESSION, good) == 0);
}

BOOST_AUTO_TEST_CASE(add_and_read_content)
{
  World w;
  T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "a.grib");
  T::ContentInfoList contents;
  for (int i = 0; i < 2; i++)
  {
    auto *c = makeContent(4, "T-K", 1, 0, BASE_TIME + 3600 * i, i);
    c->mProducerId = w.producer.mProducerId;
    c->mGenerationId = w.generation.mGenerationId;
    contents.addContentInfo(c);
  }
  BOOST_TEST_REQUIRE(w.cs.addFileInfoWithContentList(SESSION, f, contents) == 0);

  T::ContentInfoList list;
  BOOST_TEST_REQUIRE(w.cs.getContentListByFileId(SESSION, f.mFileId, list) == 0);
  BOOST_TEST(list.getLength() == 2U);
}

BOOST_AUTO_TEST_CASE(content_list_by_parameter)
{
  World w;
  T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "a.grib");
  T::ContentInfoList contents;
  for (int i = 0; i < 3; i++)
  {
    auto *c = makeContent(153, "T-K", 1, 0, BASE_TIME + 3600 * i, i);
    c->mProducerId = w.producer.mProducerId;
    c->mGenerationId = w.generation.mGenerationId;
    if (i == 2)
    {
      c->mForecastType = 3;
      c->mForecastNumber = 5;
    }
    contents.addContentInfo(c);
  }
  BOOST_TEST_REQUIRE(w.cs.addFileInfoWithContentList(SESSION, f, contents) == 0);

  const auto type = T::ParamKeyTypeValue::FMI_ID;
  const std::string start = "20250101T000000";
  const std::string end = "20270101T000000";
  T::ContentInfoList l1, l2, l3, l4, l5, l6;
  BOOST_TEST(w.cs.getContentListByParameter(SESSION, type, "153", 1, 0, 0, -1, -1, 1008, start,
                                            end, 0, l1) == 0);
  BOOST_TEST(l1.getLength() == 3U);
  BOOST_TEST(w.cs.getContentListByParameterAndGenerationId(SESSION, w.generation.mGenerationId,
                                                           type, "153", 1, 0, 0, -1, -1, 1008,
                                                           start, end, 0, l2) == 0);
  BOOST_TEST(l2.getLength() == 3U);
  BOOST_TEST(w.cs.getContentListByParameterAndProducerId(SESSION, w.producer.mProducerId, type,
                                                         "153", 1, 0, 0, -1, -1, 1008, start, end,
                                                         0, l3) == 0);
  BOOST_TEST(l3.getLength() == 3U);

  // Level range and forecast number
  BOOST_TEST(w.cs.getContentListByParameter(SESSION, type, "153", 1, 10, 20, -1, -1, 1008, start,
                                            end, 0, l4) == 0);
  BOOST_TEST(l4.getLength() == 0U);
  BOOST_TEST(w.cs.getContentListByParameter(SESSION, type, "153", 1, 0, 0, 3, 5, 1008, start,
                                            end, 0, l5) == 0);
  BOOST_TEST(l5.getLength() == 1U);
  BOOST_TEST(w.cs.getContentListByParameterAndProducerName(SESSION, "P", type, "153", 1, 0, 0, 3,
                                                           5, 1008, start, end, 0, l6) == 0);
  BOOST_TEST(l6.getLength() == 1U);
}

// The level type restricts the search, and a negative level type accepts any level, as in the
// memory implementation
BOOST_AUTO_TEST_CASE(content_list_by_parameter_and_level_type)
{
  World w;
  T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "a.grib");
  T::ContentInfoList contents;
  for (int i = 0; i < 3; i++)
  {
    auto *c = makeContent(153, "T-K", 1, 0, BASE_TIME + 3600 * i, i);
    c->mProducerId = w.producer.mProducerId;
    c->mGenerationId = w.generation.mGenerationId;
    contents.addContentInfo(c);
  }
  BOOST_TEST_REQUIRE(w.cs.addFileInfoWithContentList(SESSION, f, contents) == 0);

  const auto type = T::ParamKeyTypeValue::FMI_ID;
  const std::string start = "20250101T000000";
  const std::string end = "20270101T000000";
  T::ContentInfoList l1, l2, l3, l4, l5, l6;

  // Another level type
  BOOST_TEST(w.cs.getContentListByParameter(SESSION, type, "153", 2, 0, 0, -1, -1, 1008, start,
                                            end, 0, l1) == 0);
  BOOST_TEST(l1.getLength() == 0U);
  BOOST_TEST(w.cs.getContentListByParameterAndGenerationId(SESSION, w.generation.mGenerationId,
                                                           type, "153", 2, 0, 0, -1, -1, 1008,
                                                           start, end, 0, l2) == 0);
  BOOST_TEST(l2.getLength() == 0U);
  BOOST_TEST(w.cs.getContentListByParameterAndProducerId(SESSION, w.producer.mProducerId, type,
                                                         "153", 2, 0, 0, -1, -1, 1008, start, end,
                                                         0, l3) == 0);
  BOOST_TEST(l3.getLength() == 0U);

  // Any level type: the level range is not used
  BOOST_TEST(w.cs.getContentListByParameter(SESSION, type, "153", -1, 10, 20, -1, -1, 1008, start,
                                            end, 0, l4) == 0);
  BOOST_TEST(l4.getLength() == 3U);
  BOOST_TEST(w.cs.getContentListByParameterAndGenerationId(SESSION, w.generation.mGenerationId,
                                                           type, "153", -1, 10, 20, -1, -1, 1008,
                                                           start, end, 0, l5) == 0);
  BOOST_TEST(l5.getLength() == 3U);
  BOOST_TEST(w.cs.getContentListByParameterAndProducerId(SESSION, w.producer.mProducerId, type,
                                                         "153", -1, 10, 20, -1, -1, 1008, start,
                                                         end, 0, l6) == 0);
  BOOST_TEST(l6.getLength() == 3U);
}

BOOST_AUTO_TEST_CASE(storage_ids_of_producers_generations_and_content_are_read_back)
{
  PostgresServer pg;
  BOOST_TEST_REQUIRE(pg.running(), pg.error());
  CS::PostgresqlImplementation cs;
  cs.init(pg.connectionString().c_str(), "", true);

  T::ProducerInfo producer = makeProducer("P");
  producer.mStorageId = 7;
  BOOST_TEST_REQUIRE(cs.addProducerInfo(SESSION, producer) == 0);
  T::GenerationInfo generation = makeGeneration(producer.mProducerId, "P:1", BASE_TIME);
  generation.mStorageId = 8;
  BOOST_TEST_REQUIRE(cs.addGenerationInfo(SESSION, generation) == 0);

  T::FileInfo f = makeFile(producer.mProducerId, generation.mGenerationId, "a.grib");
  T::ContentInfoList contents;
  auto *c = makeContent(153, "T-K", 1, 0, BASE_TIME, 0);
  c->mProducerId = producer.mProducerId;
  c->mGenerationId = generation.mGenerationId;
  c->mStorageId = 9;
  contents.addContentInfo(c);
  BOOST_TEST_REQUIRE(cs.addFileInfoWithContentList(SESSION, f, contents) == 0);

  // Producers
  T::ProducerInfo p1, p2;
  T::ProducerInfoList pl1, pl2;
  BOOST_TEST_REQUIRE(cs.getProducerInfoById(SESSION, producer.mProducerId, p1) == 0);
  BOOST_TEST(p1.mStorageId == 7U);
  BOOST_TEST_REQUIRE(cs.getProducerInfoByName(SESSION, "P", p2) == 0);
  BOOST_TEST(p2.mStorageId == 7U);
  BOOST_TEST_REQUIRE(cs.getProducerInfoList(SESSION, pl1) == 0);
  BOOST_TEST_REQUIRE(pl1.getLength() == 1U);
  BOOST_TEST(pl1.getProducerInfoByIndex(0)->mStorageId == 7U);
  BOOST_TEST_REQUIRE(cs.getProducerInfoListBySourceId(SESSION, producer.mSourceId, pl2) == 0);
  BOOST_TEST_REQUIRE(pl2.getLength() == 1U);
  BOOST_TEST(pl2.getProducerInfoByIndex(0)->mStorageId == 7U);

  // Generations
  T::GenerationInfo g1, g2;
  T::GenerationInfoList gl1, gl2, gl3;
  BOOST_TEST_REQUIRE(cs.getGenerationInfoById(SESSION, generation.mGenerationId, g1) == 0);
  BOOST_TEST(g1.mStorageId == 8U);
  BOOST_TEST_REQUIRE(cs.getGenerationInfoByName(SESSION, "P:1", g2) == 0);
  BOOST_TEST(g2.mStorageId == 8U);
  BOOST_TEST_REQUIRE(cs.getGenerationInfoList(SESSION, gl1) == 0);
  BOOST_TEST_REQUIRE(gl1.getLength() == 1U);
  BOOST_TEST(gl1.getGenerationInfoByIndex(0)->mStorageId == 8U);
  BOOST_TEST_REQUIRE(cs.getGenerationInfoListByProducerId(SESSION, producer.mProducerId, gl2) == 0);
  BOOST_TEST_REQUIRE(gl2.getLength() == 1U);
  BOOST_TEST(gl2.getGenerationInfoByIndex(0)->mStorageId == 8U);
  BOOST_TEST_REQUIRE(cs.getGenerationInfoListBySourceId(SESSION, generation.mSourceId, gl3) == 0);
  BOOST_TEST_REQUIRE(gl3.getLength() == 1U);
  BOOST_TEST(gl3.getGenerationInfoByIndex(0)->mStorageId == 8U);

  // Content
  T::ContentInfo c1;
  BOOST_TEST_REQUIRE(cs.getContentInfo(SESSION, f.mFileId, 0, c1) == 0);
  BOOST_TEST(c1.mStorageId == 9U);

  const auto type = T::ParamKeyTypeValue::FMI_ID;
  const std::string start = "20250101T000000";
  const std::string end = "20270101T000000";
  T::ContentInfoList cl[9];
  BOOST_TEST(cs.getContentList(SESSION, 0, 0, 100, cl[0]) == 0);
  BOOST_TEST(cs.getContentListByFileId(SESSION, f.mFileId, cl[1]) == 0);
  BOOST_TEST(cs.getContentListByProducerId(SESSION, producer.mProducerId, 0, 0, 100, cl[2]) == 0);
  BOOST_TEST(cs.getContentListBySourceId(SESSION, c->mSourceId, 0, 0, 100, cl[3]) == 0);
  BOOST_TEST(cs.getContentListByGenerationId(SESSION, generation.mGenerationId, 0, 0, 100, 0,
                                             cl[4]) == 0);
  BOOST_TEST(cs.getContentListByParameter(SESSION, type, "153", 1, 0, 0, -1, -1, 1008, start, end,
                                          0, cl[5]) == 0);
  BOOST_TEST(cs.getContentListByParameterAndGenerationId(SESSION, generation.mGenerationId, type,
                                                         "153", 1, 0, 0, -1, -1, 1008, start, end,
                                                         0, cl[6]) == 0);
  BOOST_TEST(cs.getContentListByParameterAndProducerId(SESSION, producer.mProducerId, type, "153",
                                                       1, 0, 0, -1, -1, 1008, start, end, 0,
                                                       cl[7]) == 0);
  BOOST_TEST(cs.getContentListByGenerationIdAndTimeRange(SESSION, generation.mGenerationId, start,
                                                         end, cl[8]) == 0);
  for (int i = 0; i < 9; i++)
  {
    BOOST_TEST_CONTEXT("content list " << i)
    {
      BOOST_TEST_REQUIRE(cl[i].getLength() == 1U);
      BOOST_TEST(cl[i].getContentInfoByIndex(0)->mStorageId == 9U);
    }
  }
  cs.shutdown();
}

BOOST_AUTO_TEST_CASE(content_searches_with_epoch_times)
{
  // The time_t forms of the time based searches (used by the content cache when it forwards a
  // request) work as the string forms
  World w;
  T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "a.grib");
  T::ContentInfoList contents;
  for (int i = 0; i < 3; i++)
  {
    auto *c = makeContent(153, "T-K", 1, 0, BASE_TIME + 3600 * i, i);
    c->mProducerId = w.producer.mProducerId;
    c->mGenerationId = w.generation.mGenerationId;
    contents.addContentInfo(c);
  }
  BOOST_TEST_REQUIRE(w.cs.addFileInfoWithContentList(SESSION, f, contents) == 0);

  const auto type = T::ParamKeyTypeValue::FMI_ID;
  const time_t start = BASE_TIME;
  const time_t end = BASE_TIME + 3600;
  T::ContentInfoList l1, l2, l3, l4, l5, l6, l7, l8;
  BOOST_TEST(w.cs.getContentListByGenerationIdAndTimeRange(SESSION, w.generation.mGenerationId,
                                                           start, end, l1) == 0);
  BOOST_TEST(l1.getLength() == 2U);
  BOOST_TEST(w.cs.getContentListByGenerationNameAndTimeRange(SESSION, "P:1", start, end, l2) == 0);
  BOOST_TEST(l2.getLength() == 2U);
  BOOST_TEST(w.cs.getContentListByParameter(SESSION, type, "153", 1, 0, 0, -1, -1, 1008, start,
                                            end, 0, l3) == 0);
  BOOST_TEST(l3.getLength() == 2U);
  BOOST_TEST(w.cs.getContentListByParameterAndGenerationId(SESSION, w.generation.mGenerationId,
                                                           type, "153", 1, 0, 0, -1, -1, 1008,
                                                           start, end, 0, l4) == 0);
  BOOST_TEST(l4.getLength() == 2U);
  BOOST_TEST(w.cs.getContentListByParameterAndGenerationName(SESSION, "P:1", type, "153", 1, 0, 0,
                                                             -1, -1, 1008, start, end, 0, l5) == 0);
  BOOST_TEST(l5.getLength() == 2U);
  BOOST_TEST(w.cs.getContentListByParameterAndProducerId(SESSION, w.producer.mProducerId, type,
                                                         "153", 1, 0, 0, -1, -1, 1008, start, end,
                                                         0, l6) == 0);
  BOOST_TEST(l6.getLength() == 2U);
  BOOST_TEST(w.cs.getContentListByParameterAndProducerName(SESSION, "P", type, "153", 1, 0, 0, -1,
                                                           -1, 1008, start, end, 0, l7) == 0);
  BOOST_TEST(l7.getLength() == 2U);
  BOOST_TEST(w.cs.getContentListByParameterGenerationIdAndForecastTime(
                 SESSION, w.generation.mGenerationId, type, "153", 1, 0, -1, -1, 1008, end, l8) == 0);
  BOOST_TEST(l8.getLength() == 1U);
}

BOOST_AUTO_TEST_CASE(file_added_after_a_file_list)
{
  // A list of files gets explicit ids; a single file added after it must get a new id
  World w;
  std::vector<T::FileAndContent> batch;
  for (int i = 0; i < 3; i++)
  {
    T::FileAndContent fc;
    fc.mFileInfo = makeFile(w.producer.mProducerId, w.generation.mGenerationId,
                            "list" + std::to_string(i) + ".grib");
    batch.push_back(fc);
  }
  BOOST_TEST_REQUIRE(w.cs.addFileInfoListWithContent(SESSION, 0, batch) == 0);
  T::FileInfoList files;
  BOOST_TEST_REQUIRE(w.cs.getFileInfoList(SESSION, 0, 100, files) == 0);
  BOOST_TEST_REQUIRE(files.getLength() == 3U);

  T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "single.grib");
  int result = -1;
  BOOST_CHECK_NO_THROW(result = w.cs.addFileInfo(SESSION, f));
  BOOST_TEST(result == 0);
  T::FileInfo info;
  BOOST_TEST(w.cs.getFileInfoByName(SESSION, "single.grib", info) == 0);
}

BOOST_AUTO_TEST_CASE(file_list_insert_does_not_lower_the_file_id_sequence)
{
  // A faulty run with the highest ids is deleted, a list of files is added (ids MAX+1..), and
  // then the corrected run file by file: it must not get the ids of the deleted run, since
  // caches keyed by the file id would return the deleted run's data
  World w;
  T::FileInfo first = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "a.grib");
  BOOST_TEST_REQUIRE(w.cs.addFileInfo(SESSION, first) == 0);

  std::vector<T::FileId> deleted;
  for (int i = 0; i < 3; i++)
  {
    T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId,
                             "faulty" + std::to_string(i) + ".grib");
    BOOST_TEST_REQUIRE(w.cs.addFileInfo(SESSION, f) == 0);
    deleted.push_back(f.mFileId);
  }
  for (auto id : deleted)
    BOOST_TEST_REQUIRE(w.cs.deleteFileInfoById(SESSION, id) == 0);

  std::vector<T::FileAndContent> batch(1);
  batch[0].mFileInfo = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "list.grib");
  BOOST_TEST_REQUIRE(w.cs.addFileInfoListWithContent(SESSION, 0, batch) == 0);

  for (int i = 0; i < 3; i++)
  {
    T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId,
                             "corrected" + std::to_string(i) + ".grib");
    BOOST_TEST_REQUIRE(w.cs.addFileInfo(SESSION, f) == 0);
    for (auto id : deleted)
      BOOST_TEST(f.mFileId != id, "file id " << id << " of a deleted file was given again");
    BOOST_TEST(f.mFileId > deleted.back());
  }
}

BOOST_AUTO_TEST_CASE(file_list_insert_does_not_reuse_the_ids_of_deleted_files)
{
  // A faulty run with the highest ids is deleted and the corrected run is added as a list (as
  // radon2smartmet does): it must not get the ids of the deleted run, since caches keyed by the
  // file id would return the deleted run's data
  World w;
  T::FileInfo first = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "a.grib");
  BOOST_TEST_REQUIRE(w.cs.addFileInfo(SESSION, first) == 0);

  std::vector<T::FileId> deleted;
  for (int i = 0; i < 3; i++)
  {
    T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId,
                             "run" + std::to_string(i) + ".grib");
    BOOST_TEST_REQUIRE(w.cs.addFileInfo(SESSION, f) == 0);
    deleted.push_back(f.mFileId);
  }
  for (auto id : deleted)
    BOOST_TEST_REQUIRE(w.cs.deleteFileInfoById(SESSION, id) == 0);

  std::vector<T::FileAndContent> batch(3);
  for (int i = 0; i < 3; i++)
    batch[i].mFileInfo = makeFile(w.producer.mProducerId, w.generation.mGenerationId,
                                  "run" + std::to_string(i) + ".grib");
  BOOST_TEST_REQUIRE(w.cs.addFileInfoListWithContent(SESSION, 0, batch) == 0);

  std::set<T::FileId> ids;
  for (int i = 0; i < 3; i++)
  {
    T::FileInfo info;
    BOOST_TEST_REQUIRE(w.cs.getFileInfoByName(SESSION, "run" + std::to_string(i) + ".grib", info) == 0);
    for (auto id : deleted)
      BOOST_TEST(info.mFileId != id, "file id " << id << " of a deleted file was given again");
    BOOST_TEST(info.mFileId > deleted.back());
    ids.insert(info.mFileId);
  }
  BOOST_TEST(ids.size() == 3U);

  // The next single insert gets a new id too
  T::FileInfo next = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "next.grib");
  BOOST_TEST_REQUIRE(w.cs.addFileInfo(SESSION, next) == 0);
  BOOST_TEST(next.mFileId > *ids.rbegin());
}

BOOST_AUTO_TEST_CASE(tables_made_with_the_shipped_sql_file)
{
  // createTables.sql must give the same tables as the content server makes
  World w("../src/contentServer/postgresql/createTables.sql");

  T::GeometryInfo geom;
  geom.mProducerId = w.producer.mProducerId;
  geom.mGenerationId = w.generation.mGenerationId;
  geom.mGeometryId = 1008;
  geom.mLevelId = 1;
  geom.mSourceId = 100;
  BOOST_TEST_REQUIRE(w.cs.addGeometryInfo(SESSION, geom) == 0);
  T::GeometryInfo foundGeom;
  BOOST_TEST(w.cs.getGeometryInfoById(SESSION, w.generation.mGenerationId, 1008, 1, foundGeom) == 0);

  T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "a.grib");
  T::ContentInfoList contents;
  auto *c = makeContent(153, "T-K", 1, 0, BASE_TIME, 0);
  c->mProducerId = w.producer.mProducerId;
  c->mGenerationId = w.generation.mGenerationId;
  contents.addContentInfo(c);
  BOOST_TEST_REQUIRE(w.cs.addFileInfoWithContentList(SESSION, f, contents) == 0);
  T::ContentInfoList list;
  BOOST_TEST_REQUIRE(w.cs.getContentListByFileId(SESSION, f.mFileId, list) == 0);
  BOOST_TEST(list.getLength() == 1U);
}

BOOST_AUTO_TEST_CASE(content_gets_the_producer_and_generation_of_its_file)
{
  // As in the other back ends, the content records of a file get the ids of the file
  World w;
  T::FileInfo f = makeFile(w.producer.mProducerId, w.generation.mGenerationId, "a.grib");
  T::ContentInfoList contents;
  contents.addContentInfo(makeContent(153, "T-K", 1, 0, BASE_TIME, 0));
  BOOST_TEST_REQUIRE(w.cs.addFileInfoWithContentList(SESSION, f, contents) == 0);

  T::ContentInfoList list;
  BOOST_TEST_REQUIRE(w.cs.getContentListByFileId(SESSION, f.mFileId, list) == 0);
  BOOST_TEST_REQUIRE(list.getLength() == 1U);
  BOOST_TEST(list.getContentInfoByIndex(0)->mProducerId == w.producer.mProducerId);
  BOOST_TEST(list.getContentInfoByIndex(0)->mGenerationId == w.generation.mGenerationId);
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

BOOST_AUTO_TEST_CASE(deleting_by_an_empty_forecast_time_list)
{
  World w;
  std::vector<T::ForecastTime> times;
  int result = -1;
  BOOST_CHECK_NO_THROW(result = w.cs.deleteFileInfoListByForecastTimeList(SESSION, times));
  BOOST_TEST(result == 0);
}

BOOST_AUTO_TEST_CASE(deleting_by_generation_and_forecast_time_deletes_matching_content)
{
  World w;
  checkDeleteByGenerationAndForecastTime(w.cs, w.producer.mProducerId, w.generation.mGenerationId);
}

BOOST_AUTO_TEST_SUITE_END()
