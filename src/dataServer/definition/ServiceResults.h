#pragma once

#include <string>

namespace SmartMet
{
namespace DataServer
{

// ====================================================================================
/*! \brief Return/error codes for DataServer service methods.
 *
 *  Every DataServer::ServiceInterface method returns one of these values.
 *  Non-negative values indicate success; negative values indicate errors. */
// ====================================================================================

enum Result
{
  OK                                  =  0,   //!< Operation completed successfully.
  NOT_IMPLEMENTED                     = -1,   //!< Method is not implemented by this backend.
  DATA_NOT_FOUND                      = -2,   //!< Requested data was not found.
  UNEXPECTED_EXCEPTION                = -3,   //!< An unexpected C++ exception was caught.
  INVALID_SESSION                     = -10,  //!< The supplied session identifier is invalid.
  SERVICE_DISABLED                    = -20,  //!< The service has been administratively disabled.
  FILE_NOT_FOUND                      = -2000, //!< The grid file identified by fileId was not found.
  MESSAGE_NOT_FOUND                   = -2010, //!< The message index does not exist in the file.
  UNKNOW_COORDINATE_TYPE              = -2020, //!< The coordinate type is not recognised.
  INVALID_NUMBER_OF_COORDINATES       = -2021, //!< The coordinate list has an unexpected size.
  DATA_SETS_NOT_COMPATIBLE            = -2022, //!< Two grid messages have incompatible geometry.
  INVALID_GEOMETRY_ID                 = -2023, //!< The geometry identifier is invalid.
  GEOMETRY_NOT_FOUND                  = -2024, //!< The geometry was not found in the registry.
  INVALID_DIMENSIONS                  = -2025, //!< Grid dimensions are zero or otherwise invalid.
  UNSUPPORTED_INTERPOLATION_METHOD    = -2030, //!< The requested interpolation method is not supported.
  TOO_MANY_VALUES                     = -2040  //!< The request asks for more values than the configured limit.
};


std::string getResultString(int resultCode);


// The failed data requests of the current thread. A data request fails when the grid file or
// message of a registered content record cannot be read (for example the file is missing from
// the disk), and the reply has no data where data should have been. Such a reply must not be
// cached under a key that does not change when the data becomes readable, unlike a reply
// whose data simply contains missing values. A request processing a reply compares the count
// before and after it. The count increases in the thread that calls the service interface,
// for a remote service too (see QueryServer::Query::Flags::DataServerError).

bool                isDataErrorResult(int resultCode);
unsigned long long  getDataErrorCount();
void                addDataError();


}
}
