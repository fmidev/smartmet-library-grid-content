#include "EventInfoList.h"
#include <macgyver/Exception.h>
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/common/AutoThreadLock.h>
#include <grid-files/common/ShowFunction.h>

#define FUNCTION_TRACE FUNCTION_TRACE_OFF


namespace SmartMet
{
namespace T
{


/*! \brief Default constructor for EventInfoList. */

EventInfoList::EventInfoList()
{
  FUNCTION_TRACE
  try
  {
    mMaxLength = 3000000;
    firstItem = nullptr;
    lastItem = nullptr;
    mLength = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Copy constructor for EventInfoList. */

EventInfoList::EventInfoList(EventInfoList& eventInfoList)
{
  FUNCTION_TRACE
  try
  {
    eventInfoList.lock();
    mMaxLength = eventInfoList.mMaxLength;
    firstItem = nullptr;
    lastItem = nullptr;
    mLength = 0;

    EventInfo *it = eventInfoList.getFirstEvent();
    while (it != nullptr)
    {
      addEventInfo(it->duplicate());
      it = it->nextItem;
    }

    eventInfoList.unlock();
  }
  catch (...)
  {
    eventInfoList.unlock();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Destructor for EventInfoList. */

EventInfoList::~EventInfoList()
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);
    EventInfo *it = firstItem;
    while (it != nullptr)
    {
      EventInfo *eventInfo = it;
      it = it->nextItem;
      delete eventInfo;
    }

    firstItem = nullptr;
    lastItem = nullptr;
    mLength = 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}




/*! \brief Copy assignment operator for EventInfoList. */

EventInfoList& EventInfoList::operator=(EventInfoList& eventInfoList)
{
  FUNCTION_TRACE
  try
  {
    if (&eventInfoList == this)
      return *this;

    clear();

    AutoThreadLock lock(&mThreadLock);
    eventInfoList.lock();

    // The events are linked here: addEventInfo() would lock mThreadLock again
    EventInfo *it = eventInfoList.getFirstEvent();
    while (it != nullptr)
    {
      EventInfo *eventInfo = it->duplicate();
      eventInfo->prevItem = lastItem;
      eventInfo->nextItem = nullptr;
      if (lastItem != nullptr)
        lastItem->nextItem = eventInfo;
      else
        firstItem = eventInfo;
      lastItem = eventInfo;
      mLength++;
      it = it->nextItem;
    }

    eventInfoList.unlock();
    return *this;
  }
  catch (...)
  {
    eventInfoList.unlock();
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Return the oldest event in the list. */

EventInfo* EventInfoList::getFirstEvent()
{
  FUNCTION_TRACE
  try
  {
    return firstItem;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Return the newest event in the list. */

EventInfo* EventInfoList::getLastEvent()
{
  FUNCTION_TRACE
  try
  {
    return lastItem;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Append an event to the end of the list. */

void EventInfoList::addEventInfo(EventInfo *dataEventInfo)
{
  FUNCTION_TRACE
  try
  {
    while (mLength > mMaxLength)
      deleteFirstEvent();

    AutoThreadLock lock(&mThreadLock);

    if (lastItem != nullptr)
    {
      lastItem->nextItem = dataEventInfo;
      dataEventInfo->prevItem = lastItem;
      dataEventInfo->nextItem = nullptr;
      lastItem = dataEventInfo;
    }
    else
    {
      firstItem = dataEventInfo;
      lastItem = dataEventInfo;
      dataEventInfo->prevItem = nullptr;
      dataEventInfo->nextItem = nullptr;
    }
    mLength++;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Insert an event at the beginning of the list. */

void EventInfoList::addEventInfoToBegin(EventInfo *dataEventInfo)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (firstItem != nullptr)
    {
      firstItem->prevItem = dataEventInfo;
      dataEventInfo->nextItem = firstItem;
      dataEventInfo->prevItem = nullptr;
      firstItem = dataEventInfo;
    }
    else
    {
      firstItem = dataEventInfo;
      lastItem = dataEventInfo;
      dataEventInfo->prevItem = nullptr;
      dataEventInfo->nextItem = nullptr;
    }
    mLength++;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Remove the oldest event from the list. */

void EventInfoList::deleteFirstEvent()
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (firstItem != nullptr)
    {
      EventInfo *it = firstItem;
      firstItem = firstItem->nextItem;
      delete it;
      if (firstItem != nullptr)
        firstItem->prevItem = nullptr;
      else
        lastItem = nullptr;

      mLength--;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Remove the newest event from the list. */

void EventInfoList::deleteLastEvent()
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);
    if (lastItem != nullptr)
    {
      EventInfo *it = lastItem;
      lastItem = lastItem->prevItem;
      delete it;
      if (lastItem != nullptr)
        lastItem->nextItem = nullptr;
      else
        firstItem = nullptr;

      mLength--;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Remove all events from the list. */

void EventInfoList::clear()
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);
    EventInfo *it = firstItem;
    while (it != nullptr)
    {
      EventInfo *eventInfo = it;
      it = it->nextItem;
      delete eventInfo;
    }

    firstItem = nullptr;
    lastItem = nullptr;
    mLength = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the number of events currently in the list. */

uint EventInfoList::getLength() const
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





/*! \brief Return the maximum number of events the list will retain. */

uint EventInfoList::getMaxLength() const
{
  FUNCTION_TRACE
  try
  {
    return mMaxLength;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Return the event matching the given event id. */

EventInfo* EventInfoList::getEventInfo(T::EventId  eventId)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    EventInfo *it = lastItem;
    while (it != nullptr)
    {
      if (it->mEventId == eventId)
        return it;

      it = it->prevItem;
    }

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Append a paginated slice of events starting from the given event id. */

void EventInfoList::getEventInfoList(T::EventId startEventId,int maxRecords,T::EventInfoList& eventInfoList)
{
  FUNCTION_TRACE
  try
  {
    eventInfoList.clear();

    AutoThreadLock lock(&mThreadLock);

    if (firstItem == nullptr)
      return;

    EventInfo *it = lastItem;
    while (it != nullptr  &&  it->mEventId > startEventId)
    {
      it = it->prevItem;
    }

    if (it == nullptr)
      it = firstItem;

    while (it != nullptr)
    {
      if (it->mEventId >= startEventId)
      {
        eventInfoList.addEventInfo(it->duplicate());
        if (eventInfoList.getLength() == (uint)maxRecords)
          return;
      }

      it = it->nextItem;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Set the maximum number of events the list will retain. */

void EventInfoList::setMaxLength(uint maxLength)
{
  FUNCTION_TRACE
  try
  {
    mMaxLength = maxLength;
    while (mLength > mMaxLength)
    {
      deleteFirstEvent();
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Acquire the internal mutex protecting the list. */

void EventInfoList::lock()
{
  FUNCTION_TRACE
  try
  {
    return mThreadLock.lock();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Release the internal mutex protecting the list. */

void EventInfoList::unlock()
{
  FUNCTION_TRACE
  try
  {
    return mThreadLock.unlock();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Write the list contents to the named file. */

void EventInfoList::writeToFile(const std::string& filename)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    FILE *file = fopen(filename.c_str(),"we");
    if (file == nullptr)
    {
      Fmi::Exception exception(BCP,"Cannot create the file!");
      exception.addParameter("Filename",filename);
      throw exception;
    }

    EventInfo *it = firstItem;
    while (it != nullptr)
    {
      fprintf(file,"%s\n",it->getCsv().c_str());
      it = it->nextItem;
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

void EventInfoList::print(std::ostream& stream,uint level,uint optionFlags)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);
    stream << space(level) << "EventInfoList\n";
    EventInfo *it = firstItem;
    while (it != nullptr)
    {
      it->print(stream,level+1,optionFlags);
      it = it->nextItem;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




}
}
