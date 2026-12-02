// Tests for the HTTP interface of the content server: the client (HTTP::ClientImplementation)
// and the request dispatcher of the server (HTTP::ServerInterface).
//
// No network is used: the requests of the client are given straight to the dispatcher, which
// has an in-memory content server behind it, and the response lines are fed back to the client
// character by character as they would arrive from the transport.

#define BOOST_TEST_MODULE HttpInterfaceTest
#include <boost/test/included/unit_test.hpp>
#include <grid-files/grid/Typedefs.h>
#include <set>
#include <string>
#include <vector>
#include "TestCommon.h"
#include "ContentFixtures.h"
#include "contentServer/definition/GeometryInfo.h"
#include "contentServer/definition/GeometryInfoList.h"
#include "contentServer/definition/ProducerInfoList.h"
#include "contentServer/definition/ServiceResults.h"
#include "contentServer/http/client/ClientImplementation.h"
#include "contentServer/http/common/RequestMessage.h"
#include "contentServer/http/common/ResponseMessage.h"
#include "contentServer/http/server/ServerInterface.h"
#include "contentServer/memory/MemoryImplementation.h"

using namespace SmartMet;
using namespace GridTest;
namespace CS = ContentServer;

namespace
{
class LoopClient : public CS::HTTP::ClientImplementation
{
 public:
  explicit LoopClient(CS::ServiceInterface &service) { itsServer.init(&service, true, true); }

 protected:
  void sendRequest(T::RequestMessage &request, T::ResponseMessage &response) override
  {
    T::ResponseMessage sent;
    itsServer.processRequest(request, sent);
    for (uint i = 0; i < sent.getLineCount(); i++)
    {
      for (char ch : sent.getLineByIndex(i))
        response.addChar(ch);
      response.addChar('\n');
    }
    response.addChar('\0');
  }

 private:
  CS::HTTP::ServerInterface itsServer;
};

// A memory content server with one producer, one generation and three files of three
// parameters each, and a client talking to it

struct World
{
  CS::MemoryImplementation storage;
  LoopClient client{storage};
  T::ProducerInfo producer;
  T::GenerationInfo generation;
  std::vector<T::FileId> files;

  World()
  {
    storage.init(false, false, false, true, "/nonexistent", 0);
    producer = makeProducer("P");
    BOOST_TEST_REQUIRE(storage.addProducerInfo(SESSION, producer) == 0);
    generation = makeGeneration(producer.mProducerId, "P:1", BASE_TIME);
    BOOST_TEST_REQUIRE(storage.addGenerationInfo(SESSION, generation) == 0);
    files = addFiles(storage,
                     producer.mProducerId,
                     generation.mGenerationId,
                     "p",
                     3,
                     {{153, "T-K"}, {139, "P-PA"}, {163, "RH-PRCNT"}});
  }
};
}  // namespace

BOOST_AUTO_TEST_CASE(basic_requests)
{
  World w;
  BOOST_TEST(producerCount(w.client) == 1U);
  BOOST_TEST(generationCount(w.client) == 1U);
  BOOST_TEST(fileCount(w.client) == 3U);
  BOOST_TEST(contentCount(w.client) == 9U);

  T::ProducerInfo p;
  BOOST_TEST_REQUIRE(w.client.getProducerInfoByName(SESSION, "P", p) == 0);
  BOOST_TEST(p.mProducerId == w.producer.mProducerId);
  BOOST_TEST(p.mTitle == w.producer.mTitle);
}

BOOST_AUTO_TEST_CASE(methods_of_the_client_are_known_to_the_server)
{
  // The server must recognize these methods, which the client sends
  World w;

  T::ProducerInfo p = w.producer;
  p.mTitle = "new title";
  BOOST_TEST(w.client.setProducerInfo(SESSION, p) == 0);
  T::ProducerInfo p2;
  BOOST_TEST_REQUIRE(w.storage.getProducerInfoById(SESSION, p.mProducerId, p2) == 0);
  BOOST_TEST(p2.mTitle == "new title");

  T::GenerationInfo g = w.generation;
  g.mDescription = "new description";
  BOOST_TEST(w.client.setGenerationInfo(SESSION, g) == 0);
  T::GenerationInfo g2;
  BOOST_TEST_REQUIRE(w.storage.getGenerationInfoById(SESSION, g.mGenerationId, g2) == 0);
  BOOST_TEST(g2.mDescription == "new description");

  T::FileInfo f;
  BOOST_TEST_REQUIRE(w.storage.getFileInfoById(SESSION, w.files[0], f) == 0);
  f.mSourceId = 555;
  BOOST_TEST(w.client.setFileInfo(SESSION, f) == 0);
  T::FileInfo f2;
  BOOST_TEST_REQUIRE(w.storage.getFileInfoById(SESSION, w.files[0], f2) == 0);
  BOOST_TEST(f2.mSourceId == 555U);

  T::ContentInfo c;
  BOOST_TEST_REQUIRE(w.storage.getContentInfo(SESSION, w.files[0], 1, c) == 0);
  c.mParameterLevel = 850;
  BOOST_TEST(w.client.setContentInfo(SESSION, c) == 0);

  time_t start = 0;
  time_t end = 0;
  BOOST_TEST(w.client.getContentTimeRangeByProducerAndGenerationId(
                 SESSION, w.producer.mProducerId, w.generation.mGenerationId, start, end) == 0);
  BOOST_TEST(start == BASE_TIME);
  BOOST_TEST(end == BASE_TIME + 2 * 3600);

  BOOST_TEST(w.client.deleteFileInfoListByGenerationIdAndForecastTime(
                 SESSION, w.generation.mGenerationId, 1008, 1, -1, std::string("20260101T020000")) == 0);
  BOOST_TEST(fileCount(w.storage) == 2U);
  BOOST_TEST(contentCount(w.storage) == 6U);
}

BOOST_AUTO_TEST_CASE(content_by_file_id_and_by_file_id_list)
{
  World w;

  T::ContentInfoList one;
  BOOST_TEST(w.client.getContentListByFileId(SESSION, w.files[1], one) == 0);
  BOOST_TEST_REQUIRE(one.getLength() == 3U);
  for (uint i = 0; i < 3; i++)
    BOOST_TEST(one.getContentInfoByIndex(i)->mFileId == w.files[1]);

  std::vector<T::FileId> ids = {w.files[0], w.files[2]};
  T::ContentInfoList two;
  BOOST_TEST(w.client.getContentListByFileIdList(SESSION, ids, two) == 0);
  BOOST_TEST_REQUIRE(two.getLength() == 6U);
  std::set<T::FileId> found;
  for (uint i = 0; i < 6; i++)
    found.insert(two.getContentInfoByIndex(i)->mFileId);
  BOOST_TEST(found == std::set<T::FileId>(ids.begin(), ids.end()), boost::test_tools::per_element());
}

BOOST_AUTO_TEST_CASE(added_geometry_is_returned_to_the_client)
{
  // The server answers with the stored record, which the client reads with the key geometryInfo
  World w;
  CS::HTTP::ServerInterface server;
  server.init(&w.storage, true, true);

  T::GeometryInfo geometry;
  geometry.mProducerId = w.producer.mProducerId;
  geometry.mGenerationId = w.generation.mGenerationId;
  geometry.mGeometryId = 1008;
  geometry.mLevelId = 1;

  T::RequestMessage request;
  request.addLine("method", "addGeometryInfo");
  request.addLine("sessionId", static_cast<UInt64>(SESSION));
  request.addLine("geometryInfo", geometry.getCsv());
  T::ResponseMessage response;
  server.processRequest(request, response);

  BOOST_TEST(response.getLineValueByKey("result") == 0);
  BOOST_TEST(response.getLineByKey("geometryInfo") == geometry.getCsv());
}

BOOST_AUTO_TEST_CASE(geometry_requests_of_the_client)
{
  World w;
  T::GeometryInfo geometry;
  geometry.mProducerId = w.producer.mProducerId;
  geometry.mGenerationId = w.generation.mGenerationId;
  geometry.mGeometryId = 1008;
  geometry.mLevelId = 1;
  BOOST_TEST_REQUIRE(w.storage.addGeometryInfo(SESSION, geometry) == 0);

  T::GeometryInfo found;
  BOOST_TEST(w.client.getGeometryInfoById(SESSION, w.generation.mGenerationId, 1008, 1, found) == 0);
  BOOST_TEST(found.mGeometryId == 1008);
  BOOST_TEST(found.mGenerationId == w.generation.mGenerationId);

  T::GeometryInfoList list;
  BOOST_TEST(w.client.getGeometryInfoListByProducerId(SESSION, w.producer.mProducerId, list) == 0);
  BOOST_TEST(list.getLength() == 1U);

  BOOST_TEST(w.client.deleteGeometryInfoById(SESSION, w.generation.mGenerationId, 1008, 1) == 0);
  uint count = 1;
  BOOST_TEST_REQUIRE(w.storage.getGeometryInfoCount(SESSION, count) == 0);
  BOOST_TEST(count == 0U);
}

BOOST_AUTO_TEST_CASE(last_generation_by_status)
{
  World w;
  T::GenerationInfo byId;
  BOOST_TEST(w.client.getLastGenerationInfoByProducerIdAndStatus(
                 SESSION, w.producer.mProducerId, T::GenerationInfo::Status::Ready, byId) == 0);
  BOOST_TEST(byId.mGenerationId == w.generation.mGenerationId);

  T::GenerationInfo byName;
  BOOST_TEST(w.client.getLastGenerationInfoByProducerNameAndStatus(
                 SESSION, "P", T::GenerationInfo::Status::Ready, byName) == 0);
  BOOST_TEST(byName.mGenerationId == w.generation.mGenerationId);
}

BOOST_AUTO_TEST_CASE(deleting_content_by_file_name)
{
  World w;
  BOOST_TEST(w.client.deleteContentListByFileName(SESSION, "p_001.grib") == 0);
  BOOST_TEST(contentCount(w.storage) == 6U);
  BOOST_TEST(fileCount(w.storage) == 3U);
}

BOOST_AUTO_TEST_CASE(content_record_by_file_id_and_message_index)
{
  World w;
  T::ContentInfo expected;
  BOOST_TEST_REQUIRE(w.storage.getContentInfo(SESSION, w.files[1], 2, expected) == 0);

  T::ContentInfo content;
  BOOST_TEST(w.client.getContentInfo(SESSION, w.files[1], 2, content) == 0);
  BOOST_TEST(content.mFileId == w.files[1]);
  BOOST_TEST(content.mMessageIndex == 2U);
  BOOST_TEST(content.mFmiParameterId == 163U);
  BOOST_TEST(content.getCsv() == expected.getCsv());
}

BOOST_AUTO_TEST_CASE(producer_hash_is_unsigned)
{
  // A hash with its highest bit set
  class Storage : public CS::MemoryImplementation
  {
   protected:
    int _getHashByProducerId(T::SessionId, T::ProducerId, UInt64 &hash) override
    {
      hash = 0xF234567890ABCDEFULL;
      return 0;
    }
  };

  Storage storage;
  storage.init(false, false, false, true, "/nonexistent", 0);
  LoopClient client(storage);

  UInt64 hash = 0;
  BOOST_TEST(client.getHashByProducerId(SESSION, 1, hash) == 0);
  BOOST_TEST(hash == 0xF234567890ABCDEFULL);
}

BOOST_AUTO_TEST_CASE(content_searches_by_parameter)
{
  // The searches must send the geometry too
  World w;
  const std::string start = "20260101T000000";
  const std::string end = "20260101T100000";
  const auto type = T::ParamKeyTypeValue::FMI_ID;
  auto &c = w.client;

  for (T::GeometryId geometry : {1008, 9999})
  {
    BOOST_TEST_CONTEXT("geometry " << geometry)
    {
      const uint expected = (geometry == 1008 ? 3U : 0U);
      T::ContentInfoList l1, l2, l3, l4, l5;
      BOOST_TEST(c.getContentListByParameter(
                     SESSION, type, "153", 1, 0, 0, -1, -1, geometry, start, end, 0, l1) == 0);
      BOOST_TEST(l1.getLength() == expected);
      BOOST_TEST(c.getContentListByParameterAndGenerationId(
                     SESSION, w.generation.mGenerationId, type, "153", 1, 0, 0, -1, -1, geometry, start, end, 0, l2) == 0);
      BOOST_TEST(l2.getLength() == expected);
      BOOST_TEST(c.getContentListByParameterAndGenerationName(
                     SESSION, w.generation.mName, type, "153", 1, 0, 0, -1, -1, geometry, start, end, 0, l3) == 0);
      BOOST_TEST(l3.getLength() == expected);
      BOOST_TEST(c.getContentListByParameterAndProducerId(
                     SESSION, w.producer.mProducerId, type, "153", 1, 0, 0, -1, -1, geometry, start, end, 0, l4) == 0);
      BOOST_TEST(l4.getLength() == expected);
      BOOST_TEST(c.getContentListByParameterAndProducerName(
                     SESSION, "P", type, "153", 1, 0, 0, -1, -1, geometry, start, end, 0, l5) == 0);
      BOOST_TEST(l5.getLength() == expected);
    }
  }
}

BOOST_AUTO_TEST_CASE(content_searches_with_epoch_times)
{
  // The time_t forms of the time based searches (used by the content cache when it forwards a
  // request) work as the string forms
  World w;
  const time_t start = BASE_TIME;
  const time_t end = BASE_TIME + 3600;
  const auto type = T::ParamKeyTypeValue::FMI_ID;
  auto &c = w.client;
  const auto gen = w.generation.mGenerationId;

  T::ContentInfoList l1, l2, l3, l4, l5, l6, l7, l8;
  BOOST_TEST(c.getContentListByGenerationIdAndTimeRange(SESSION, gen, start, end, l1) == 0);
  BOOST_TEST(l1.getLength() == 6U);
  BOOST_TEST(c.getContentListByGenerationNameAndTimeRange(SESSION, "P:1", start, end, l2) == 0);
  BOOST_TEST(l2.getLength() == 6U);
  BOOST_TEST(c.getContentListByParameter(SESSION, type, "153", 1, 0, 0, -1, -1, 1008, start, end,
                                         0, l3) == 0);
  BOOST_TEST(l3.getLength() == 2U);
  BOOST_TEST(c.getContentListByParameterAndGenerationId(SESSION, gen, type, "153", 1, 0, 0, -1, -1,
                                                        1008, start, end, 0, l4) == 0);
  BOOST_TEST(l4.getLength() == 2U);
  BOOST_TEST(c.getContentListByParameterAndGenerationName(SESSION, "P:1", type, "153", 1, 0, 0, -1,
                                                          -1, 1008, start, end, 0, l5) == 0);
  BOOST_TEST(l5.getLength() == 2U);
  BOOST_TEST(c.getContentListByParameterAndProducerId(SESSION, w.producer.mProducerId, type, "153",
                                                      1, 0, 0, -1, -1, 1008, start, end, 0, l6) == 0);
  BOOST_TEST(l6.getLength() == 2U);
  BOOST_TEST(c.getContentListByParameterAndProducerName(SESSION, "P", type, "153", 1, 0, 0, -1, -1,
                                                        1008, start, end, 0, l7) == 0);
  BOOST_TEST(l7.getLength() == 2U);
  BOOST_TEST(c.getContentListByParameterGenerationIdAndForecastTime(SESSION, gen, type, "153", 1, 0,
                                                                    -1, -1, 1008, end, l8) == 0);
  BOOST_TEST(l8.getLength() == 1U);
}

BOOST_AUTO_TEST_CASE(failed_request_is_not_a_success)
{
  // Nothing listens on this port: the requests cannot succeed
  CS::HTTP::ClientImplementation client;
  client.init("http://127.0.0.1:1/");

  BOOST_TEST(client.deleteFileInfoById(SESSION, 1) != 0);
  BOOST_TEST(client.clear(SESSION) != 0);

  T::ProducerInfoList producers;
  BOOST_TEST(client.getProducerInfoList(SESSION, producers) ==
             CS::Result::NO_CONNECTION_TO_PERMANENT_STORAGE);
}

BOOST_AUTO_TEST_CASE(response_lines_are_assembled_whole)
{
  // The response arrives character by character. A long line must stay one line, and the
  // closing '\0' of sendRequest must end a last line that has no newline.
  const std::string longLine = "fileInfo=" + std::string(12000, 'x') + "end";
  T::ResponseMessage response;
  for (char ch : longLine)
    response.addChar(ch);
  response.addChar('\n');
  for (char ch : std::string("result=0"))
    response.addChar(ch);
  response.addChar('\0');

  BOOST_TEST_REQUIRE(response.getLineCount() == 2U);
  BOOST_TEST(response.getLineByIndex(0) == longLine);
  BOOST_TEST(response.getLineByIndex(1) == "result=0");
}

BOOST_AUTO_TEST_CASE(client_replaces_the_contents_of_the_result_lists)
{
  // As the other content server implementations, the client returns only the records of the
  // request also in a list that has been used before
  World w;

  T::ProducerInfoList producers;
  T::GenerationInfoList generations;
  T::FileInfoList files;
  T::ContentInfoList contents;
  std::set<std::string> times;
  for (int round = 0; round < 2; round++)
  {
    BOOST_TEST_REQUIRE(w.client.getProducerInfoList(SESSION, producers) == 0);
    BOOST_TEST_REQUIRE(w.client.getGenerationInfoList(SESSION, generations) == 0);
    BOOST_TEST_REQUIRE(w.client.getFileInfoList(SESSION, 0, 1000, files) == 0);
    BOOST_TEST_REQUIRE(w.client.getContentList(SESSION, 0, 0, 1000, contents) == 0);
    BOOST_TEST_REQUIRE(
        w.client.getContentTimeListByGenerationId(SESSION, w.generation.mGenerationId, times) == 0);
  }
  BOOST_TEST(producers.getLength() == 1U);
  BOOST_TEST(generations.getLength() == 1U);
  BOOST_TEST(files.getLength() == 3U);
  BOOST_TEST(contents.getLength() == 9U);

  // A set keeps the entries of an earlier request
  times.insert("19000101T000000");
  BOOST_TEST_REQUIRE(
      w.client.getContentTimeListByGenerationId(SESSION, w.generation.mGenerationId, times) == 0);
  BOOST_TEST(times.count("19000101T000000") == 0U);
}

BOOST_AUTO_TEST_CASE(request_values_with_line_breaks_are_rejected)
{
  // A value containing a line break would inject extra lines into the request: the client
  // refuses to send it (nothing listens on this port, so a sent request would only fail)
  CS::HTTP::ClientImplementation client;
  client.init("http://127.0.0.1:1/");

  for (const char *name : {"P\nmethod=clear", "P\rx"})
  {
    T::ProducerInfo producer = makeProducer(name);
    BOOST_CHECK_THROW(client.addProducerInfo(SESSION, producer), Fmi::Exception);
  }
  T::ProducerInfo producer;
  BOOST_CHECK_THROW(client.getProducerInfoByName(SESSION, "P\n", producer), Fmi::Exception);
}

BOOST_AUTO_TEST_CASE(events_are_transferred_to_the_client)
{
  // A content cache or merge over HTTP follows the events of the server: their ids and the start
  // time of the server must arrive, also the start time when the server has no events
  World w;
  T::EventInfo last;
  BOOST_TEST_REQUIRE(w.storage.getLastEventInfo(SESSION, 0, last) == 0);
  BOOST_TEST_REQUIRE(last.mEventId > 1U);

  T::EventInfo clientLast;
  BOOST_TEST_REQUIRE(w.client.getLastEventInfo(SESSION, 0, clientLast) == 0);
  BOOST_TEST(clientLast.mEventId == last.mEventId);
  BOOST_TEST(clientLast.mServerTime == last.mServerTime);

  T::EventInfoList expected;
  BOOST_TEST_REQUIRE(w.storage.getEventInfoList(SESSION, 0, 1, 1000, expected) == 0);
  T::EventInfoList events;
  BOOST_TEST_REQUIRE(w.client.getEventInfoList(SESSION, 0, 1, 1000, events) == 0);
  BOOST_TEST_REQUIRE(events.getLength() == expected.getLength());
  BOOST_TEST_REQUIRE(events.getLength() > 0U);
  T::EventInfo *e = expected.getFirstEvent();
  T::EventInfo *a = events.getFirstEvent();
  while (e != nullptr && a != nullptr)
  {
    BOOST_TEST(a->mEventId == e->mEventId);
    BOOST_TEST(a->mType == e->mType);
    BOOST_TEST(a->mId1 == e->mId1);
    BOOST_TEST(a->mServerTime == e->mServerTime);
    // Data of several lines cannot be sent, the client reads the records by the ids instead
    if (e->mEventData.find('\n') == std::string::npos)
      BOOST_TEST(a->mEventData == e->mEventData);
    else
      BOOST_TEST(a->mEventData.empty());
    e = e->nextItem;
    a = a->nextItem;
  }

  CS::MemoryImplementation empty;
  empty.init(false, false, false, true, "/nonexistent", 0);
  LoopClient emptyClient(empty);
  T::EventInfo none;
  BOOST_TEST_REQUIRE(empty.getLastEventInfo(SESSION, 0, none) == CS::Result::DATA_NOT_FOUND);
  BOOST_TEST_REQUIRE(none.mServerTime > 0);
  T::EventInfo clientNone;
  BOOST_TEST(emptyClient.getLastEventInfo(SESSION, 0, clientNone) == CS::Result::DATA_NOT_FOUND);
  BOOST_TEST(clientNone.mServerTime == none.mServerTime);
}
