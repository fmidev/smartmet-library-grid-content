// Tests for the user management service (UserManagement::ServiceImplementation).

#define BOOST_TEST_MODULE UserManagementTest
#include <boost/test/included/unit_test.hpp>
#include <grid-files/grid/Typedefs.h>
#include <string>
#include "userManagement/definition/ServiceResults.h"
#include "userManagement/definition/UserInfo.h"
#include "userManagement/implementation/ServiceImplementation.h"

using namespace SmartMet;

BOOST_AUTO_TEST_CASE(user_info_is_found_by_the_requested_id)
{
  UserManagement::ServiceImplementation service;

  for (uint id : {0U, 5U})
  {
    UserManagement::UserInfo user;
    user.setUserId(id);
    user.setUsername(("user" + std::to_string(id)).c_str());
    BOOST_TEST_REQUIRE(service.addUser(0, user) == 0);
  }

  UserManagement::UserInfo info;
  BOOST_TEST_REQUIRE(service.getUserInfo(0, 5, info) == 0);
  BOOST_TEST(info.getUserId() == 5U);
  BOOST_TEST(std::string(info.getUsername()) == "user5");

  UserManagement::UserInfo info0;
  BOOST_TEST_REQUIRE(service.getUserInfo(0, 0, info0) == 0);
  BOOST_TEST(std::string(info0.getUsername()) == "user0");

  // The id in the result object does not matter
  UserManagement::UserInfo none;
  none.setUserId(5);
  BOOST_TEST(service.getUserInfo(0, 7, none) == UserManagement::Result::DATA_NOT_FOUND);
}
