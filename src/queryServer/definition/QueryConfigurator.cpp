#include "QueryConfigurator.h"
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/common/AdditionalParameters.h>
#include <grid-files/common/ShowFunction.h>
#include <macgyver/TimeParser.h>
#include <ctime>
#include <fmt/format.h>
#include <string>


#define FUNCTION_TRACE FUNCTION_TRACE_OFF


namespace SmartMet
{
namespace QueryServer
{


namespace
{

/*! \brief Return the timestep in seconds. ISO 8601 durations ("PT30M") are accepted in addition to the
           "30m", "1h" and plain minute forms, and a timestep which is not positive is an error. */

int parseTimestep(const char *timestepStr)
{
  int timestep = 0;
  if (*timestepStr == 'P' || *timestepStr == 'p')
    timestep = static_cast<int>(Fmi::TimeParser::parse_iso_duration(timestepStr).total_seconds());
  else
    timestep = timePeriodToSeconds(timestepStr);

  if (timestep <= 0)
    throw Fmi::Exception(BCP,"The timestep must be positive!").addParameter("timestep",timestepStr);

  return timestep;
}



/*! \brief Return the local time in the given time zone (or in the default one if the zone is null) as UTC time. */

time_t localTime(const std::string& timeStr,const char *timezoneStr)
{
  if (timezoneStr != nullptr)
    return localTimeToTimeT(timeStr,timezoneStr);

  return localTimeToTimeT(timeStr,"");
}



/*! \brief Return the time converted to a UTC time string and back. */

time_t utcTimeRoundTrip(time_t tim)
{
  std::string tmp;
  struct tm tt{};
  gmtime_r(&tim,&tt);
  tmp = fmt::format("{:04d}{:02d}{:02d}T{:02d}{:02d}{:02d}",tt.tm_year + 1900,tt.tm_mon + 1,tt.tm_mday,tt.tm_hour,tt.tm_min,tt.tm_sec);
  return utcTimeToTimeT(tmp);
}



/*! \brief Add the "HH00" strings of the comma separated hours to the time list. */

void addHourList(const char *hourStr,std::set<std::string>& timeList)
{
  std::string tmp;
  std::vector<std::string> partList;
  splitString(hourStr,',',partList);
  for (auto& it : partList)
  {
    tmp = fmt::format("{:02d}00",toInt32(it.c_str()));
    timeList.insert(tmp);
  }
}



/*! \brief Return the start time of the "starttime" attribute ("data" means the start of the data). */

time_t parseStartTime(Query& query,const char *startTimeStr,const char *timezoneStr,time_t currentTime)
{
  if (strcasecmp(startTimeStr,"data") == 0)
  {
    query.mFlags |= Query::Flags::StartTimeFromData;
    query.mSearchType = Query::SearchType::TimeRange;
    return 0;
  }

  if (strcasecmp(startTimeStr,"now") == 0)
    return currentTime;

  return localTime(startTimeStr,timezoneStr);
}



/*! \brief Return the end time of the "endtime" attribute ("data" means the end of the data). */

time_t parseEndTime(Query& query,const char *endTimeStr,const char *timezoneStr)
{
  if (strcasecmp(endTimeStr,"data") == 0)
  {
    query.mFlags |= Query::Flags::EndTimeFromData;
    query.mSearchType = Query::SearchType::TimeRange;
    return 0;
  }

  return localTime(endTimeStr,timezoneStr);
}



/*! \brief Add the comma separated local times of the "timelist" attribute to the forecast times of the query. */

void addForecastTimeList(Query& query,const char *timeListStr,const char *timezoneStr)
{
  std::vector<std::string> tList;
  splitString(timeListStr,',',tList);

  for (auto& it : tList)
    query.mForecastTimeList.insert(utcTimeRoundTrip(localTime(it,timezoneStr)));
}



/*! \brief Move the time forward to the next multiple of the timestep counted from the start of its UTC day. */

time_t alignToTimestep(time_t startTime,int timestep)
{
  std::string tmp;
  struct tm tt{};
  gmtime_r(&startTime,&tt);

  tmp = fmt::format("{:04d}{:02d}{:02d}T000000",tt.tm_year + 1900,tt.tm_mon + 1,tt.tm_mday);
  time_t dayStartTime = localTimeToTimeT(tmp,"UTC");

  long diff = startTime - dayStartTime;
  long steps = (diff / timestep);
  if ((diff % timestep) != 0)
    startTime = dayStartTime + (steps+1)*timestep;

  return startTime;
}



/*! \brief Add the forecast times of the timesteps from startStep onwards, limited to the "HHMM" times of the time list if it is not empty. */

void addTimeSteps(Query& query,time_t startTime,long timesteps,int timestep,int startStep,const std::set<std::string>& timeList)
{
  std::string tmp;
  time_t s = startTime;
  for (int t=0; t<timesteps; t++)
  {
    if (t >= startStep)
    {
      struct tm tt{};
      gmtime_r(&s,&tt);

      tmp = fmt::format("{:02d}{:02d}",tt.tm_hour,tt.tm_min);
      if (timeList.empty()  ||  timeList.find(tmp) != timeList.end())
      {
        tmp = fmt::format("{:04d}{:02d}{:02d}T{:02d}{:02d}{:02d}",tt.tm_year + 1900,tt.tm_mon + 1,tt.tm_mday,tt.tm_hour,tt.tm_min,tt.tm_sec);
        query.mForecastTimeList.insert(utcTimeToTimeT(tmp));
      }
    }
    s += timestep;
  }
}



/*! \brief Return the query parameter of the parameter name and level with the type, location type and interpolation attributes. */

QueryParameter newQueryParameter(const std::string& name,double level,const T::AttributeList& attributeList)
{
  const char *typeStr = attributeList.getAttributeValue("type");
  const char *locationTypeStr = attributeList.getAttributeValue("locationType");
  const char *areaInterpolationMethodStr = attributeList.getAttributeValue("areaInterpolationMethod");
  // The attribute name used to be misspelled "timeIntepolationMethod", so the time
  // interpolation method given by the callers was ignored. The old name is still accepted.
  const char *timeInterpolationMethodStr = attributeList.getAttributeValue("timeInterpolationMethod");
  if (timeInterpolationMethodStr == nullptr)
    timeInterpolationMethodStr = attributeList.getAttributeValue("timeIntepolationMethod");
  const char *levelInterpolationMethodStr = attributeList.getAttributeValue("levelInterpolationMethod");

  QueryParameter param;
  //param.mId;
  if (typeStr != nullptr)
    param.mType = toUInt8(typeStr);

  if (locationTypeStr != nullptr)
    param.mLocationType = toUInt8(locationTypeStr);

  param.mParam = name;
  param.mOrigParam = name;
  //param.mSymbolicName = name;
  //param.mParameterKeyType;
  //param.mParameterKey = name;
  //param.mParameterLevelIdType;
  //param.mParameterLevelId;
  param.mParameterLevel = level;
  //param.mForecastType;
  //param.mForecastNumber;
  if (areaInterpolationMethodStr)
    param.mAreaInterpolationMethod = toInt16(areaInterpolationMethodStr);

  if (timeInterpolationMethodStr)
    param.mTimeInterpolationMethod = toInt16(timeInterpolationMethodStr);

  if (levelInterpolationMethodStr)
    param.mLevelInterpolationMethod = toInt16(levelInterpolationMethodStr);

  //param.mContourLowValues;
  //param.mContourHighValues;
  //param.mContourSmoothSize;
  //param.mContourSmoothDegree;
  //param.mProducerId;
  //param.mGenerationFlags;
  //param.mPrecision;
  //param.mTemporary;
  //param.mFunction;
  //param.mFunctionParams;
  //param.mTimestepsBefore;
  //param.mTimestepsAfter;
  //param.mTimestepSizeInMinutes;
  //param.mFlags;
  return param;
}

}  // namespace




/*! \brief Query Server: Constructor. */

QueryConfigurator::QueryConfigurator()
{
  FUNCTION_TRACE
  try
  {
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Destructor. */

QueryConfigurator::~QueryConfigurator()
{
  FUNCTION_TRACE
  try
  {
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.printError();
  }
}





/*! \brief Query Server: Configure. */

void QueryConfigurator::configure(Query& query,T::AttributeList& attributeList)
{
  FUNCTION_TRACE
  try
  {
    attributeList.setCaseSensitive(false);

    configureProducer(query,attributeList);
    configureGeneration(query,attributeList);
    configureLocation(query,attributeList);
    configureTime(query,attributeList);
    configureParameters(query,attributeList);
    configureMisc(query,attributeList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Configure misc. */

void QueryConfigurator::configureMisc(Query& query,const T::AttributeList& attributeList)
{
  FUNCTION_TRACE
  try
  {
    const char *languageStr = attributeList.getAttributeValue("language");
    if (languageStr != nullptr)
      query.mLanguage = languageStr;

  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Configure producer. */

void QueryConfigurator::configureProducer(Query& query,const T::AttributeList& attributeList)
{
  FUNCTION_TRACE
  try
  {
    const char *producerStr = attributeList.getAttributeValue("producer");
    if (producerStr != nullptr)
    {
      splitString(producerStr,',',query.mProducerNameList);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Configure generation. */

void QueryConfigurator::configureGeneration(Query& query,const T::AttributeList& attributeList)
{
  FUNCTION_TRACE
  try
  {
    const char *analysisTimeStr = attributeList.getAttributeValue("analysisTime");
    if (analysisTimeStr != nullptr)
    {
      query.mAnalysisTime = analysisTimeStr;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Configure time. */

void QueryConfigurator::configureTime(Query& query,const T::AttributeList& attributeList)
{
  FUNCTION_TRACE
  try
  {
    time_t currentTime = time(nullptr);

    time_t startTime = currentTime;
    int startStep = 0;
    int timestep = 3600;
    long timesteps = 24;
    time_t endTime = startTime + (timesteps-1) * timestep;
    std::set<std::string> timeList;

    const char *timestepStr = attributeList.getAttributeValue("timestep");
    const char *timestepsStr = attributeList.getAttributeValue("timesteps");
    const char *timezoneStr = attributeList.getAttributeValue("timezone");
    const char *startStepStr = attributeList.getAttributeValue("startstep");
    const char *startTimeStr = attributeList.getAttributeValue("starttime");
    const char *endTimeStr = attributeList.getAttributeValue("endtime");
    const char *hourStr = attributeList.getAttributeValue("hour");
    const char *timeStr = attributeList.getAttributeValue("time");
    const char *timeListStr = attributeList.getAttributeValue("timelist");

    if (timestepStr != nullptr)
    {
      if (strcasecmp(timestepStr,"data") == 0)
      {
        // The data times are used as such. (Without the flag the time range search expected a
        // fixed timestep, which was zero, and returned no values.)
        query.mSearchType = Query::SearchType::TimeRange;
        query.mFlags |= Query::Flags::TimeStepIsData;
      }
      else
        timestep = parseTimestep(timestepStr);
    }

    if (timezoneStr != nullptr)
    {
      query.mTimezone = timezoneStr;
    }


    if (timestepsStr != nullptr)
    {
      timesteps = toInt32(timestepsStr);
    }


    if (startStepStr != nullptr)
    {
      startStep = toInt32(startStepStr);
    }


    if (hourStr != nullptr)
      addHourList(hourStr,timeList);


    if (timeStr != nullptr)
    {
      splitString(timeStr,',',timeList);
    }


    if (startTimeStr != nullptr)
      startTime = parseStartTime(query,startTimeStr,timezoneStr,currentTime);


    if (endTimeStr != nullptr)
      endTime = parseEndTime(query,endTimeStr,timezoneStr);


    if (timeListStr != nullptr)
    {
      addForecastTimeList(query,timeListStr,timezoneStr);
      startTime = 0;
      endTime = 0;
      timesteps = 0;
    }

    if (startTime > 0)
    {
      startTime = alignToTimestep(startTime,timestep);

      if (endTimeStr == nullptr)
        endTime = startTime + (timesteps-1) * timestep;
      else if (timestepsStr == nullptr)
        timesteps = ((endTime-startTime) / timestep) + 1;

      query.mStartTime = utcTimeRoundTrip(startTime);
    }
    else
    {
      query.mStartTime = 0;
    }

    if (endTime > 0)
      query.mEndTime = utcTimeRoundTrip(endTime);
    else
      query.mEndTime = 0xFFFFFFFF;


    if (query.mSearchType != Query::SearchType::TimeRange  &&  timesteps > 0)
    {
      // This is a time step query. We should generate timeteps.
      addTimeSteps(query,startTime,timesteps,timestep,startStep,timeList);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Configure location. */

void QueryConfigurator::configureLocation(Query& query,const T::AttributeList& attributeList)
{
  FUNCTION_TRACE
  try
  {
    const char *lonlatStr = attributeList.getAttributeValue("lonlat");
    const char *latlonStr = attributeList.getAttributeValue("latlon");
    const char *radiusStr = attributeList.getAttributeValue("radius");
    const char *coordinatesStr = attributeList.getAttributeValue("coordinates");

    if (coordinatesStr != nullptr)
    {
      parseCoordinates(coordinatesStr,',',';',query.mAreaCoordinates);
    }

    if (lonlatStr != nullptr)
    {
      std::vector<double> coordinateList;
      splitString(lonlatStr,',',coordinateList);
      if (coordinateList.size() != 2)
        throw Fmi::Exception(BCP, "Invalid number of coordinates in 'lonlat' parameter!");

      T::Coordinate_vec coordinates;
      coordinates.emplace_back(coordinateList[0],coordinateList[1]);
      query.mAreaCoordinates.emplace_back(coordinates);
    }

    if (latlonStr != nullptr)
    {
      std::vector<double> coordinateList;
      splitString(latlonStr,',',coordinateList);
      if (coordinateList.size() != 2)
        throw Fmi::Exception(BCP, "Invalid number of coordinates in 'latlon' parameter!");

      T::Coordinate_vec coordinates;
      coordinates.emplace_back(coordinateList[1],coordinateList[0]);
      query.mAreaCoordinates.emplace_back(coordinates);
    }

    if (radiusStr != nullptr)
    {
      query.mRadius = toDouble(radiusStr);

      //if (query.mAreaCoordinates.size() == 1  &&  query.mAreaCoordinates[0].size() == 1)
      //  query.mLocationType = QueryParameter::LocationType::Circle;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Configure parameters. */

void QueryConfigurator::configureParameters(Query& query,const T::AttributeList& attributeList)
{
  FUNCTION_TRACE
  try
  {
    const char *levelsStr = attributeList.getAttributeValue("levels");
    const char *paramStr = attributeList.getAttributeValue("param");


    std::set<double> levels;
    if (levelsStr != nullptr)
    {
      splitString(levelsStr,',',levels);
    }

    if (levels.empty())
      levels.insert(0);

    uint levelCount = 0;
    for (auto level = levels.rbegin(); level != levels.rend(); ++level)
    {
      if (paramStr != nullptr)
      {
        std::vector<std::string> paramList;
        splitString(paramStr,',',paramList);

        for (auto p = paramList.begin(); p != paramList.end(); ++p)
        {
          QueryParameter param = newQueryParameter(*p,*level,attributeList);

          if (AdditionalParameters::isAdditionalParameter(p->c_str()))
          {
            if (levelCount == 0)
            {
              param.mParameterKeyType = T::ParamKeyTypeValue::BUILD_IN;
              query.mQueryParameterList.emplace_back(param);
            }
          }
          else
          {
            configureParameter(query,param,attributeList);
            query.mQueryParameterList.emplace_back(param);
          }
        }
      }
      levelCount++;
    }

  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Configure parameter. */

void QueryConfigurator::configureParameter(const Query& /*query*/,QueryParameter& param,const T::AttributeList& /*attributeList*/)
{
  FUNCTION_TRACE
  try
  {
    // A modifiable copy: the name comes from the request and can be of any length
    std::string origParam = param.mOrigParam;
    char *buf = origParam.data();

    char *p1 = strstr(buf,"(");
    if (p1 != nullptr)
    {
      p1++;
      char *p2 = strstr(p1,")");
      if (p2 != nullptr)
      {
        // The parameter is a timeseries function (but not a grid query function).

        *p2 = '\0';
        std::vector<std::string> partList;
        splitString(p1,':',partList);

        if (partList.empty())
        {
          Fmi::Exception exception(BCP,"The parameter inside the parentheses is missing!");
          exception.addParameter("Parameter",param.mOrigParam);
          throw exception;
        }

        param.mParam = partList[0];
        param.mParameterKey = partList[0];
        param.mSymbolicName = partList[0];

        if (partList.size() > 1)
        {
          param.mTimestepSizeInMinutes = 60;
          param.mTimestepsBefore = (timePeriodToSeconds(partList[1].c_str()) / 3600);
        }

        if (partList.size() > 2)
        {
          param.mTimestepSizeInMinutes = 60;
          param.mTimestepsAfter = (timePeriodToSeconds(partList[2].c_str()) / 3600);
        }

        return;
      }
    }

    param.mParam = param.mOrigParam;
    param.mParameterKey = param.mOrigParam;
    param.mSymbolicName = param.mOrigParam;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}


}  // namespace QueryServer
}  // namespace SmartMet

