// Tests for the record stores of the merging content server (T::ContentListStorage and
// T::FileListStorage), which keep the records of each content source in a list of its own, and
// for the record lists themselves.

#define BOOST_TEST_MODULE ListStorageTest
#include <boost/test/included/unit_test.hpp>
#include <grid-files/grid/Typedefs.h>
#include <cstdio>
#include <string>
#include <unistd.h>
#include "contentServer/definition/ContentInfo.h"
#include "contentServer/definition/ContentInfoList.h"
#include "contentServer/definition/EventInfo.h"
#include "contentServer/definition/EventInfoList.h"
#include "contentServer/definition/ContentListStorage.h"
#include "contentServer/definition/FileInfo.h"
#include "contentServer/definition/FileInfoList.h"
#include "contentServer/definition/FileListStorage.h"
#include "contentServer/definition/GenerationInfo.h"
#include "contentServer/definition/GenerationInfoList.h"
#include "contentServer/definition/GeometryInfo.h"
#include "contentServer/definition/GeometryInfoList.h"

using namespace SmartMet;

namespace
{
// The content source is in the highest bits of the ids

T::FileId fileId(uint source, uint n)
{
  return (static_cast<T::FileId>(source) << 32) + n;
}

T::ProducerId producerId(uint source)
{
  return (source << 24) + 1;
}

void addContents(T::ContentListStorage &storage, uint source, uint count)
{
  for (uint n = 1; n <= count; n++)
  {
    auto *c = new T::ContentInfo();
    c->mStorageId = source;
    c->mProducerId = producerId(source);
    c->mFileId = fileId(source, n);
    c->mMessageIndex = 0;
    storage.addContentInfo(c);
  }
}

void addFiles(T::FileListStorage &storage, uint source, uint count)
{
  for (uint n = 1; n <= count; n++)
  {
    auto *f = new T::FileInfo();
    f->mStorageId = source;
    f->mProducerId = producerId(source);
    f->mFileId = fileId(source, n);
    f->mName = "file_" + std::to_string(source) + "_" + std::to_string(n);
    storage.addFileInfo(f);
  }
}
}  // namespace

BOOST_AUTO_TEST_CASE(content_pages_over_the_sources)
{
  T::ContentListStorage storage;
  addContents(storage, 0, 5);
  addContents(storage, 1, 20);
  BOOST_TEST(storage.getLength() == 25U);

  // Everything fits into the page
  T::ContentInfoList all;
  storage.getContentInfoList(0, 0, 100, all);
  BOOST_TEST(all.getLength() == 25U);

  // A page continuing from the first source to the second
  T::ContentInfoList page;
  storage.getContentInfoList(fileId(0, 3), 0, 10, page);
  BOOST_TEST_REQUIRE(page.getLength() == 10U);
  BOOST_TEST(page.getContentInfoByIndex(0)->mFileId == fileId(0, 3));
  BOOST_TEST(page.getContentInfoByIndex(2)->mFileId == fileId(0, 5));
  BOOST_TEST(page.getContentInfoByIndex(3)->mFileId == fileId(1, 1));
  BOOST_TEST(page.getContentInfoByIndex(9)->mFileId == fileId(1, 7));

  // The list given is emptied first
  storage.getContentInfoList(fileId(1, 19), 0, 10, page);
  BOOST_TEST(page.getLength() == 2U);
}

BOOST_AUTO_TEST_CASE(file_pages_over_the_sources)
{
  T::FileListStorage storage;
  addFiles(storage, 0, 60);
  addFiles(storage, 1, 200);
  BOOST_TEST(storage.getLength() == 260U);

  T::FileInfoList page;
  storage.getFileInfoList(0, 100, page);
  BOOST_TEST_REQUIRE(page.getLength() == 100U);
  BOOST_TEST(page.getFileInfoByIndex(59)->mFileId == fileId(0, 60));
  BOOST_TEST(page.getFileInfoByIndex(60)->mFileId == fileId(1, 1));
  BOOST_TEST(page.getFileInfoByIndex(99)->mFileId == fileId(1, 40));

  T::FileListStorage storage2;
  addFiles(storage2, 0, 10);
  addFiles(storage2, 1, 200);
  T::FileInfoList page2;
  storage2.getFileInfoList(0, 100, page2);
  BOOST_TEST(page2.getLength() == 100U);
}

// Deleting the last record of a list must also remove its pointer from the array: a copy of the
// list reads every slot of the array, and the search structures of the caches are such copies.
// The lists do not own the records here, so that the deleted record stays readable.

BOOST_AUTO_TEST_CASE(deleted_last_geometry_is_not_copied)
{
  T::GeometryInfo a;
  T::GeometryInfo b;
  a.mGenerationId = 1;
  b.mGenerationId = 2;
  a.mGeometryId = b.mGeometryId = 1008;
  a.mLevelId = b.mLevelId = 1;

  T::GeometryInfoList list;
  list.setReleaseObjects(false);
  list.addGeometryInfo(&a);
  list.addGeometryInfo(&b);
  BOOST_TEST_REQUIRE(list.deleteGeometryInfoById(2, 1008, 1));
  BOOST_TEST(list.getLength() == 1U);

  T::GeometryInfoList copy;
  copy = list;
  BOOST_TEST(copy.getLength() == 1U);
  T::GeometryInfo found;
  BOOST_TEST(copy.getGeometryInfoById(1, 1008, 1, found));
  BOOST_TEST(!copy.getGeometryInfoById(2, 1008, 1, found));
}

BOOST_AUTO_TEST_CASE(deleted_last_generation_is_not_copied)
{
  T::GenerationInfo a;
  T::GenerationInfo b;
  a.mGenerationId = 1;
  b.mGenerationId = 2;

  T::GenerationInfoList list;
  list.setReleaseObjects(false);
  list.addGenerationInfo(&a);
  list.addGenerationInfo(&b);
  BOOST_TEST_REQUIRE(list.deleteGenerationInfoById(2));
  BOOST_TEST(list.getLength() == 1U);

  T::GenerationInfoList copy;
  copy = list;
  BOOST_TEST(copy.getLength() == 1U);
  BOOST_TEST(copy.getGenerationInfoById(1) != nullptr);
  BOOST_TEST(copy.getGenerationInfoById(2) == nullptr);
}

BOOST_AUTO_TEST_CASE(deleted_last_file_is_not_copied)
{
  T::FileInfo a;
  T::FileInfo b;
  T::FileInfo c;
  a.mFileId = 1;
  b.mFileId = 2;
  c.mFileId = 3;
  a.mName = "a";
  b.mName = "b";
  c.mName = "c";

  T::FileInfoList list;
  list.setReleaseObjects(false);
  list.addFileInfo(&a);
  list.addFileInfo(&b);
  list.addFileInfo(&c);

  BOOST_TEST_REQUIRE(list.deleteFileInfoById(3));
  BOOST_TEST(list.getLength() == 2U);
  T::FileInfoList copy;
  copy = list;
  BOOST_TEST(copy.getLength() == 2U);
  BOOST_TEST(copy.getFileInfoById(3) == nullptr);

  BOOST_TEST_REQUIRE(list.deleteFileInfoByName("b"));
  BOOST_TEST(list.getLength() == 1U);
  T::FileInfoList copy2;
  copy2 = list;
  BOOST_TEST(copy2.getLength() == 1U);
  BOOST_TEST(copy2.getFileInfoById(1) != nullptr);
  BOOST_TEST(copy2.getFileInfoById(2) == nullptr);
}

// The copy constructors must leave out the records marked as deleted without leaving holes
// into the array: the binary search reads every slot below the length of the list.

BOOST_AUTO_TEST_CASE(copy_constructor_skips_a_generation_marked_deleted)
{
  T::GenerationInfoList list;
  list.setComparisonMethod(T::GenerationInfo::ComparisonMethod::generationId);
  for (uint id = 1; id <= 3; id++)
  {
    auto *g = new T::GenerationInfo();
    g->mGenerationId = id;
    list.addGenerationInfo(g);
  }
  BOOST_TEST_REQUIRE(list.markDeletedById(2) == 1U);

  T::GenerationInfoList copy(list);
  BOOST_TEST_REQUIRE(copy.getLength() == 2U);
  BOOST_TEST(copy.getGenerationInfoById(1) != nullptr);
  BOOST_TEST(copy.getGenerationInfoById(2) == nullptr);
  BOOST_TEST(copy.getGenerationInfoById(3) != nullptr);
}

BOOST_AUTO_TEST_CASE(copy_constructor_skips_a_geometry_marked_deleted)
{
  T::GeometryInfoList list;
  list.setComparisonMethod(T::GeometryInfo::ComparisonMethod::generationId);
  for (uint id = 1; id <= 3; id++)
  {
    auto *g = new T::GeometryInfo();
    g->mGenerationId = id;
    g->mGeometryId = 1008;
    g->mLevelId = 1;
    list.addGeometryInfo(g);
  }
  BOOST_TEST_REQUIRE(list.markDeletedById(2, 1008, 1) == 1U);

  T::GeometryInfoList copy(list);
  BOOST_TEST_REQUIRE(copy.getLength() == 2U);
  BOOST_TEST(copy.getGeometryInfoById(1, 1008, 1) != nullptr);
  BOOST_TEST(copy.getGeometryInfoById(2, 1008, 1) == nullptr);
  BOOST_TEST(copy.getGeometryInfoById(3, 1008, 1) != nullptr);
}

// The array of a full list (here 50 records, the first allocation) has no slot after the last
// record, so the index check of getFileInfoByIndex must not let the length through.

BOOST_AUTO_TEST_CASE(file_index_equal_to_the_length_is_rejected)
{
  std::vector<T::FileInfo> files(50);
  T::FileInfoList list;
  list.setReleaseObjects(false);
  for (uint n = 0; n < files.size(); n++)
  {
    files[n].mFileId = n + 1;
    files[n].mName = "file_" + std::to_string(n + 1);
    list.addFileInfo(&files[n]);
  }
  BOOST_TEST_REQUIRE(list.getLength() == 50U);
  BOOST_TEST(list.getFileInfoByIndex(49) == &files[49]);

  // The deleted last record leaves its pointer into the array of a full list
  BOOST_TEST_REQUIRE(list.deleteFileInfoByIndex(49));
  BOOST_TEST_REQUIRE(list.getLength() == 49U);
  BOOST_TEST(list.getFileInfoByIndex(49) == nullptr);
}

BOOST_AUTO_TEST_CASE(file_deleted_by_index_from_a_full_list_is_not_copied)
{
  std::vector<T::FileInfo> files(50);
  T::FileInfoList list;
  list.setReleaseObjects(false);
  for (uint n = 0; n < files.size(); n++)
  {
    files[n].mFileId = n + 1;
    files[n].mName = "file_" + std::to_string(n + 1);
    list.addFileInfo(&files[n]);
  }
  BOOST_TEST_REQUIRE(list.deleteFileInfoByIndex(49));
  BOOST_TEST_REQUIRE(list.getLength() == 49U);

  T::FileInfoList copy;
  copy = list;
  BOOST_TEST(copy.getLength() == 49U);
  BOOST_TEST(copy.getFileInfoById(50) == nullptr);
}

// EventInfoList::operator= must not lock the list's own mutex again while it holds it: the
// error checking mutex then reports the re-locking and the inner unlock releases the lock for
// the rest of the copy.

BOOST_AUTO_TEST_CASE(event_list_assignment_does_not_relock)
{
  T::EventInfoList list;
  for (uint n = 1; n <= 3; n++)
  {
    auto *e = new T::EventInfo();
    e->mEventId = n;
    e->mType = 1;
    list.addEventInfo(e);
  }

  T::EventInfoList copy;
  std::fflush(stdout);
  FILE *capture = std::tmpfile();
  BOOST_TEST_REQUIRE(capture != nullptr);
  const int savedStdout = dup(1);
  dup2(fileno(capture), 1);
  copy = list;
  std::fflush(stdout);
  dup2(savedStdout, 1);
  close(savedStdout);

  std::string output;
  std::rewind(capture);
  char buf[256];
  while (std::fgets(buf, sizeof(buf), capture) != nullptr)
    output += buf;
  std::fclose(capture);

  BOOST_TEST(output == "");
  BOOST_TEST(copy.getLength() == 3U);
  BOOST_TEST(copy.getFirstEvent()->mEventId == 1U);
  BOOST_TEST(copy.getLastEvent()->mEventId == 3U);
}

BOOST_AUTO_TEST_CASE(marking_the_content_of_a_source_deleted)
{
  // The marked records stay in the list until deleteMarkedContent() is called
  T::ContentListStorage storage;
  addContents(storage, 0, 2);
  addContents(storage, 1, 3);

  BOOST_TEST(storage.markDeletedByStorageId(1) == 3U);
  BOOST_TEST_REQUIRE(storage.getLength() == 5U);
  for (uint i = 0; i < 5; i++)
  {
    const T::ContentInfo *c = storage.getContentInfoByIndex(i);
    BOOST_TEST_REQUIRE(c != nullptr);
    const bool marked = (c->mFlags & T::ContentInfo::Flags::DeletedContent) != 0;
    BOOST_TEST(marked == (c->mStorageId == 1U));
  }

  storage.deleteMarkedContent();
  BOOST_TEST(storage.getLength() == 2U);
}
