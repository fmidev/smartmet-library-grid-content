#include "GenerationInfoList.h"
#include <macgyver/Exception.h>
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/common/AutoWriteLock.h>
#include <grid-files/common/AutoThreadLock.h>
#include <grid-files/common/AutoReadLock.h>
#include <grid-files/common/ShowFunction.h>
#include <macgyver/Hash.h>

#define FUNCTION_TRACE FUNCTION_TRACE_OFF


namespace SmartMet
{
namespace T
{



/*! \brief Qsort comparator for GenerationInfo using comparison method 1. */

namespace
{
int generationInfo_compare_1(const void *_val1,const void *_val2)
{
  if (_val1 != nullptr  &&  _val2 != nullptr)
  {
    auto *obj1 = const_cast<GenerationInfoPtr*>(reinterpret_cast<const GenerationInfoPtr *>(_val1));
    auto *obj2 = const_cast<GenerationInfoPtr*>(reinterpret_cast<const GenerationInfoPtr *>(_val2));

    return (*obj1)->compare(1,(*obj2));
  }
  return 0;
}



/*! \brief Qsort comparator for GenerationInfo using comparison method 2. */

int generationInfo_compare_2(const void *_val1,const void *_val2)
{
  if (_val1 != nullptr  &&  _val2 != nullptr)
  {
    auto *obj1 = const_cast<GenerationInfoPtr*>(reinterpret_cast<const GenerationInfoPtr *>(_val1));
    auto *obj2 = const_cast<GenerationInfoPtr*>(reinterpret_cast<const GenerationInfoPtr *>(_val2));

    return (*obj1)->compare(2,(*obj2));
  }
  return 0;
}



/*! \brief Qsort comparator for GenerationInfo using comparison method 3. */

int generationInfo_compare_3(const void *_val1,const void *_val2)
{
  if (_val1 != nullptr  &&  _val2 != nullptr)
  {
    auto *obj1 = const_cast<GenerationInfoPtr*>(reinterpret_cast<const GenerationInfoPtr *>(_val1));
    auto *obj2 = const_cast<GenerationInfoPtr*>(reinterpret_cast<const GenerationInfoPtr *>(_val2));

    return (*obj1)->compare(3,(*obj2));
  }
  return 0;
}



/*! \brief Qsort comparator for GenerationInfo using comparison method 4. */

int generationInfo_compare_4(const void *_val1,const void *_val2)
{
  if (_val1 != nullptr  &&  _val2 != nullptr)
  {
    auto *obj1 = const_cast<GenerationInfoPtr*>(reinterpret_cast<const GenerationInfoPtr *>(_val1));
    auto *obj2 = const_cast<GenerationInfoPtr*>(reinterpret_cast<const GenerationInfoPtr *>(_val2));

    return (*obj1)->compare(4,(*obj2));
  }
  return 0;
}




/*! \brief Qsort comparator for GenerationInfo using comparison method 5. */

int generationInfo_compare_5(const void *_val1,const void *_val2)
{
  if (_val1 != nullptr  &&  _val2 != nullptr)
  {
    auto *obj1 = const_cast<GenerationInfoPtr*>(reinterpret_cast<const GenerationInfoPtr *>(_val1));
    auto *obj2 = const_cast<GenerationInfoPtr*>(reinterpret_cast<const GenerationInfoPtr *>(_val2));

    return (*obj1)->compare(5,(*obj2));
  }
  return 0;
}
}  // namespace




/*! \brief Default constructor for GenerationInfoList. */

GenerationInfoList::GenerationInfoList()
{
  FUNCTION_TRACE
  try
  {
    mModificationLockPtr = &mModificationLock;
    mReleaseObjects = true;
    mComparisonMethod = GenerationInfo::ComparisonMethod::none;
    mSize = 0;
    mLength = 0;
    mArray = nullptr;
    mModificationLock.setLockingEnabled(false);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Copy constructor for GenerationInfoList. */

GenerationInfoList::GenerationInfoList(GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    mModificationLock.setLockingEnabled(false);
    mModificationLockPtr = &mModificationLock;
    if (generationInfoList.getModificationLockPtr() != mModificationLockPtr)
      generationInfoList.lock();

    mReleaseObjects = true;
    mArray = nullptr;
    mSize = generationInfoList.getSize();
    mLength = generationInfoList.getLength();
    mComparisonMethod = generationInfoList.mComparisonMethod;
    if (mSize > 0)
    {
      mArray = new GenerationInfoPtr[mSize];

      // The records marked as deleted are left out: no holes into the sorted range

      uint p = 0;
      for (uint t=0; t<mSize; t++)
      {
        mArray[t] = nullptr;
        GenerationInfo *info = generationInfoList.getGenerationInfoByIndexNoCheck(t);
        if (info != nullptr && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        {
          mArray[p] = info->duplicate();
          p++;
        }
      }
      mLength = p;
    }
    if (generationInfoList.getModificationLockPtr() != mModificationLockPtr)
      generationInfoList.unlock();
  }
  catch (...)
  {
    generationInfoList.unlock();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Destructor for GenerationInfoList. */

GenerationInfoList::~GenerationInfoList()
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr)
      return;

    AutoWriteLock lock(mModificationLockPtr);
    if (mReleaseObjects && mLength > 0)
    {
      for (uint t=0; t<mLength; t++)
      {
        if (mArray[t] != nullptr  &&  mReleaseObjects)
          delete mArray[t];
      }
    }
    delete[] mArray;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Copy assignment operator for GenerationInfoList. */

GenerationInfoList& GenerationInfoList::operator=(GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (&generationInfoList == this)
      return *this;

    clear();

    AutoWriteLock lock(mModificationLockPtr);

    if (generationInfoList.getModificationLockPtr() != mModificationLockPtr)
      generationInfoList.lock();

    mArray = nullptr;
    uint p = 0;
    mSize = generationInfoList.getSize();
    mLength = generationInfoList.getLength();
    mComparisonMethod = generationInfoList.mComparisonMethod;
    if (mSize > 0)
    {
      mArray = new GenerationInfoPtr[mSize];

      for (uint t=0; t<mSize; t++)
      {
        mArray[t] = nullptr;
        GenerationInfo *info = generationInfoList.getGenerationInfoByIndexNoCheck(t);
        if (info != nullptr && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        {
          if (mReleaseObjects)
            mArray[p] = info->duplicate();
          else
            mArray[p] = info;

          p++;
        }
      }
    }
    if (generationInfoList.getModificationLockPtr() != mModificationLockPtr)
      generationInfoList.unlock();

    mLength = p;
    return *this;
  }
  catch (...)
  {
    generationInfoList.unlock();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Set the pointer to the modification mutex used by the list. */

void GenerationInfoList::setModificationLockPtr(ModificationLock* modificationLockPtr)
{
  FUNCTION_TRACE
  try
  {
    if (modificationLockPtr != nullptr)
      mModificationLockPtr = modificationLockPtr;
    else
      mModificationLockPtr = &mModificationLock;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return a pointer to the internal modification mutex. */

ModificationLock*  GenerationInfoList::getModificationLockPtr()
{
  FUNCTION_TRACE
  try
  {
    return mModificationLockPtr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Acquire the internal mutex protecting the list. */

void GenerationInfoList::lock()
{
  FUNCTION_TRACE
  try
  {
    return mModificationLockPtr->lock();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Release the internal mutex protecting the list. */

void GenerationInfoList::unlock()
{
  FUNCTION_TRACE
  try
  {
    return mModificationLockPtr->unlock();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Add a GenerationInfo record to the list. */

GenerationInfo* GenerationInfoList::addGenerationInfo(GenerationInfo *generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (generationInfo == nullptr)
      return nullptr;

    AutoWriteLock lock(mModificationLockPtr);

    if (mArray == nullptr  ||  mLength == mSize)
    {
      increaseSize(mSize + mSize/5 + 10);
    }

    if (mComparisonMethod == GenerationInfo::ComparisonMethod::none)
    {
      mArray[mLength] = generationInfo;
      mLength++;
      return generationInfo;
    }

    int idx = getClosestIndexNoLock(mComparisonMethod,*generationInfo);

    if (idx < C_INT(mLength)  &&  mArray[idx] != nullptr  &&   mArray[idx]->compare(mComparisonMethod,generationInfo) == 0)
    {
      // If generation with the same id exists, we should not add the new content, because other generationLists might point
      // the existing generation record;

      return mArray[idx];
    }

    while (idx < C_INT(mLength)  &&  mArray[idx] != nullptr  &&   mArray[idx]->compare(mComparisonMethod,generationInfo) < 0)
    {
      idx++;
    }

    if (idx == C_INT(mLength))
    {
      mArray[mLength] = generationInfo;
      mLength++;
      return generationInfo;
    }

    if (idx < C_INT(mLength))
      memmove(&mArray[idx+1],&mArray[idx],sizeof(void*)*(mLength-idx));

    mArray[idx] = generationInfo;
    mLength++;
    return generationInfo;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Increase the capacity of the underlying storage. */

void GenerationInfoList::increaseSize(uint newSize)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr)
    {
      mSize = newSize;
      mLength = 0;
      mArray = new GenerationInfoPtr[mSize];

      for (uint t=0; t<mSize; t++)
      {
        mArray[t] = nullptr;
      }
      return;
    }

    auto *newArray = new GenerationInfoPtr[newSize];
    for (uint t=0; t<newSize; t++)
    {
      if (t < mSize)
      {
        newArray[t] = mArray[t];
      }
      else
      {
        newArray[t] = nullptr;
      }
    }

    delete[] mArray;
    mArray = newArray;
    mSize = newSize;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Remove all entries from the list. */

void GenerationInfoList::clear()
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr)
      return;

    AutoWriteLock lock(mModificationLockPtr);
    if (mReleaseObjects && mLength > 0)
    {
      for (uint t=0; t<mLength; t++)
      {
        if (mArray[t] != nullptr)
          delete mArray[t];

        mArray[t] = nullptr;
      }
    }
    delete[] mArray;
    mArray = nullptr;
    mSize = 0;
    mLength = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the index of the entry closest to the given GenerationInfo. */

int GenerationInfoList::getClosestIndex(uint comparisonMethod,GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return 0;

    AutoReadLock lock(mModificationLockPtr);
    return getClosestIndexNoLock(comparisonMethod,generationInfo);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





namespace
{

/*! \brief Return the index of the first entry equal to the given one in an unsorted array, or 0 if there is none. */

int getFirstEqualIndex(GenerationInfoPtr *array,uint length,uint comparisonMethod,GenerationInfo& generationInfo)
{
  for (uint t=0; t<length; t++)
  {
    if (array[t] != nullptr  &&  array[t]->compare(comparisonMethod,&generationInfo) == 0)
      return t;
  }
  return 0;
}



/*! \brief Return the closest index from the last midpoint of an unsuccessful binary search. */

int getClosestIndexAfterSearch(GenerationInfoPtr *array,uint length,uint comparisonMethod,GenerationInfo& generationInfo,int mid)
{
  if (array[mid]->compare(comparisonMethod,&generationInfo) < 0)
  {
    while (mid < C_INT(length)  &&  array[mid] != nullptr  &&   array[mid]->compare(comparisonMethod,&generationInfo) < 0)
      mid++;

    return mid-1;
  }
  while (mid > 0  &&  array[mid] != nullptr  &&   array[mid]->compare(comparisonMethod,&generationInfo) > 0)
    mid--;

  return mid;
}

}  // namespace





/*! \brief Return the index of the entry closest to the given GenerationInfo without locking. */

int GenerationInfoList::getClosestIndexNoLock(uint comparisonMethod,GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr  ||  mLength == 0)
      return 0;

    if (comparisonMethod != mComparisonMethod)
      return getFirstEqualIndex(mArray,mLength,comparisonMethod,generationInfo);

    int low = 0;
    int high = C_INT(mLength) - 1;
    int mid = 0;

    while (low <= high)
    {
      mid = (low + high) / 2;
      int res = mArray[mid]->compare(comparisonMethod,&generationInfo);

      if (res == 0)
      {
        while (mid > 0  &&  mArray[mid-1]->compare(comparisonMethod,&generationInfo) == 0)
          mid--;

        return mid;
      }

      if (res < 0)
        low = mid + 1;
      else
        high = mid - 1;
    }

    if (mid >= 0  &&  mid < C_INT(mLength))
      return getClosestIndexAfterSearch(mArray,mLength,comparisonMethod,generationInfo,mid);

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Delete the entry matching the given generation id. */

bool GenerationInfoList::deleteGenerationInfoById(T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return false;

    AutoWriteLock lock(mModificationLockPtr);

    GenerationInfo search;
    search.mGenerationId = generationId;
    int idx = getClosestIndexNoLock(GenerationInfo::ComparisonMethod::generationId,search);
    if (idx < 0 ||  idx >= C_INT(mLength))
      return false;

    GenerationInfo *info = mArray[idx];
    if (info->mGenerationId != generationId)
      return false;

    for (uint t=C_UINT(idx)+1; t<mLength; t++)
    {
      mArray[t-1] = mArray[t];
      mArray[t] = nullptr;
    }

    // The last record is deleted without the loop above: its pointer must not be left in the array
    mArray[mLength-1] = nullptr;

    if (mReleaseObjects)
      delete info;

    mLength--;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Delete all entries whose producer id matches the given value. */

uint GenerationInfoList::deleteGenerationInfoListByProducerId(T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return 0;

    AutoWriteLock lock(mModificationLockPtr);
    uint p = 0;
    uint cnt = 0;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      mArray[t] = nullptr;
      if (info != nullptr)
      {
        if (info->mProducerId == producerId)
        {
          cnt++;
          if (mReleaseObjects)
            delete info;
        }
        else
        {
          mArray[p] = info;
          p++;
        }
      }
    }
    mLength = p;
    return cnt;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Remove all entries previously flagged for deletion. */

uint GenerationInfoList::deleteMarkedGenerations()
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return 0;

    AutoWriteLock lock(mModificationLockPtr);
    uint p = 0;
    uint cnt = 0;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      mArray[t] = nullptr;
      if (info != nullptr)
      {
        if (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration)
        {
          cnt++;
          if (mReleaseObjects)
            delete info;
        }
        else
        {
          mArray[p] = info;
          p++;
        }
      }
    }
    mLength = p;
    return cnt;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Flag every entry in the list as deleted. */

uint GenerationInfoList::markDeleted()
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return 0;

    AutoWriteLock lock(mModificationLockPtr);
    uint cnt = 0;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr)
      {
        info->mFlags |= T::GenerationInfo::Flags::DeletedGeneration;
        cnt++;
      }
    }
    return cnt;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Flag entries whose producer id matches the given value as deleted. */

uint GenerationInfoList::markDeletedByProducerId(T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return 0;

    AutoWriteLock lock(mModificationLockPtr);
    uint cnt = 0;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr)
      {
        if (info->mProducerId == producerId)
        {
          info->mFlags |= T::GenerationInfo::Flags::DeletedGeneration;
          cnt++;
        }
      }
    }
    return cnt;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Flag entries whose source id matches the given value as deleted. */

uint GenerationInfoList::markDeletedBySourceId(T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return 0;

    AutoWriteLock lock(mModificationLockPtr);
    uint cnt = 0;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr)
      {
        if (info->mSourceId == sourceId)
        {
          info->mFlags |= T::GenerationInfo::Flags::DeletedGeneration;
          cnt++;
        }
      }
    }
    return cnt;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Flag entries whose storage id matches the given value as deleted. */

uint GenerationInfoList::markDeletedByStorageId(T::StorageId storageId)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return 0;

    AutoWriteLock lock(mModificationLockPtr);
    uint cnt = 0;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr)
      {
        if (info->mStorageId == storageId)
        {
          info->mFlags |= T::GenerationInfo::Flags::DeletedGeneration;
          cnt++;
        }
      }
    }
    return cnt;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Flag the entry matching the given generation id as deleted. */

uint GenerationInfoList::markDeletedById(T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(mModificationLockPtr);

    GenerationInfo *info  = getGenerationInfoById(generationId);
    if (info != nullptr)
    {
      info->mFlags |= T::GenerationInfo::Flags::DeletedGeneration;
      return 1;
    }
    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Return the GenerationInfo matching the given generation id. */

GenerationInfo* GenerationInfoList::getGenerationInfoById(T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);

    GenerationInfo search;
    search.mGenerationId = generationId;
    int idx = getClosestIndexNoLock(GenerationInfo::ComparisonMethod::generationId,search);
    if (idx < 0  ||  C_UINT(idx) >= getLength())
      return nullptr;

    GenerationInfo *info = getGenerationInfoByIndexNoCheck(idx);
    if (info != nullptr  &&  info->mGenerationId == generationId && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      return info;

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Copy the GenerationInfo matching the given generation id into the output structure. */

bool GenerationInfoList::getGenerationInfoById(T::GenerationId generationId,GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return false;

    AutoReadLock lock(mModificationLockPtr);

    GenerationInfo search;
    search.mGenerationId = generationId;
    int idx = getClosestIndexNoLock(GenerationInfo::ComparisonMethod::generationId,search);
    if (idx < 0  ||  C_UINT(idx) >= getLength())
      return false;

    GenerationInfo *info = getGenerationInfoByIndexNoCheck(idx);
    if (info != nullptr  &&  info->mGenerationId == generationId && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
    {
      generationInfo = *info;
      return true;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Delete all entries whose source id matches the given value. */

uint GenerationInfoList::deleteGenerationInfoListBySourceId(T::SourceId sourceId)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return 0;

    AutoWriteLock lock(mModificationLockPtr);
    uint p = 0;
    uint cnt = 0;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      mArray[t] = nullptr;
      if (info != nullptr)
      {
        if (info->mSourceId == sourceId)
        {
          cnt++;
          if (mReleaseObjects)
            delete info;
        }
        else
        {
          mArray[p] = info;
          p++;
        }
      }
    }
    mLength = p;
    return cnt;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Delete all entries whose storage id matches the given value. */

uint GenerationInfoList::deleteGenerationInfoListByStorageId(T::StorageId storageId)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return 0;

    AutoWriteLock lock(mModificationLockPtr);
    uint p = 0;
    uint cnt = 0;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      mArray[t] = nullptr;
      if (info != nullptr)
      {
        if (info->mStorageId == storageId)
        {
          cnt++;
          if (mReleaseObjects)
            delete info;
        }
        else
        {
          mArray[p] = info;
          p++;
        }
      }
    }
    mLength = p;
    return cnt;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the GenerationInfo at the given list index. */

GenerationInfo* GenerationInfoList::getGenerationInfoByIndex(uint index)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);
    if (index >= mLength)
      return nullptr;

    return mArray[index];
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the GenerationInfo at the given list index without bounds checking. */

GenerationInfo* GenerationInfoList::getGenerationInfoByIndexNoCheck(uint index)
{
  FUNCTION_TRACE
  try
  {
    return mArray[index];
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Collect distinct generation ids matching the given status into the output set. */

void GenerationInfoList::getGenerationIdListByStatus(uchar generationStatus,std::set<T::GenerationId>& idList)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return;

    AutoReadLock lock(mModificationLockPtr);
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mStatus == generationStatus && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        idList.insert(info->mGenerationId);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Return the GenerationInfo matching the given generation name. */

GenerationInfo* GenerationInfoList::getGenerationInfoByName(const std::string& generationName)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  strcasecmp(info->mName.c_str(),generationName.c_str()) == 0 && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        return info;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Copy the GenerationInfo matching the given generation name into the output structure. */

bool GenerationInfoList::getGenerationInfoByName(const std::string& generationName,GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return false;

    AutoReadLock lock(mModificationLockPtr);
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  strcasecmp(info->mName.c_str(),generationName.c_str()) == 0 && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        generationInfo = *info;
        return true;
      }
    }
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the GenerationInfo with the given generation id and analysis time. */

GenerationInfo* GenerationInfoList::getGenerationInfoByAnalysisTime(T::GenerationId generationId,const std::string& analysisTime)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);

    if (mComparisonMethod == T::GenerationInfo::ComparisonMethod::analysisTime_generationId)
    {
      GenerationInfo search;
      search.mGenerationId = generationId;
      search.mAnalysisTime = analysisTime;
      int idx = getClosestIndexNoLock(mComparisonMethod,search);
      if (idx >= 0  ||  C_UINT(idx) < getLength())
      {
        GenerationInfo *info = getGenerationInfoByIndexNoCheck(idx);
        if (info != nullptr  &&  info->mAnalysisTime == analysisTime  && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
          return info;
      }
      return nullptr;
    }

    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mAnalysisTime ==  analysisTime && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        return info;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the first GenerationInfo matching the given analysis time. */

GenerationInfo* GenerationInfoList::getGenerationInfoByAnalysisTime(const std::string& analysisTime)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);

    if (mComparisonMethod == T::GenerationInfo::ComparisonMethod::analysisTime)
    {
      GenerationInfo search;
      search.mAnalysisTime = analysisTime;
      int idx = getClosestIndexNoLock(T::GenerationInfo::ComparisonMethod::analysisTime,search);
      if (idx >= 0  ||  C_UINT(idx) < getLength())
      {
        GenerationInfo *info = getGenerationInfoByIndexNoCheck(idx);
        if (info != nullptr  &&  info->mAnalysisTime == analysisTime  && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
          return info;
      }
      return nullptr;
    }

    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mAnalysisTime ==  analysisTime && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        return info;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the list index of the entry with the given generation id and analysis time. */

int GenerationInfoList::getGenerationInfoIndexByAnalysisTime(T::GenerationId generationId,const std::string& analysisTime)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return -1;

    AutoReadLock lock(mModificationLockPtr);

    if (mComparisonMethod == T::GenerationInfo::ComparisonMethod::analysisTime_generationId)
    {
      GenerationInfo search;
      search.mGenerationId = generationId;
      search.mAnalysisTime = analysisTime;
      int idx = getClosestIndexNoLock(mComparisonMethod,search);
      if (idx >= 0  ||  C_UINT(idx) < getLength())
      {
        GenerationInfo *info = getGenerationInfoByIndexNoCheck(idx);
        if (info != nullptr  &&  info->mAnalysisTime == analysisTime  && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
          return idx;
      }
      return -1;
    }

    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mAnalysisTime == analysisTime && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        return t;

    }
    return -1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the list index of the first entry matching the given analysis time. */

int GenerationInfoList::getGenerationInfoIndexByAnalysisTime(const std::string& analysisTime)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return -1;

    AutoReadLock lock(mModificationLockPtr);

    if (mComparisonMethod == T::GenerationInfo::ComparisonMethod::analysisTime)
    {
      GenerationInfo search;
      search.mAnalysisTime = analysisTime;
      int idx = getClosestIndexNoLock(mComparisonMethod,search);
      if (idx >= 0  ||  C_UINT(idx) < getLength())
      {
        GenerationInfo *info = getGenerationInfoByIndexNoCheck(idx);
        if (info != nullptr  &&  info->mAnalysisTime == analysisTime  && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
          return idx;
      }
      return -1;
    }

    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mAnalysisTime == analysisTime && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        return t;

    }
    return -1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the list index of the entry with the given generation id. */

int GenerationInfoList::getGenerationInfoIndexByGenerationId(T::GenerationId generationId)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return -1;

    AutoReadLock lock(mModificationLockPtr);
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mGenerationId == generationId && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        return t;
    }
    return -1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Append all entries matching the given producer id to the target list. */

void GenerationInfoList::getGenerationInfoListByProducerId(T::ProducerId producerId,GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    generationInfoList.clear();

    if (mArray == nullptr ||  mLength == 0)
      return;

    AutoReadLock lock(mModificationLockPtr);

    int len =  getLength();
    int idx = 0;

    if (mComparisonMethod == GenerationInfo::ComparisonMethod::producerId)
    {
      GenerationInfo search;
      search.mProducerId = producerId;

      idx = getClosestIndexNoLock(GenerationInfo::ComparisonMethod::producerId,search);
      if (idx < 0  || idx >= len)
        return;

    }

    for (int t=idx; t<len; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr)
      {
        if (info->mProducerId == producerId && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        {
          if (generationInfoList.getReleaseObjects())
            generationInfoList.addGenerationInfo(info->duplicate());
          else
            generationInfoList.addGenerationInfo(info);
        }
        else
        {
          if (mComparisonMethod == GenerationInfo::ComparisonMethod::producerId  &&  info->mProducerId > producerId)
            return;
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return a hash value computed from the entire list contents. */

std::size_t GenerationInfoList::getHash()
{
  FUNCTION_TRACE
  try
  {
    std::size_t hash = 0;
    if (mArray == nullptr ||  mLength == 0)
      return hash;

    AutoReadLock lock(mModificationLockPtr);

    int len = getLength();
    for (int t=0; t<len; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        Fmi::hash_merge(hash,info->mGenerationId);
        Fmi::hash_merge(hash,info->mStatus);
        Fmi::hash_merge(hash,info->mModificationTime);
      }
    }
    return hash;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return a hash value computed from entries matching the given storage id. */

std::size_t GenerationInfoList::getHashByStorageId(T::StorageId storageId)
{
  FUNCTION_TRACE
  try
  {
    std::size_t hash = 0;
    if (mArray == nullptr ||  mLength == 0)
      return hash;

    AutoReadLock lock(mModificationLockPtr);

    int len = getLength();
    for (int t=0; t<len; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0  &&  info->mStorageId == storageId)
      {
        Fmi::hash_merge(hash,info->mGenerationId);
        Fmi::hash_merge(hash,info->mStatus);
        Fmi::hash_merge(hash,info->mModificationTime);
      }
    }
    return hash;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Return a hash value computed from entries matching the given producer id. */

std::size_t GenerationInfoList::getHashByProducerId(T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    std::size_t hash = 0;
    if (mArray == nullptr ||  mLength == 0)
      return hash;

    AutoReadLock lock(mModificationLockPtr);

    int len =  getLength();
    int idx = 0;

    if (mComparisonMethod == GenerationInfo::ComparisonMethod::producerId)
    {
      GenerationInfo search;
      search.mProducerId = producerId;

      idx = getClosestIndexNoLock(GenerationInfo::ComparisonMethod::producerId,search);
      if (idx < 0  || idx >= len)
        return hash;

    }

    for (int t=idx; t<len; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr)
      {
        if (info->mProducerId == producerId && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        {
          Fmi::hash_merge(hash,info->mGenerationId);
          Fmi::hash_merge(hash,info->mStatus);
          Fmi::hash_merge(hash,info->mModificationTime);
        }
        else
        {
          if (mComparisonMethod == GenerationInfo::ComparisonMethod::producerId  &&  info->mProducerId > producerId)
            return hash;
        }
      }
    }
    return hash;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Append entries matching the given producer id and status to the target list. */

void GenerationInfoList::getGenerationInfoListByProducerIdAndStatus(T::ProducerId producerId,GenerationInfoList& generationInfoList,uchar generationStatus)
{
  FUNCTION_TRACE
  try
  {
    generationInfoList.clear();

    if (mArray == nullptr ||  mLength == 0)
      return;

    AutoReadLock lock(mModificationLockPtr);

    int len =  getLength();
    int idx = 0;

    if (mComparisonMethod == GenerationInfo::ComparisonMethod::producerId)
    {
      GenerationInfo search;
      search.mProducerId = producerId;

      idx = getClosestIndexNoLock(GenerationInfo::ComparisonMethod::producerId,search);
      if (idx < 0  || idx >= len)
        return;

    }

    for (int t=idx; t<len; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr)
      {
        if (info->mProducerId == producerId  &&  info->mStatus == generationStatus && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        {
          if (generationInfoList.getReleaseObjects())
            generationInfoList.addGenerationInfo(info->duplicate());
          else
            generationInfoList.addGenerationInfo(info);
        }
        else
        {
          if (mComparisonMethod == GenerationInfo::ComparisonMethod::producerId  &&  info->mProducerId > producerId)
            return;
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Copy the entry matching the given producer id and analysis time into the output structure. */

bool GenerationInfoList::getGenerationInfoByProducerIdAndAnalysisTime(T::ProducerId producerId,const std::string& analysisTime,GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return false;

    AutoReadLock lock(mModificationLockPtr);

    int len =  getLength();
    int idx = 0;

    if (mComparisonMethod == GenerationInfo::ComparisonMethod::producerId)
    {
      GenerationInfo search;
      search.mProducerId = producerId;

      idx = getClosestIndexNoLock(GenerationInfo::ComparisonMethod::producerId,search);
      if (idx < 0  || idx >= len)
        return false;

    }

    for (int t=idx; t<len; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr)
      {
        if (info->mProducerId == producerId  &&  (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        {
          if (info->mAnalysisTime == analysisTime)
          {
            generationInfo = *info;
            return true;
          }
        }
        else
        {
          if (mComparisonMethod == GenerationInfo::ComparisonMethod::producerId  &&  info->mProducerId > producerId)
            return false;
        }
      }
    }
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Append entries matching the given analysis time to the target list. */

void GenerationInfoList::getGenerationInfoListByAnalysisTime(const std::string& analysisTime,GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    generationInfoList.clear();

    if (mArray == nullptr ||  mLength == 0)
      return;

    AutoReadLock lock(mModificationLockPtr);
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mAnalysisTime == analysisTime && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        if (generationInfoList.getReleaseObjects())
          generationInfoList.addGenerationInfo(info->duplicate());
        else
          generationInfoList.addGenerationInfo(info);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the most recent GenerationInfo for the given producer id and status. */

GenerationInfo* GenerationInfoList::getLastGenerationInfoByProducerIdAndStatus(T::ProducerId producerId,uchar generationStatus)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    GenerationInfo *generationInfo = nullptr;

    AutoReadLock lock(mModificationLockPtr);
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mProducerId == producerId  &&  info->mStatus == generationStatus && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        if (!generationInfo || generationInfo->mAnalysisTime < info->mAnalysisTime)
          generationInfo = info;
      }
    }
    return generationInfo;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the most recent GenerationInfo by content time for the given producer id and status. */

GenerationInfo* GenerationInfoList::getLastGenerationInfoByContentTimeAndStatus(T::ProducerId producerId,uchar generationStatus)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);
    T::GenerationInfo *generationInfo = nullptr;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mProducerId == producerId && info->mStatus == generationStatus  &&  (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        if (generationInfo == nullptr  ||  generationInfo->mContentEndTime < info->mContentEndTime
            ||  (generationInfo->mContentEndTime == info->mContentEndTime  &&  generationInfo->mAnalysisTime < info->mAnalysisTime))
          generationInfo = info;
      }
    }
    return generationInfo;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Copy the most recent GenerationInfo for the given producer id and status into the output structure. */

bool GenerationInfoList::getLastGenerationInfoByProducerIdAndStatus(T::ProducerId producerId,uchar generationStatus,T::GenerationInfo& generationInfo)
{
  FUNCTION_TRACE
  try
  {
    GenerationInfo *info = getLastGenerationInfoByProducerIdAndStatus(producerId,generationStatus);
    if (info == nullptr)
      return false;

    generationInfo = *info;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the GenerationInfo with the most recent analysis time. */

GenerationInfo* GenerationInfoList::getLastGenerationInfoByAnalysisTime()
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);
    T::GenerationInfo *generationInfo = nullptr;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        if (generationInfo == nullptr  ||  generationInfo->mAnalysisTime < info->mAnalysisTime)
          generationInfo = info;
      }
    }
    return generationInfo;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the GenerationInfo with the most recent analysis time for the given status. */

GenerationInfo* GenerationInfoList::getLastGenerationInfoByAnalysisTime(uchar generationStatus)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);
    T::GenerationInfo *generationInfo = nullptr;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr && info->mStatus == generationStatus &&  (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        if (generationInfo == nullptr  ||  generationInfo->mAnalysisTime < info->mAnalysisTime)
          generationInfo = info;
      }
    }
    return generationInfo;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the GenerationInfo with the earliest analysis time. */

GenerationInfo* GenerationInfoList::getFirstGenerationInfoByAnalysisTime()
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);
    T::GenerationInfo *generationInfo = nullptr;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        if (generationInfo == nullptr  ||  generationInfo->mAnalysisTime > info->mAnalysisTime)
          generationInfo = info;
      }
    }
    return generationInfo;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the GenerationInfo with the earliest analysis time for the given status. */

GenerationInfo* GenerationInfoList::getFirstGenerationInfoByAnalysisTime(uchar generationStatus)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);
    T::GenerationInfo *generationInfo = nullptr;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr && info->mStatus == generationStatus &&  (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        if (generationInfo == nullptr  ||  generationInfo->mAnalysisTime > info->mAnalysisTime)
          generationInfo = info;
      }
    }
    return generationInfo;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the most recent GenerationInfo for the given producer id. */

GenerationInfo* GenerationInfoList::getLastGenerationInfoByProducerId(T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);
    T::GenerationInfo *generationInfo = nullptr;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mProducerId == producerId && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        if (generationInfo == nullptr  ||  generationInfo->mAnalysisTime < info->mAnalysisTime)
          generationInfo = info;
      }
    }
    return generationInfo;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the most recent GenerationInfo by content time for the given producer id. */

GenerationInfo* GenerationInfoList::getLastGenerationInfoByContentTime(T::ProducerId producerId)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);
    T::GenerationInfo *generationInfo = nullptr;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mProducerId == producerId && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        if (generationInfo == nullptr  ||  generationInfo->mContentEndTime < info->mContentEndTime
            || (generationInfo->mContentEndTime == info->mContentEndTime  &&  generationInfo->mAnalysisTime < info->mAnalysisTime))
          generationInfo = info;
      }
    }
    return generationInfo;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the GenerationInfo immediately before the given one for the given producer id. */

GenerationInfo*  GenerationInfoList::getPrevGenerationInfoByProducerId(T::ProducerId producerId,const std::string& nextGenerationName)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return nullptr;

    AutoReadLock lock(mModificationLockPtr);
    T::GenerationInfo *generationInfo = nullptr;
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mProducerId == producerId && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        if ((generationInfo == nullptr  &&  info->mName < nextGenerationName)  ||  (generationInfo != nullptr  &&  generationInfo->mName < info->mName  &&  info->mName < nextGenerationName))
          generationInfo = info;
      }
    }
    return generationInfo;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Append all entries matching the given source id to the target list. */

void GenerationInfoList::getGenerationInfoListBySourceId(T::SourceId sourceId,GenerationInfoList& generationInfoList)
{
  FUNCTION_TRACE
  try
  {
    generationInfoList.clear();

    if (mArray == nullptr ||  mLength == 0)
      return;

    AutoReadLock lock(mModificationLockPtr);
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr  &&  info->mSourceId == sourceId && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
      {
        if (generationInfoList.getReleaseObjects())
          generationInfoList.addGenerationInfo(info->duplicate());
        else
          generationInfoList.addGenerationInfo(info);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Return the number of entries in the list. */

uint GenerationInfoList::getLength() const
{
  FUNCTION_TRACE
  try
  {
    return mLength;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the capacity of the underlying storage. */

uint GenerationInfoList::getSize() const
{
  FUNCTION_TRACE
  try
  {
    return mSize;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return whether contained objects are owned and released by the list. */

bool GenerationInfoList::getReleaseObjects() const
{
  FUNCTION_TRACE
  try
  {
    return mReleaseObjects;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Set whether contained objects are owned and released by the list. */

void GenerationInfoList::setReleaseObjects(bool releaseObjects)
{
  FUNCTION_TRACE
  try
  {
    mReleaseObjects = releaseObjects;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Collect distinct analysis times into the output vector, optionally in reverse order. */

void GenerationInfoList::getAnalysisTimes(std::vector<std::string>& analysisTimes,bool reverseOrder)
{
  FUNCTION_TRACE
  try
  {
    if (mArray == nullptr ||  mLength == 0)
      return;

    AutoReadLock lock(mModificationLockPtr);

    std::set<std::string> newList;

    uint sz = getLength();
    for (uint t=0; t<sz; t++)
    {
      GenerationInfo *info = getGenerationInfoByIndexNoCheck(t);
      if (info != nullptr && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        newList.insert(info->mAnalysisTime);
    }

    analysisTimes.reserve(sz);
    if (!reverseOrder)
    {
      for (const auto& it : newList)
      {
        analysisTimes.emplace_back(it);
      }
    }
    else
    {
      for (auto it = newList.rbegin(); it != newList.rend(); ++it)
      {
        analysisTimes.emplace_back(*it);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Enable or disable internal locking on the list. */

void GenerationInfoList::setLockingEnabled(bool lockingEnabled)
{
  FUNCTION_TRACE
  try
  {
    mModificationLock.setLockingEnabled(lockingEnabled);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Set the comparison method used for sorting the list. */

void GenerationInfoList::setComparisonMethod(uint comparisonMethod)
{
  FUNCTION_TRACE
  try
  {
    if (mComparisonMethod == comparisonMethod)
      return;

    sort(comparisonMethod);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Sort the list using the given comparison method. */

void GenerationInfoList::sort(uint comparisonMethod)
{
  FUNCTION_TRACE
  try
  {
    if (mComparisonMethod == comparisonMethod)
      return;

    AutoWriteLock lock(mModificationLockPtr);
    mComparisonMethod = comparisonMethod;

    if (mArray == nullptr || mLength < 2)
      return;

    switch (comparisonMethod)
    {
      case 1:
        qsort(mArray,mLength,sizeof(GenerationInfoPtr),generationInfo_compare_1);
        break;
      case 2:
        qsort(mArray,mLength,sizeof(GenerationInfoPtr),generationInfo_compare_2);
        break;
      case 3:
        qsort(mArray,mLength,sizeof(GenerationInfoPtr),generationInfo_compare_3);
        break;
      case 4:
        qsort(mArray,mLength,sizeof(GenerationInfoPtr),generationInfo_compare_4);
        break;
      case 5:
        qsort(mArray,mLength,sizeof(GenerationInfoPtr),generationInfo_compare_5);
        break;
      default:
        break;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Write the list contents to the named file. */

void GenerationInfoList::writeToFile(const std::string& filename)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(mModificationLockPtr);

    FILE *file = fopen(filename.c_str(),"we");
    if (file == nullptr)
    {
      Fmi::Exception exception(BCP,"Cannot create the file!");
      exception.addParameter("Filename",filename);
      throw exception;
    }

    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr && (info->mFlags & T::GenerationInfo::Flags::DeletedGeneration) == 0)
        fprintf(file,"%s\n",info->getCsv().c_str());
    }
    if (fclose(file) != 0)
      throw Fmi::Exception(BCP, "Failed to close the output file");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Print the list contents to the given stream. */

void GenerationInfoList::print(std::ostream& stream,uint level,uint optionFlags)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(mModificationLockPtr);

    stream << space(level) << "GenerationInfoList\n";
    stream << space(level) << "- mComparisonMethod  = " << mComparisonMethod << "\n";
    for (uint t=0; t<mLength; t++)
    {
      GenerationInfo *info = mArray[t];
      if (info != nullptr)
        info->print(stream,level+1,optionFlags);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




}
}
