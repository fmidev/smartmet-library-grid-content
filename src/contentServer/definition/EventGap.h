#pragma once

#include "EventInfoList.h"
#include <ctime>

namespace SmartMet
{
namespace ContentServer
{

/*! \brief The state of a gap in the event ids of a content source, see checkEventGap. */

struct EventGapState
{
  T::EventId  mMissingEventId = 0;   //!< The first missing event id, zero when there is no gap.
  time_t      mSince = 0;            //!< When the gap was first seen.
};


/*! \brief What to do after checkEventGap. */

enum class EventGapAction
{
  Process,   //!< Process the events left in the list (all of them, or the ones before a gap).
  Reload     //!< The missing events cannot be applied anymore: reload everything.
};


/*! \brief Check the event ids of a list fetched from a content source starting from the last
           processed event id (inclusive), and leave in the list only the events that can be
           processed now.

    The event ids of a content source are consecutive, but the events are not always visible in
    the order of their ids: Redis increments the event counter and adds the event with separate
    commands, so with several writers event N+1 can be read before N, and PostgreSQL commits
    concurrent transactions out of order. A rolled-back PostgreSQL transaction or a failed Redis
    command leaves a permanent gap. Events after a gap must never be applied before the missing
    ones (a deleted generation must be deleted before a corrected one with the same file names is
    added), so only the events before a gap are left in the list, and the caller tries again
    later. If the missing events are still missing after waitTime seconds, or if they can no
    longer appear because the source does not have even the last processed event anymore (its
    retained window was truncated past it, or it was emptied), everything must be reloaded.

    A last event id of zero means that the source had no events when the data was loaded: all of
    its events are new, and there is no gap.

    \param eventInfoList  The events from lastEventId (inclusive), in id order.
    \param lastEventId    The last processed event id.
    \param state          The gap state of the source, kept by the caller.
    \param waitTime       Seconds to wait for missing events before a reload.
    \param now            The current time.
*/

inline EventGapAction checkEventGap(T::EventInfoList& eventInfoList,T::EventId lastEventId,EventGapState& state,time_t waitTime,time_t now)
{
  T::EventInfo *first = eventInfoList.getFirstEvent();
  const bool lastEventRetained = (first != nullptr  &&  first->mEventId <= lastEventId);

  // The events already processed
  while (eventInfoList.getFirstEvent() != nullptr  &&  eventInfoList.getFirstEvent()->mEventId <= lastEventId)
    eventInfoList.deleteFirstEvent();

  first = eventInfoList.getFirstEvent();
  if (first == nullptr)
  {
    // Nothing new is visible yet. A gap seen earlier stays until its events arrive.
    if (state.mMissingEventId > 0  &&  (now - state.mSince) >= waitTime)
      return EventGapAction::Reload;
    return EventGapAction::Process;
  }

  // The first missing id, if any
  T::EventId missing = 0;
  if (lastEventId > 0  &&  first->mEventId != lastEventId + 1)
  {
    if (!lastEventRetained)
      return EventGapAction::Reload;
    missing = lastEventId + 1;
  }
  else
  {
    for (T::EventInfo *it = first; it->nextItem != nullptr; it = it->nextItem)
    {
      if (it->nextItem->mEventId != it->mEventId + 1)
      {
        missing = it->mEventId + 1;
        break;
      }
    }
  }

  if (missing == 0)
  {
    state = EventGapState();
    return EventGapAction::Process;
  }

  // Only the events before the gap
  while (eventInfoList.getLastEvent() != nullptr  &&  eventInfoList.getLastEvent()->mEventId >= missing)
    eventInfoList.deleteLastEvent();

  if (state.mMissingEventId != missing)
  {
    state.mMissingEventId = missing;
    state.mSince = now;
  }
  else
  if ((now - state.mSince) >= waitTime)
  {
    return EventGapAction::Reload;
  }

  return EventGapAction::Process;
}

}  // namespace ContentServer
}  // namespace SmartMet
