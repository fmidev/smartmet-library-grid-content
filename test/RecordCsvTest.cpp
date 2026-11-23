// The records must survive a round trip through their CSV form, which is how they are
// stored and sent between the servers

#define BOOST_TEST_MODULE RecordCsvTest
#include <boost/test/included/unit_test.hpp>
#include <grid-files/grid/Typedefs.h>
#include <string>
#include "contentServer/definition/EventInfo.h"
#include "contentServer/definition/FileInfo.h"
#include "contentServer/definition/GenerationInfo.h"
#include "contentServer/definition/LevelInfo.h"

using namespace SmartMet;

BOOST_AUTO_TEST_CASE(file_info_keeps_its_storage_id)
{
  T::FileInfo file;
  file.mFileId = 123;
  file.mName = "/data/file.grib";
  file.mSourceId = 7;
  file.mStorageId = 3;

  T::FileInfo copy;
  copy.setCsv(file.getCsv().c_str());
  BOOST_TEST(copy.mFileId == 123U);
  BOOST_TEST(copy.mSourceId == 7U);
  BOOST_TEST(copy.mStorageId == 3U);
}

BOOST_AUTO_TEST_CASE(generation_info_from_csv_keeps_the_content_summary)
{
  T::GenerationInfo generation;
  generation.mGenerationId = 5;
  generation.mName = "test:20260101T000000";
  generation.mAnalysisTime = "20260101T000000";
  generation.mContentStartTime = 1767225600;
  generation.mContentEndTime = 1767312000;
  generation.mContentHash = 0xF234567890ABCDEFULL;

  const std::string csv = generation.getCsv();

  // Both ways of reading the record must give the same result
  T::GenerationInfo copy1;
  copy1.setCsv(csv.c_str());
  T::GenerationInfo copy2(csv.c_str());

  for (const auto *copy : {&copy1, &copy2})
  {
    BOOST_TEST(copy->mGenerationId == 5U);
    BOOST_TEST(copy->mContentStartTime == 1767225600);
    BOOST_TEST(copy->mContentEndTime == 1767312000);
    BOOST_TEST(copy->mContentHash == 0xF234567890ABCDEFULL);
  }
}

BOOST_AUTO_TEST_CASE(level_info_round_trip)
{
  T::LevelInfo level;
  level.mProducerId = 11;
  level.mFmiParameterName = "T-K";
  level.mFmiParameterLevelId = 2;
  level.mParameterLevel = 850;

  T::LevelInfo copy;
  copy.setCsv(level.getCsv().c_str());
  BOOST_TEST(copy.mProducerId == 11U);
  BOOST_TEST(std::string(copy.mFmiParameterName) == "T-K");
  BOOST_TEST(static_cast<int>(copy.mFmiParameterLevelId) == 2);
  BOOST_TEST(copy.mParameterLevel == 850);
}

BOOST_AUTO_TEST_CASE(event_info_keeps_its_event_data)
{
  // The data of an event is itself CSV: a file record followed by its content records,
  // one per line
  T::EventInfo event;
  event.mEventId = 12;
  event.mEventTime = 1767225600;
  event.mServerTime = 1767225000;
  event.mType = 31;
  event.mId1 = 123;
  event.mId2 = 2;
  event.mId3 = 3;
  event.mFlags = 4;
  event.mEventData = "123;2;/data/file.grib;1;5;\n123;0;2;1;5;T-K;\n123;1;2;1;5;P-PA;\n";

  const std::string csv = event.getCsv();

  T::EventInfo copy1;
  copy1.setCsv(csv.c_str());
  T::EventInfo copy2(csv.c_str());

  for (const auto *copy : {&copy1, &copy2})
  {
    BOOST_TEST(copy->mEventId == 12U);
    BOOST_TEST(copy->mEventTime == 1767225600);
    BOOST_TEST(copy->mServerTime == 1767225000);
    BOOST_TEST(copy->mType == 31U);
    BOOST_TEST(copy->mId1 == 123U);
    BOOST_TEST(copy->mId2 == 2U);
    BOOST_TEST(copy->mId3 == 3U);
    BOOST_TEST(copy->mFlags == 4U);
    BOOST_TEST(copy->mEventData == event.mEventData);
  }

  // An event without data
  T::EventInfo plain;
  plain.mEventId = 13;
  plain.mFlags = 9;
  T::EventInfo copy3(plain.getCsv().c_str());
  BOOST_TEST(copy3.mEventId == 13U);
  BOOST_TEST(copy3.mFlags == 9U);
  BOOST_TEST(copy3.mEventData.empty());
}
