// Tests for the Lua function files (Lua::LuaFile): loading, calling and reloading.

#define BOOST_TEST_MODULE LuaFileTest
#include <boost/test/included/unit_test.hpp>
#include <grid-files/grid/Typedefs.h>
#include <macgyver/Exception.h>
#include <fstream>
#include <string>
#include <vector>
#include <ctime>
#include <utime.h>
#include "TestCommon.h"
#include "lua/LuaFile.h"

using namespace SmartMet;
using namespace GridTest;

namespace
{
const char *const LUA_FUNCTIONS =
    "function TWICE(numOfParams,params)\n"
    "  return 2*params[1],'OK'\n"
    "end\n"
    "function getFunctionNames(type)\n"
    "  if (type == 1) then return 'TWICE' end\n"
    "  return ''\n"
    "end\n";

// Rewrite a file and give it a modification time the given number of seconds in the past

void rewrite(const std::string &filename, const std::string &contents, int secondsAgo)
{
  std::ofstream out(filename, std::ios::trunc);
  out << contents;
  out.close();

  struct utimbuf times = {};
  times.actime = time(nullptr) - secondsAgo;
  times.modtime = times.actime;
  BOOST_TEST_REQUIRE(utime(filename.c_str(), &times) == 0);
}
}  // namespace

BOOST_AUTO_TEST_CASE(reload_of_a_changed_file)
{
  TempFile file("", "lua");
  rewrite(file.name(), LUA_FUNCTIONS, 100);

  Lua::LuaFile lua(file.name());
  lua.init();

  std::vector<double> params = {21};
  BOOST_TEST(lua.executeFunctionCall1("TWICE", params) == 42.0);
  BOOST_TEST(lua.checkUpdates() == false);

  std::string changed = LUA_FUNCTIONS;
  changed.replace(changed.find("2*"), 2, "3*");
  rewrite(file.name(), changed, 50);

  BOOST_TEST(lua.checkUpdates() == true);
  BOOST_TEST(lua.executeFunctionCall1("TWICE", params) == 63.0);
}

BOOST_AUTO_TEST_CASE(failed_reload_keeps_the_old_functions)
{
  TempFile file("", "lua");
  rewrite(file.name(), LUA_FUNCTIONS, 100);

  Lua::LuaFile lua(file.name());
  lua.init();

  std::vector<double> params = {21};
  BOOST_TEST(lua.executeFunctionCall1("TWICE", params) == 42.0);

  // The file is saved with a syntax error: the reload fails...
  rewrite(file.name(), "x = (\n", 50);
  BOOST_CHECK_THROW(lua.checkUpdates(), Fmi::Exception);

  // ...and the functions loaded earlier must still work, in every state of the pool
  BOOST_TEST(lua.executeFunctionCall1("TWICE", params) == 42.0);

  UInt64 keys[NUM_OF_LUA_HANDLES] = {};
  for (auto &key : keys)
    BOOST_TEST(lua.getLuaState(key) != nullptr);
  for (auto key : keys)
    lua.releaseLuaState(key);

  // A corrected file is loaded at the next check
  rewrite(file.name(), LUA_FUNCTIONS, 20);
  BOOST_TEST(lua.checkUpdates() == true);
  BOOST_TEST(lua.executeFunctionCall1("TWICE", params) == 42.0);
}
