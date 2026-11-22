#include "ContentInfo.h"

#include <macgyver/Exception.h>
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/common/GeneralDefinitions.h>
#include <grid-files/common/StringFactory.h>
#include <cstring>


namespace SmartMet
{
namespace T
{

/*! \brief Default constructor for ContentInfo. */

ContentInfo::ContentInfo()
{
  try
  {
    mProducerId = 0;
    mGenerationId = 0;
    mFileType = T::FileTypeValue::Unknown;
    mFileId = 0;
    mMessageIndex = 0;
    mFilePosition = 0;
    mMessageSize = 0;
    mFmiParameterId = 0;
    mFmiParameterLevelId = 0;
    mParameterLevel = 0;
    mForecastType = 0;
    mForecastNumber = 0;
    mFlags = 0;
    mStorageId = 0;
    mSourceId = 0;
    mGeometryId = 0;
    mForecastTimeUTC = 0;
    mModificationTime = 0;
    mDeletionTime = 0;
    mFmiParameterName = 0;
    mForecastTime = 0;
    mAggregationId = 0;
    mAggregationPeriod = 0;
    mProcessingTypeId = 0;
    mProcessingTypeValue1 = 0;
    mProcessingTypeValue2 = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Copy constructor for ContentInfo. */

ContentInfo::ContentInfo(const ContentInfo& contentInfo)
{
  try
  {
    mProducerId = contentInfo.mProducerId;
    mGenerationId = contentInfo.mGenerationId;
    mFileType = contentInfo.mFileType;
    mFileId = contentInfo.mFileId;
    mMessageIndex = contentInfo.mMessageIndex;
    mFilePosition = contentInfo.mFilePosition;
    mMessageSize = contentInfo.mMessageSize;
    mForecastTimeUTC = contentInfo.mForecastTimeUTC;
    mFmiParameterId = contentInfo.mFmiParameterId;
    mFmiParameterName = contentInfo.mFmiParameterName;
    mFmiParameterLevelId = contentInfo.mFmiParameterLevelId;
    mParameterLevel = contentInfo.mParameterLevel;
    mForecastType = contentInfo.mForecastType;
    mForecastNumber = contentInfo.mForecastNumber;
    mFlags = contentInfo.mFlags;
    mStorageId = contentInfo.mStorageId;
    mSourceId = contentInfo.mSourceId;
    mGeometryId = contentInfo.mGeometryId;
    mModificationTime = contentInfo.mModificationTime;
    mDeletionTime = contentInfo.mDeletionTime;
    mFmiParameterName = contentInfo.mFmiParameterName;
    mForecastTime = contentInfo.mForecastTime;
    mAggregationId = contentInfo.mAggregationId;
    mAggregationPeriod = contentInfo.mAggregationPeriod;
    mProcessingTypeId = contentInfo.mProcessingTypeId;
    mProcessingTypeValue1 = contentInfo.mProcessingTypeValue1;
    mProcessingTypeValue2 = contentInfo.mProcessingTypeValue2;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Construct ContentInfo from a CSV-formatted string. */

ContentInfo::ContentInfo(const char *csv)
{
  try
  {
    mProducerId = 0;
    mGenerationId = 0;
    mFileType = T::FileTypeValue::Unknown;
    mFileId = 0;
    mMessageIndex = 0;
    mFilePosition = 0;
    mMessageSize = 0;
    mFmiParameterId = 0;
    mFmiParameterLevelId = 0;
    mFmiParameterName = 0;
    mParameterLevel = 0;
    mForecastType = 0;
    mForecastNumber = 0;
    mFlags = 0;
    mStorageId = 0;
    mSourceId = 0;
    mGeometryId = 0;
    mForecastTime = 0;
    mForecastTimeUTC = 0;
    mModificationTime = 0;
    mDeletionTime = 0;
    mAggregationId = 0;
    mAggregationPeriod = 0;
    mProcessingTypeId = 0;
    mProcessingTypeValue1 = 0;
    mProcessingTypeValue2 = 0;
    setCsv(csv);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Destructor for ContentInfo. */

ContentInfo::~ContentInfo()
{
  try
  {
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Copy assignment operator for ContentInfo. */

ContentInfo& ContentInfo::operator=(const ContentInfo& contentInfo)
{
  try
  {
    if (&contentInfo == this)
      return *this;

    mProducerId = contentInfo.mProducerId;
    mGenerationId = contentInfo.mGenerationId;
    mFileType = contentInfo.mFileType;
    mFileId = contentInfo.mFileId;
    mMessageIndex = contentInfo.mMessageIndex;
    mFilePosition = contentInfo.mFilePosition;
    mMessageSize = contentInfo.mMessageSize;
    mForecastTimeUTC = contentInfo.mForecastTimeUTC;
    mFmiParameterId = contentInfo.mFmiParameterId;
    mFmiParameterName = contentInfo.mFmiParameterName;
    mFmiParameterLevelId = contentInfo.mFmiParameterLevelId;
    mParameterLevel = contentInfo.mParameterLevel;
    mForecastType = contentInfo.mForecastType;
    mForecastNumber = contentInfo.mForecastNumber;
    mFlags = contentInfo.mFlags;
    mStorageId = contentInfo.mStorageId;
    mSourceId = contentInfo.mSourceId;
    mGeometryId = contentInfo.mGeometryId;
    mModificationTime = contentInfo.mModificationTime;
    mDeletionTime = contentInfo.mDeletionTime;
    mForecastTime = contentInfo.mForecastTime;
    mFmiParameterName = contentInfo.mFmiParameterName;
    mAggregationId = contentInfo.mAggregationId;
    mAggregationPeriod = contentInfo.mAggregationPeriod;
    mProcessingTypeId = contentInfo.mProcessingTypeId;
    mProcessingTypeValue1 = contentInfo.mProcessingTypeValue1;
    mProcessingTypeValue2 = contentInfo.mProcessingTypeValue2;

    return *this;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the FMI parameter name string. */

char* ContentInfo::getFmiParameterName() const
{
  try
  {
    return stringFactory[mFmiParameterName];
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Set the FMI parameter name from a C string. */

void ContentInfo::setFmiParameterName(const char *name)
{
  try
  {
    // No fixed size buffer: the names come from files and requests
    std::string buf(name);
    for (auto& ch : buf)
      ch = toupper(ch);

    mFmiParameterName = stringFactory.create(buf.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Set the FMI parameter name from a std::string. */

void ContentInfo::setFmiParameterName(const std::string& name)
{
  try
  {
    setFmiParameterName(name.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the forecast time string. */

char* ContentInfo::getForecastTime() const
{
  try
  {
    return stringFactory[mForecastTime];
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Set the forecast time from a time_t value. */

void ContentInfo::setForecastTime(time_t ftime)
{
  try
  {
    mForecastTimeUTC = ftime;
    std::string tmp = utcTimeFromTimeT(ftime);
    mForecastTime = stringFactory.create(tmp.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Set the forecast time from a C string. */

void ContentInfo::setForecastTime(const char *ftime)
{
  try
  {
    mForecastTime = stringFactory.create(ftime);
    mForecastTimeUTC = utcTimeToTimeT(ftime);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Set the forecast time from a std::string. */

void ContentInfo::setForecastTime(const std::string& ftime)
{
  try
  {
    setForecastTime(ftime.c_str());
    mForecastTimeUTC = utcTimeToTimeT(ftime);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return this record formatted as a CSV row. */

std::string ContentInfo::getCsv() const
{
  try
  {
    char st[1000];
    snprintf(st,sizeof(st),"%lu;%u;%u;%lu;%u;%u;%lu;;%s;%u;%s;%d;%d;%d;%f;%f;%d;;;%d;;;%d;%d;;%u;%u;%d;%ld;%ld;%u",
        mFileId,
        mMessageIndex,
        mFileType,
        mFilePosition,
        mMessageSize,
        mProducerId,
        mGenerationId,
        //mGroupFlags,
        getForecastTime(),
        mFmiParameterId,
        getFmiParameterName(),
        mAggregationId,
        mAggregationPeriod,
        mProcessingTypeId,
        mProcessingTypeValue1,
        mProcessingTypeValue2,
        mFmiParameterLevelId,
        //mGrib1ParameterLevelId,
        //mGrib2ParameterLevelId,
        mParameterLevel,
        //mFmiParameterUnits.c_str(),
        //mGribParameterUnits.c_str(),
        mForecastType,
        mForecastNumber,
        //mServerFlags,
        mFlags,
        mSourceId,
        mGeometryId,
        mModificationTime,
        mDeletionTime,
        mStorageId
        );

    return std::string(st);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the CSV header row describing the fields. */

std::string ContentInfo::getCsvHeader()
{
  try
  {
    std::string header = "fileId;messageIndex;fileType;filePosition;messageSize;producerId;generationId;;startTime;fmiParameterId;fmiParameterName;aggregationId;aggregationPeriod;processingTypeId;processingTypeValue1;processingTypeValue2;fmiParameterLevelId;grib1ParameterLevelId;grib2ParameterLevelId;parameterLevel;;;mForecastType;mForecastNumber;serverFlags;flags;sourceId;geometryId;modificationTimeT;deletionTimeT";
    return header;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Populate this record from a CSV row C string. */

void ContentInfo::setCsv(const char *csv)
{
  try
  {
    char empty = '\0';
    char *field[100] = {&empty};
    std::string tmp(csv);

    uint c = 0;
    field[0] = tmp.data();
    char *p = tmp.data();
    while (*p != '\0'  &&  c < 100)
    {
      if (*p == ';'  ||  *p == '\n')
      {
        *p = '\0';
        p++;
        c++;
        field[c] = p;
      }
      else
      {
        p++;
      }
    }


    if (c >= 27)
    {
      mFileId = toUInt64(field[0]);
      mMessageIndex = toUInt32(field[1]);
      mFileType = toUInt8(field[2]);
      mFilePosition = toUInt64(field[3]);
      mMessageSize = toUInt32(field[4]);
      mProducerId = toUInt32(field[5]);
      mGenerationId = toUInt64(field[6]);
      //mGroupFlags = toUInt32(field[7]);
      setForecastTime(field[8]);
      try
      {
        mForecastTimeUTC = utcTimeToTimeT(getForecastTime());
      }
      catch (...)
      {
      }

      mFmiParameterId = toUInt32(field[9]);
      setFmiParameterName(field[10]);
      mAggregationId = toInt32(field[11]);
      mAggregationPeriod = toInt32(field[12]);
      mProcessingTypeId = toInt32(field[13]);
      mProcessingTypeValue1 = toFloat(field[14]);
      mProcessingTypeValue2 = toFloat(field[15]);
      mFmiParameterLevelId = toUInt8(field[16]);
      //mGrib1ParameterLevelId = toUInt8(field[17]);
      //mGrib2ParameterLevelId = toUInt8(field[18]);
      mParameterLevel = toInt32(field[19]);
      //mFmiParameterUnits = field[20];
      //mGribParameterUnits = field[21];
      mForecastType = toInt16(field[22]);
      mForecastNumber = toInt16(field[23]);
      //mServerFlags = toUInt64(field[24]);
      mFlags = toUInt32(field[25]);
      mSourceId = toUInt32(field[26]);
      mGeometryId = toInt32(field[27]);
      if (c >= 28)
        mModificationTime = toInt64(field[28]);
      if (c >= 29)
        mDeletionTime = toInt64(field[29]);

      if (c >= 30)
        mStorageId = toUInt32(field[30]);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*
UInt64 ContentInfo::getRequestCounterKey()
{
  try
  {
    UInt64 geometryId = C_UINT64(mGeometryId);
    UInt64 level = C_UINT64(mParameterLevel);
    UInt64 levelId = C_UINT64(mFmiParameterLevelId);
    UInt64 paramId = mFmiParameterId;
    UInt64 key = (geometryId << 48) + (levelId << 40) + (level << 20) + paramId;

    UInt64 producerId = C_UINT64(mProducerId);
    if (producerId > 0)
      key = key * producerId;

    return key;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}
*/




/*! \brief Populate this record from a CSV row std::string. */

void ContentInfo::setCsv(const std::string& csv)
{
  try
  {
    setCsv(csv.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




#if 0 // Moved to inline

/*! \brief Compare this record to another using the requested ordering method. */

int ContentInfo::compare(uint comparisonMethod,ContentInfo *contentInfo)
{
  try
  {
    if (contentInfo == nullptr)
      return 0;

    int res = 0;

    switch (comparisonMethod)
    {
      case ContentInfo::ComparisonMethod::file_message:
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        return num_compare(mMessageIndex,contentInfo->mMessageIndex);

      case ContentInfo::ComparisonMethod::fmiId_producer_generation_level_time:
        res = num_compare(mProducerId,contentInfo->mProducerId);
        if (res != 0)
          return res;
        res = num_compare(mGenerationId,contentInfo->mGenerationId);
        if (res != 0)
          return res;
        res = num_compare(mFmiParameterId,contentInfo->mFmiParameterId);
        if (res != 0)
          return res;
        res = num_compare(mParameterLevel,contentInfo->mParameterLevel);
        if (res != 0)
          return res;
        res = time_compare(mForecastTimeUTC,contentInfo->mForecastTimeUTC);
        if (res != 0)
          return res;
        res = num_compare(mGeometryId,contentInfo->mGeometryId);
        if (res != 0)
          return res;
        res = num_compare(mForecastType,contentInfo->mForecastType);
        if (res != 0)
          return res;
        res = num_compare(mForecastNumber,contentInfo->mForecastNumber);
        if (res != 0)
          return res;
        res = num_compare(mFmiParameterLevelId,contentInfo->mFmiParameterLevelId);
        if (res != 0)
          return res;
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        res = num_compare(mMessageIndex,contentInfo->mMessageIndex);
        if (res != 0)
          return res;
        return 0;

      case ContentInfo::ComparisonMethod::fmiName_producer_generation_level_time:
        res = num_compare(mProducerId,contentInfo->mProducerId);
        if (res != 0)
          return res;
        res = num_compare(mGenerationId,contentInfo->mGenerationId);
        if (res != 0)
          return res;
        res = num_compare(mFmiParameterName,contentInfo->mFmiParameterName);
        if (res != 0)
          return res;
        res = num_compare(mParameterLevel,contentInfo->mParameterLevel);
        if (res != 0)
          return res;
        res = time_compare(mForecastTimeUTC,contentInfo->mForecastTimeUTC);
        if (res != 0)
          return res;
        res = num_compare(mGeometryId,contentInfo->mGeometryId);
        if (res != 0)
          return res;
        res = num_compare(mForecastType,contentInfo->mForecastType);
        if (res != 0)
          return res;
        res = num_compare(mForecastNumber,contentInfo->mForecastNumber);
        if (res != 0)
          return res;
        res = num_compare(mFmiParameterLevelId,contentInfo->mFmiParameterLevelId);
        if (res != 0)
          return res;
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        res = num_compare(mMessageIndex,contentInfo->mMessageIndex);
        if (res != 0)
          return res;
        return 0;

      case ContentInfo::ComparisonMethod::starttime_file_message:
        res = time_compare(mForecastTimeUTC,contentInfo->mForecastTimeUTC);
        if (res != 0)
          return res;
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        return num_compare(mMessageIndex,contentInfo->mMessageIndex);

      case ContentInfo::ComparisonMethod::fmiName_starttime_level_file_message:
        res = num_compare(mFmiParameterName,contentInfo->mFmiParameterName);
        if (res != 0)
          return res;
        res = time_compare(mForecastTimeUTC,contentInfo->mForecastTimeUTC);
        if (res != 0)
          return res;
        res = num_compare(mParameterLevel,contentInfo->mParameterLevel);
        if (res != 0)
          return res;
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        res = num_compare(mMessageIndex,contentInfo->mMessageIndex);
        if (res != 0)
          return res;
        return 0;

      case ContentInfo::ComparisonMethod::fmiId_fmiLevelId_level_starttime_file_message:
        res = num_compare(mFmiParameterId,contentInfo->mFmiParameterId);
        if (res != 0)
          return res;
        res = num_compare(mFmiParameterLevelId,contentInfo->mFmiParameterLevelId);
        if (res != 0)
          return res;
        res = num_compare(mParameterLevel,contentInfo->mParameterLevel);
        if (res != 0)
          return res;
        res = num_compare(mForecastType,contentInfo->mForecastType);
        if (res != 0)
          return res;
        res = num_compare(mForecastNumber,contentInfo->mForecastNumber);
        if (res != 0)
          return res;
        res = time_compare(mForecastTimeUTC,contentInfo->mForecastTimeUTC);
        if (res != 0)
          return res;
        res = num_compare(mGeometryId,contentInfo->mGeometryId);
        if (res != 0)
          return res;
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        res = num_compare(mMessageIndex,contentInfo->mMessageIndex);
        if (res != 0)
          return res;
        return 0;

      case ContentInfo::ComparisonMethod::starttime_fmiId_fmiLevelId_level_file_message:
        res = time_compare(mForecastTimeUTC,contentInfo->mForecastTimeUTC);
        if (res != 0)
          return res;
        res = num_compare(mFmiParameterId,contentInfo->mFmiParameterId);
        if (res != 0)
          return res;
        res = num_compare(mFmiParameterLevelId,contentInfo->mFmiParameterLevelId);
        if (res != 0)
          return res;
        res = num_compare(mParameterLevel,contentInfo->mParameterLevel);
        if (res != 0)
          return res;
        res = num_compare(mForecastType,contentInfo->mForecastType);
        if (res != 0)
          return res;
        res = num_compare(mForecastNumber,contentInfo->mForecastNumber);
        if (res != 0)
          return res;
        res = num_compare(mGeometryId,contentInfo->mGeometryId);
        if (res != 0)
          return res;
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        res = num_compare(mMessageIndex,contentInfo->mMessageIndex);
        if (res != 0)
          return res;
        return 0;

      case ContentInfo::ComparisonMethod::starttime_fmiName_fmiLevelId_level_file_message:
        res = time_compare(mForecastTimeUTC,contentInfo->mForecastTimeUTC);
        if (res != 0)
          return res;
        res = num_compare(mFmiParameterName,contentInfo->mFmiParameterName);
        if (res != 0)
          return res;
        res = num_compare(mFmiParameterLevelId,contentInfo->mFmiParameterLevelId);
        if (res != 0)
          return res;
        res = num_compare(mParameterLevel,contentInfo->mParameterLevel);
        if (res != 0)
          return res;
        res = num_compare(mForecastType,contentInfo->mForecastType);
        if (res != 0)
          return res;
        res = num_compare(mForecastNumber,contentInfo->mForecastNumber);
        if (res != 0)
          return res;
        res = num_compare(mGeometryId,contentInfo->mGeometryId);
        if (res != 0)
          return res;
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        res = num_compare(mMessageIndex,contentInfo->mMessageIndex);
        if (res != 0)
          return res;
        return 0;

      case ContentInfo::ComparisonMethod::generationId_starttime_file_message:
        res = num_compare(mGenerationId,contentInfo->mGenerationId);
        if (res != 0)
          return res;
        res = time_compare(mForecastTimeUTC,contentInfo->mForecastTimeUTC);
        if (res != 0)
          return res;
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        res = num_compare(mMessageIndex,contentInfo->mMessageIndex);
        if (res != 0)
          return res;
        return 0;

      case ContentInfo::ComparisonMethod::fmiName_fmiLevelId_level_starttime_file_message:
        res = num_compare(mFmiParameterName,contentInfo->mFmiParameterName);
        if (res != 0)
          return res;
        res = num_compare(mFmiParameterLevelId,contentInfo->mFmiParameterLevelId);
        if (res != 0)
          return res;
        res = num_compare(mParameterLevel,contentInfo->mParameterLevel);
        if (res != 0)
          return res;
        res = num_compare(mForecastType,contentInfo->mForecastType);
        if (res != 0)
          return res;
        res = num_compare(mForecastNumber,contentInfo->mForecastNumber);
        if (res != 0)
          return res;
        res = num_compare(mGeometryId,contentInfo->mGeometryId);
        if (res != 0)
          return res;
        res = time_compare(mForecastTimeUTC,contentInfo->mForecastTimeUTC);
        if (res != 0)
          return res;
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        res = num_compare(mMessageIndex,contentInfo->mMessageIndex);
        if (res != 0)
          return res;
        return 0;

      case ContentInfo::ComparisonMethod::starttime_generationId_file_message:
        res = time_compare(mForecastTimeUTC,contentInfo->mForecastTimeUTC);
        if (res != 0)
          return res;
        res = num_compare(mGenerationId,contentInfo->mGenerationId);
        if (res != 0)
          return res;
        res = num_compare(mForecastType,contentInfo->mForecastType);
        if (res != 0)
          return res;
        res = num_compare(mForecastNumber,contentInfo->mForecastNumber);
        if (res != 0)
          return res;
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        res = num_compare(mMessageIndex,contentInfo->mMessageIndex);
        if (res != 0)
          return res;
        return 0;

      case ContentInfo::ComparisonMethod::producer_file_message:
        res = num_compare(mProducerId,contentInfo->mProducerId);
        if (res != 0)
          return res;
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        res = num_compare(mMessageIndex,contentInfo->mMessageIndex);
        if (res != 0)
          return res;
        return 0;


      default:
        res = num_compare(mFileId,contentInfo->mFileId);
        if (res != 0)
          return res;
        return num_compare(mMessageIndex,contentInfo->mMessageIndex);
    }
    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}
#endif




/*! \brief Return a deep copy of this ContentInfo. */

ContentInfo* ContentInfo::duplicate()
{
  try
  {
    return new ContentInfo(*this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Print the record contents to the given stream. */

void ContentInfo::print(std::ostream& stream,uint level,uint /*optionFlags*/) const
{
  try
  {
    stream << space(level) << "ContentInfo\n";
    stream << space(level) << "- mFileId                 = " << mFileId << "\n";
    stream << space(level) << "- mFileType               = " << C_INT(mFileType) << "\n";
    stream << space(level) << "- mMessageIndex           = " << mMessageIndex << "\n";
    stream << space(level) << "- mFilePosition           = " << mFilePosition << "\n";
    stream << space(level) << "- mMessageSize            = " << mMessageSize << "\n";
    stream << space(level) << "- mProducerId             = " << mProducerId << "\n";
    stream << space(level) << "- mGenerationId           = " << mGenerationId << "\n";
    stream << space(level) << "- mForecastTime           = " << getForecastTime() << "\n";
    stream << space(level) << "- mForecastTimeUTC        = " << mForecastTimeUTC << "\n";
    stream << space(level) << "- mFmiParameterId         = " << mFmiParameterId << "\n";
    stream << space(level) << "- mFmiParameterName       = " << getFmiParameterName() << "\n";
    stream << space(level) << "- mFmiParameterLevelId    = " << C_INT(mFmiParameterLevelId) << "\n";
    stream << space(level) << "- mParameterLevel         = " << mParameterLevel << "\n";
    stream << space(level) << "- mForecastType           = " << mForecastType << "\n";
    stream << space(level) << "- mForecastNumber         = " << mForecastNumber << "\n";
    stream << space(level) << "- mFlags                  = " << mFlags << "\n";
    stream << space(level) << "- mStorageId              = " << mStorageId << "\n";
    stream << space(level) << "- mSourceId               = " << mSourceId << "\n";
    stream << space(level) << "- mGeometryId             = " << mGeometryId << "\n";
    stream << space(level) << "- mModificationTime       = " << utcTimeFromTimeT(mModificationTime) << "\n";
    stream << space(level) << "- mDeletionTime           = " << utcTimeFromTimeT(mDeletionTime) << "\n";
    stream << space(level) << "- mAggregationId          = " << mAggregationId << "\n";
    stream << space(level) << "- mAggregationPeriod      = " << mAggregationPeriod << "\n";
    stream << space(level) << "- mProcessingTypeId       = " << mProcessingTypeId << "\n";
    stream << space(level) << "- mProcessingTypeValue1   = " << mProcessingTypeValue1 << "\n";
    stream << space(level) << "- mProcessingTypeValue2   = " << mProcessingTypeValue2 << "\n";
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


}
}
