#pragma once

#include "ContentInfoList.h"
#include "GenerationInfoList.h"

#include <grid-files/grid/Typedefs.h>
#include <atomic>
#include <cstddef>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>



namespace SmartMet
{
namespace T
{

// ====================================================================================
/*! \brief The content of one FMI level type of a generation geometry. */
// ====================================================================================

class LevelSummary
{
  public:
    std::set<std::string>  mTimes;      //!< Forecast times (YYYYMMDDTHHMMSS).
    std::set<std::string>  mParamKeys;  //!< FMI parameter names ("FMI-<id>" if the name is not known).
    std::set<ParamLevel>   mLevels;     //!< Level values.

    bool operator==(const LevelSummary& other) const;
};



// ====================================================================================
/*! \brief The content of a generation geometry, as the metadata requests need it.
 *
 *  The summaries are built by the content caches (CacheImplementation, MergeImplementation)
 *  when they update their search structures, from the same contents the requests are
 *  answered from. The hash changes with the contents: a summary whose hash has not changed
 *  is taken from the previous search structure instead of being built again. */
// ====================================================================================

class GeometrySummary
{
  public:
    std::size_t                         mHash = 0;     //!< Hash of the contents (file, message, forecast time, parameter id and name, level).
    std::map<ParamLevelId,LevelSummary> mLevels;       //!< The content by FMI level type.
    std::set<std::string>               mTimes;        //!< Forecast times of all level types.
    std::set<std::string>               mParamKeys;    //!< FMI parameter names of all level types.

    bool operator==(const GeometrySummary& other) const;
};

using GeometrySummary_sptr = std::shared_ptr<const GeometrySummary>;          //!< Shared, immutable summary.
using GeometrySummaryKey = std::pair<GenerationId,GeometryId>;                //!< Generation id and geometry id.
using GeometrySummaryMap = std::map<GeometrySummaryKey,GeometrySummary_sptr>;  //!< Summaries of the geometries with contents.
using GeometrySummaryMap_sptr = std::shared_ptr<const GeometrySummaryMap>;    //!< Shared, immutable summaries.



/*! \brief Update the content time ranges and content hashes of the generations and build the
           summaries of their geometries in one pass over the contents.

    The contents must be sorted by producer and generation (the second content list of a
    search structure). The generation hashes are the same as getForecastTimeRangeByGenerationId
    gives. The summaries of the geometries whose hash is the same as in the previous summaries
    are shared with them. Returns nullptr if the stop flag was set during the update. */

GeometrySummaryMap_sptr updateGenerationContentInfo(const ContentInfoList& contentList,
                                                    GenerationInfoList& generationList,
                                                    const GeometrySummaryMap* previous,
                                                    const std::atomic<bool>* stop = nullptr);



/*! \brief Build the summaries of the geometries again as updateGenerationContentInfo does, without
           changing the generations. Used when contents have been marked deleted after the summaries
           were built. Returns nullptr if the stop flag was set during the update. */

GeometrySummaryMap_sptr updateGeometrySummaries(const ContentInfoList& contentList,
                                                const GeometrySummaryMap* previous,
                                                const std::atomic<bool>* stop = nullptr);

}  // namespace T
}  // namespace SmartMet
