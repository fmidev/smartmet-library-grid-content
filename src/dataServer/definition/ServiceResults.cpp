#include "ServiceResults.h"
#include <macgyver/Exception.h>
#include <macgyver/StringConversion.h>


namespace SmartMet
{
namespace DataServer
{


/*! \brief Returns a human-readable description for the given service result code. */

std::string getResultString(int resultCode)
{
  try
  {
    switch ((Result)resultCode)
    {
      case Result::OK:
        return std::string("Service call was successful!");

      case Result::NOT_IMPLEMENTED:
        return std::string("Service not implemented!");

      case Result::DATA_NOT_FOUND:
        return std::string("Requested data not found!");

      case INVALID_SESSION:
        return std::string("Invalid session!");

      case Result::SERVICE_DISABLED:
        return std::string("Service disabled!");

      case Result::UNEXPECTED_EXCEPTION:
        return std::string("Unexpected exception!");

      case Result::FILE_NOT_FOUND:
        return std::string("File not found!");

      case Result::MESSAGE_NOT_FOUND:
        return std::string("Message not found!");

      case Result::UNKNOW_COORDINATE_TYPE:
        return std::string("Unknown coordinate type!");

      case Result::INVALID_NUMBER_OF_COORDINATES:
        return std::string("Invalid number of coordinates!");

      case Result::DATA_SETS_NOT_COMPATIBLE:
        return std::string("Data sets are not compatible!");

      case Result::INVALID_GEOMETRY_ID:
        return std::string("Invalid geometry id!");

      case Result::GEOMETRY_NOT_FOUND:
        return std::string("Geometry not found!");

      case Result::INVALID_DIMENSIONS:
        return std::string("Invalid dimensions!");

      case Result::UNSUPPORTED_INTERPOLATION_METHOD:
        return std::string("Unsupported or unknown interpolation method!");

      case Result::TOO_MANY_VALUES:
        return std::string("Too many values requested (columns x rows above the configured limit)!");
    }

    return std::string("Unknown result code : ") + Fmi::to_string(resultCode);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Returns true if the result code means that the data of a registered content could
           not be read, as opposed to an invalid request. */

bool isDataErrorResult(int resultCode)
{
  switch (resultCode)
  {
    case Result::DATA_NOT_FOUND:
    case Result::UNEXPECTED_EXCEPTION:
    case Result::SERVICE_DISABLED:
    case Result::FILE_NOT_FOUND:
    case Result::MESSAGE_NOT_FOUND:
      return true;
    default:
      return false;
  }
}



namespace
{
thread_local unsigned long long dataErrorCount = 0;
}



/*! \brief Returns the number of failed data requests in the current thread. */

unsigned long long getDataErrorCount()
{
  return dataErrorCount;
}



/*! \brief Counts a failed data request of the current thread. */

void addDataError()
{
  dataErrorCount++;
}



}
}
