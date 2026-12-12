#include "GeometrySummary.h"

#include <macgyver/Exception.h>
#include <macgyver/Hash.h>

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>



namespace SmartMet
{
namespace T
{

namespace
{

struct GenerationTotals
{
  time_t       startTime = 0;
  time_t       endTime = 0;
  std::size_t  hash = 0;
};

/*! \brief The contents of a level type while a summary is built: one content of each forecast
           time and parameter, whose strings are taken only once. */

using ParamNameKey = std::pair<FmiParamId,uint>;  // FMI parameter id and the string factory id of its name

struct LevelContents
{
  std::map<time_t,const ContentInfo*>       times;
  std::map<ParamNameKey,const ContentInfo*> params;  // The contents of an FMI id may have different names
  std::set<ParamLevel>                      levels;
};

struct GeometryTotals
{
  std::size_t                             hash = 0;
  bool                                    rebuild = false;
  std::map<ParamLevelId,LevelContents>    levels;      // The contents of a summary built again
};

struct KeyHash
{
  std::size_t operator()(const GeometrySummaryKey& key) const
  {
    std::size_t hash = std::hash<GenerationId>()(key.first);
    Fmi::hash_merge(hash,key.second);
    return hash;
  }
};

using GeometryTotalsMap = std::unordered_map<GeometrySummaryKey,GeometryTotals,KeyHash>;



/*! \brief Merge a value into a geometry hash. The hash is only compared with the earlier hashes of the same
           process, and an inline mix is much faster than Fmi::hash_merge for the hundreds of millions of values. */

inline void mix(std::size_t& hash,std::uint64_t value)
{
  value *= 0x9e3779b97f4a7c15ULL;
  value ^= (value >> 32);
  hash ^= value + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
}



bool isLive(const ContentInfo *info)
{
  return info != nullptr  &&  (info->mFlags & ContentInfo::Flags::DeletedContent) == 0;
}



/*! \brief The parameter key as getContentParamKeyList... gives it for T::ParamKeyTypeValue::FMI_NAME (empty if none). */

std::string fmiParameterKey(const ContentInfo& info)
{
  const char *name = info.getFmiParameterName();
  if (name != nullptr  &&  name[0] != '\0')
    return name;
  if (info.mFmiParameterId > 0)
    return "FMI-" + std::to_string(info.mFmiParameterId);
  return std::string();
}



/*! \brief Find the totals of the geometry of a content. The contents of a generation are consecutive and
           have only a few geometries, which are remembered until the generation changes. */

class TotalsFinder
{
  public:
    explicit TotalsFinder(GeometryTotalsMap& map) : mMap(map) {}

    GeometryTotals& get(const ContentInfo& info)
    {
      if (info.mGenerationId != mGenerationId  ||  mGeometries.empty())
      {
        mGenerationId = info.mGenerationId;
        mGeometries.clear();
      }

      for (const auto& geom : mGeometries)
      {
        if (geom.first == info.mGeometryId)
          return *geom.second;
      }

      // References to the elements of an unordered_map stay valid when it grows
      GeometryTotals *totals = &mMap[GeometrySummaryKey(info.mGenerationId,info.mGeometryId)];
      mGeometries.emplace_back(info.mGeometryId,totals);
      return *totals;
    }

  private:
    GeometryTotalsMap&                                 mMap;
    GenerationId                                       mGenerationId = 0;
    std::vector<std::pair<GeometryId,GeometryTotals*>> mGeometries;
};



/*! \brief Build the summary of a geometry from the contents collected for it. */

std::shared_ptr<GeometrySummary> buildSummary(std::size_t hash,const std::map<ParamLevelId,LevelContents>& levels)
{
  auto summary = std::make_shared<GeometrySummary>();
  summary->mHash = hash;

  for (const auto& level : levels)
  {
    LevelSummary& target = summary->mLevels[level.first];

    for (const auto& time : level.second.times)
      target.mTimes.insert(time.second->getForecastTime());

    for (const auto& param : level.second.params)
    {
      std::string key = fmiParameterKey(*param.second);
      if (!key.empty())
        target.mParamKeys.insert(std::move(key));
    }

    target.mLevels = level.second.levels;

    summary->mTimes.insert(target.mTimes.begin(),target.mTimes.end());
    summary->mParamKeys.insert(target.mParamKeys.begin(),target.mParamKeys.end());
  }

  return summary;
}



/*! \brief Build the summaries of the geometries (and the totals of the generations if the generation
           list is given). See updateGenerationContentInfo. */

GeometrySummaryMap_sptr buildSummaries(const ContentInfoList& contentList,
                                       GenerationInfoList* generationList,
                                       const GeometrySummaryMap* previous,
                                       const std::atomic<bool>* stop)
{
  auto stopped = [stop]() { return stop != nullptr  &&  *stop; };

  // Pass 1: the time ranges and hashes of the generations (merged in the same order as
  // ContentInfoList::getForecastTimeRangeByGenerationId does) and the hashes of the geometries.
  // A parameter name is hashed by its string factory id, which is the same for the same name.

  std::unordered_map<GenerationId,GenerationTotals> generations;
  GeometryTotalsMap geometries;
  TotalsFinder finder(geometries);
  GenerationTotals *gen = nullptr;
  GenerationId genId = 0;

  const uint len = contentList.getLength();
  for (uint t=0; t<len; t++)
  {
    if ((t & 0xFFFF) == 0  &&  stopped())
      return nullptr;

    const ContentInfo *info = contentList.getContentInfoByIndex(t);
    if (!isLive(info))
      continue;

    if (generationList != nullptr)
    {
      // The contents of a generation are consecutive
      if (gen == nullptr  ||  info->mGenerationId != genId)
      {
        genId = info->mGenerationId;
        gen = &generations[genId];
      }

      Fmi::hash_merge(gen->hash,info->mFileId);
      Fmi::hash_merge(gen->hash,info->mMessageIndex);
      if (gen->startTime == 0  ||  info->mForecastTimeUTC < gen->startTime)
        gen->startTime = info->mForecastTimeUTC;
      if (gen->endTime == 0  ||  info->mForecastTimeUTC > gen->endTime)
        gen->endTime = info->mForecastTimeUTC;
    }

    GeometryTotals& geom = finder.get(*info);
    mix(geom.hash,info->mFileId);
    mix(geom.hash,info->mMessageIndex);
    mix(geom.hash,static_cast<std::uint64_t>(info->mForecastTimeUTC));
    mix(geom.hash,info->mFmiParameterId);
    mix(geom.hash,info->getFmiParameterNameId());
    mix(geom.hash,static_cast<std::uint64_t>(info->mFmiParameterLevelId));
    mix(geom.hash,static_cast<std::uint64_t>(info->mParameterLevel));
  }

  if (generationList != nullptr)
  {
    const uint glen = generationList->getLength();
    for (uint g=0; g<glen; g++)
    {
      GenerationInfo *ginfo = generationList->getGenerationInfoByIndex(g);
      if (ginfo == nullptr)
        continue;

      auto it = generations.find(ginfo->mGenerationId);
      if (it != generations.end())
      {
        ginfo->mContentStartTime = it->second.startTime;
        ginfo->mContentEndTime = it->second.endTime;
        ginfo->mContentHash = it->second.hash;
      }
      else
      {
        ginfo->mContentStartTime = 0;
        ginfo->mContentEndTime = 0;
        ginfo->mContentHash = 0;
      }
    }
  }

  // The summaries whose hash has not changed are taken from the previous summaries

  auto result = std::make_shared<GeometrySummaryMap>();
  std::unordered_set<GenerationId> rebuiltGenerations;

  for (auto& item : geometries)
  {
    if (previous != nullptr)
    {
      auto old = previous->find(item.first);
      if (old != previous->end()  &&  old->second  &&  old->second->mHash == item.second.hash)
      {
        result->emplace(item.first,old->second);
        continue;
      }
    }
    item.second.rebuild = true;
    rebuiltGenerations.insert(item.first.first);
  }

  if (rebuiltGenerations.empty())
    return result;

  // Pass 2: the contents of the summaries built again

  TotalsFinder finder2(geometries);
  bool rebuiltGeneration = false;
  bool first = true;
  genId = 0;

  for (uint t=0; t<len; t++)
  {
    if ((t & 0xFFFF) == 0  &&  stopped())
      return nullptr;

    const ContentInfo *info = contentList.getContentInfoByIndex(t);
    if (!isLive(info))
      continue;

    if (first  ||  info->mGenerationId != genId)
    {
      first = false;
      genId = info->mGenerationId;
      rebuiltGeneration = (rebuiltGenerations.find(genId) != rebuiltGenerations.end());
    }

    if (!rebuiltGeneration)
      continue;

    GeometryTotals& geom = finder2.get(*info);
    if (!geom.rebuild)
      continue;

    LevelContents& level = geom.levels[info->mFmiParameterLevelId];
    level.times.emplace(info->mForecastTimeUTC,info);
    level.levels.insert(info->mParameterLevel);
    level.params.emplace(ParamNameKey(info->mFmiParameterId,info->getFmiParameterNameId()),info);
  }

  for (auto& item : geometries)
  {
    if (item.second.rebuild)
    {
      result->emplace(item.first,buildSummary(item.second.hash,item.second.levels));
      item.second.levels.clear();
    }
  }

  return result;
}

}  // namespace



bool LevelSummary::operator==(const LevelSummary& other) const
{
  return mTimes == other.mTimes  &&  mParamKeys == other.mParamKeys  &&  mLevels == other.mLevels;
}



bool GeometrySummary::operator==(const GeometrySummary& other) const
{
  return mHash == other.mHash  &&  mLevels == other.mLevels  &&  mTimes == other.mTimes  &&  mParamKeys == other.mParamKeys;
}



GeometrySummaryMap_sptr updateGenerationContentInfo(const ContentInfoList& contentList,
                                                    GenerationInfoList& generationList,
                                                    const GeometrySummaryMap* previous,
                                                    const std::atomic<bool>* stop)
{
  try
  {
    return buildSummaries(contentList,&generationList,previous,stop);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



GeometrySummaryMap_sptr updateGeometrySummaries(const ContentInfoList& contentList,
                                                const GeometrySummaryMap* previous,
                                                const std::atomic<bool>* stop)
{
  try
  {
    return buildSummaries(contentList,nullptr,previous,stop);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}

}  // namespace T
}  // namespace SmartMet
