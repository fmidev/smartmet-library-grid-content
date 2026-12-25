// End-to-end tests of the query server on an in-process grid data stack (see QueryHarness.h).
//
// The expected values are read from the GRIB file with grid-files directly, so the tests check
// the query server layers on top of it: producer and parameter mapping, content searches, the
// data server, time interpolation, functions and the Query interface used by the grid engine.

#define BOOST_TEST_MODULE QueryServerTest
#include <boost/test/included/unit_test.hpp>
#include <grid-files/common/GeneralFunctions.h>
#include <grid-files/common/AttributeList.h>
#include <grid-files/common/Typedefs.h>
#include <grid-files/grib2/Properties.h>
#include <grid-files/grid/GridFile.h>
#include <grid-files/grid/GridValue.h>
#include <grid-files/grid/GridValueList.h>
#include <grid-files/grid/Message.h>
#include <grid-files/grid/Typedefs.h>
#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include <memory>
#include <algorithm>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>
#include "QueryHarness.h"
#include "queryServer/definition/Query.h"
#include "queryServer/definition/QueryConfigurator.h"
#include "queryServer/definition/QueryParameter.h"
#include <filesystem>
#include <fstream>
#include <thread>
#include "TestCommon.h"
#include "../src/queryServer/definition/ParameterValues.h"
#include "../src/queryServer/implementation/ServiceImplementation.h"

using namespace SmartMet;
using namespace GridTest;

namespace
{
const std::string PAL = testData("grib/pal/200808050729_pal_skandinavia_pinta.grib");
const std::string PRODUCER = "pal_skandinavia";
const std::string EC = testData("grib/ecpinta/200808041930_ecmwf_eurooppa_pinta.grib");
const std::string ECP = testData("grib/ecpainepinta/200809090714_ecmwf_skandinavia_painepinta240h.grib");
const std::string PRESSURE_PRODUCER = "ecmwf_skandinavia_painepinta";

// Helsinki and a point in Lapland
const double LON1 = 24.94;
const double LAT1 = 60.17;
const double LON2 = 25.72;
const double LAT2 = 66.50;

struct Fixture
{
  std::unique_ptr<GridWorld> world;
  GRID::GridFile file;

  Fixture()
  {
    requireFixture(CONFIG);
    requireFixture(PAL);
    world = std::make_unique<GridWorld>();
    world->addProducer(PRODUCER, "20080805T050000", {PAL});
    world->start();
    file.read(PAL);
  }

  // The message of the given parameter and forecast time, read directly
  GRID::Message *message(const std::string &param, const std::string &time)
  {
    for (uint i = 0; i < file.getNumberOfMessages(); i++)
    {
      GRID::Message *m = file.getMessageByIndex(i);
      if (m->getFmiParameterName() == param && m->getForecastTime() == time)
        return m;
    }
    BOOST_FAIL("no message " << param << " " << time);
    return nullptr;
  }

  double direct(const std::string &param, const std::string &time, double lat, double lon, short interpolation)
  {
    return message(param, time)->getGridValueByLatLonCoordinate(lat, lon, interpolation);
  }

  double query(const std::string &param,
               const std::string &time,
               double lat,
               double lon,
               short area = T::AreaInterpolationMethod::Linear,
               short timeInterpolation = T::TimeInterpolationMethod::Linear,
               int *result = nullptr)
  {
    T::ParamValue value = ParamValueMissing;
    int ret = world->queryServer.getParameterValueByPointAndTime(0,
                                                                 PRODUCER,
                                                                 param,
                                                                 T::CoordinateTypeValue::LATLON_COORDINATES,
                                                                 lon,
                                                                 lat,
                                                                 time,
                                                                 area,
                                                                 timeInterpolation,
                                                                 T::LevelInterpolationMethod::Linear,
                                                                 value);
    if (result != nullptr)
      *result = ret;
    return value;
  }
};

bool close(double a, double b, double tol = 1e-3)
{
  return std::fabs(a - b) <= tol * std::max(1.0, std::fabs(b));
}

// The values of a timestep=data query of the parameter at the first point from 05 to 07 UTC
std::vector<double> dataTimeValues(GridWorld &world, const std::string &param)
{
  T::AttributeList attributes;
  attributes.addAttribute("starttime", "20080805T050000");
  attributes.addAttribute("endtime", "20080805T070000");
  attributes.addAttribute("timestep", "data");
  attributes.addAttribute("producer", PRODUCER);
  attributes.addAttribute("param", param);

  QueryServer::Query q;
  QueryServer::QueryConfigurator configurator;
  configurator.configure(q, attributes);
  q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
  T::Coordinate_vec point;
  point.emplace_back(LON1, LAT1);
  q.mAreaCoordinates.push_back(point);
  BOOST_TEST_REQUIRE(world.queryServer.executeQuery(0, q) == 0);

  std::vector<double> values;
  for (const auto &qp : q.mQueryParameterList)
  {
    if (qp.mParam != param)
      continue;
    for (const auto &v : qp.mValueList)
    {
      T::GridValue gv;
      values.push_back(v->mValueList.getGridValueByIndex(0, gv) ? gv.mValue : ParamValueMissing);
    }
  }
  return values;
}

// The value of the parameter at the first point at the given time
double pointValue(GridWorld &world, const std::string &param, const std::string &time)
{
  T::ParamValue value = ParamValueMissing;
  world.queryServer.getParameterValueByPointAndTime(0,
                                                    PRODUCER,
                                                    param,
                                                    T::CoordinateTypeValue::LATLON_COORDINATES,
                                                    LON1,
                                                    LAT1,
                                                    time,
                                                    T::AreaInterpolationMethod::Linear,
                                                    T::TimeInterpolationMethod::Linear,
                                                    T::LevelInterpolationMethod::Linear,
                                                    value);
  return value;
}

// The values of a timestep=data query of the parameter at the first point by their times
std::map<std::string, double> dataTimeSeries(GridWorld &world,
                                             const std::string &param,
                                             const std::string &startTime,
                                             const std::string &endTime)
{
  T::AttributeList attributes;
  attributes.addAttribute("starttime", startTime);
  attributes.addAttribute("endtime", endTime);
  attributes.addAttribute("timestep", "data");
  attributes.addAttribute("producer", PRODUCER);
  attributes.addAttribute("param", param);

  QueryServer::Query q;
  QueryServer::QueryConfigurator configurator;
  configurator.configure(q, attributes);
  q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
  T::Coordinate_vec point;
  point.emplace_back(LON1, LAT1);
  q.mAreaCoordinates.push_back(point);
  BOOST_TEST_REQUIRE(world.queryServer.executeQuery(0, q) == 0);

  std::map<std::string, double> values;
  for (const auto &qp : q.mQueryParameterList)
  {
    if (qp.mParam != param)
      continue;
    for (const auto &v : qp.mValueList)
    {
      T::GridValue gv;
      values[utcTimeFromTimeT(v->mForecastTimeUTC)] =
          (v->mValueList.getGridValueByIndex(0, gv) ? gv.mValue : ParamValueMissing);
    }
  }
  return values;
}

using EnsembleRun = std::pair<std::string, std::vector<std::string>>;

// A world of the ensemble fixtures (ensemble/make_ensemble.sh) with a generation of each analysis time
std::unique_ptr<GridWorld> ensembleRuns(const std::vector<EnsembleRun> &runs)
{
  auto world = std::make_unique<GridWorld>();
  for (const auto &run : runs)
  {
    for (const auto &file : run.second)
      requireFixture(file);
    world->addProducer(PRODUCER, run.first, run.second);
  }
  world->start();
  return world;
}

// A world of the ensemble fixtures as one generation
std::unique_ptr<GridWorld> ensembleWorld(const std::vector<std::string> &files)
{
  return ensembleRuns({{"20080805T050000", files}});
}

// The values of a timestep=data query and the values at the same times agree
void checkDataTimesAgree(GridWorld &world, const std::map<std::string, double> &series, const std::string &param)
{
  for (const auto &[time, value] : series)
    BOOST_TEST(pointValue(world, param, time) == value, time);
}

// A second name for a file (a file can be registered only once), removed when the object goes out of scope
class TempLink
{
 public:
  explicit TempLink(const std::string &file) : itsFile("", "gridlink"), itsName(itsFile.name() + ".grib")
  {
    BOOST_TEST_REQUIRE(symlink(file.c_str(), itsName.c_str()) == 0);
  }
  ~TempLink() { unlink(itsName.c_str()); }
  const std::string &name() const { return itsName; }

 private:
  TempFile itsFile;
  std::string itsName;
};

}  // namespace

// A Query of the temperature of PRODUCER at 05 UTC at the point
QueryServer::Query temperatureQuery(GridWorld &world, double lat, double lon)
{
  T::AttributeList attributes;
  attributes.addAttribute("starttime", "20080805T050000");
  attributes.addAttribute("endtime", "20080805T050000");
  attributes.addAttribute("producer", PRODUCER);
  attributes.addAttribute("param", "Temperature");

  QueryServer::Query q;
  QueryServer::QueryConfigurator configurator;
  configurator.configure(q, attributes);
  q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
  T::Coordinate_vec point;
  point.emplace_back(lon, lat);
  q.mAreaCoordinates.push_back(point);
  BOOST_TEST_REQUIRE(world.queryServer.executeQuery(0, q) == 0);
  return q;
}

// The first value of the first parameter of the query, missing if there is none
double firstValue(QueryServer::Query &q)
{
  for (auto &qp : q.mQueryParameterList)
    for (auto &pv : qp.mValueList)
      if (pv->mValueList.getLength() > 0)
      {
        T::GridValue *v = pv->mValueList.getGridValuePtrByIndex(0);
        if (v != nullptr)
          return v->mValue;
      }
  return ParamValueMissing;
}

BOOST_AUTO_TEST_SUITE(query_server, *fixtures({CONFIG, PAL}))

BOOST_FIXTURE_TEST_CASE(point_values_match_the_grib_file, Fixture)
{
  withFmiErrors(
      [&]
      {
        for (const char *param : {"Temperature", "Pressure", "WindSpeedMS", "Humidity"})
        {
          for (const char *time : {"20080805T050000", "20080805T170000", "20080806T040000"})
          {
            for (auto method : {T::AreaInterpolationMethod::Nearest, T::AreaInterpolationMethod::Linear})
            {
              for (auto [lat, lon] : {std::pair{LAT1, LON1}, std::pair{LAT2, LON2}})
              {
                const double expected = direct(param, time, lat, lon, method);
                const double actual = query(param, time, lat, lon, method);
                BOOST_TEST_CONTEXT(param << " " << time << " method " << method << " at " << lat << "," << lon)
                {
                  BOOST_TEST(expected != ParamValueMissing);
                  BOOST_TEST(close(actual, expected), "query " << actual << ", grib " << expected);
                }
              }
            }
          }
        }
      });
}

BOOST_FIXTURE_TEST_CASE(time_interpolation, Fixture)
{
  withFmiErrors(
      [&]
      {
        const double v1 = direct("Temperature", "20080805T100000", LAT1, LON1, T::AreaInterpolationMethod::Linear);
        const double v2 = direct("Temperature", "20080805T110000", LAT1, LON1, T::AreaInterpolationMethod::Linear);

        // Linear interpolation halfway between the hourly steps
        const double mid = query("Temperature", "20080805T103000", LAT1, LON1);
        BOOST_TEST(close(mid, (v1 + v2) / 2), "interpolated " << mid << ", expected " << (v1 + v2) / 2);

        // Nearest, previous and next
        BOOST_TEST(close(query("Temperature", "20080805T102000", LAT1, LON1, T::AreaInterpolationMethod::Linear,
                               T::TimeInterpolationMethod::Nearest), v1));
        BOOST_TEST(close(query("Temperature", "20080805T104000", LAT1, LON1, T::AreaInterpolationMethod::Linear,
                               T::TimeInterpolationMethod::Nearest), v2));
        BOOST_TEST(close(query("Temperature", "20080805T105900", LAT1, LON1, T::AreaInterpolationMethod::Linear,
                               T::TimeInterpolationMethod::Previous), v1));
        BOOST_TEST(close(query("Temperature", "20080805T100100", LAT1, LON1, T::AreaInterpolationMethod::Linear,
                               T::TimeInterpolationMethod::Next), v2));

        // Outside the data: no value
        const double before = query("Temperature", "20080805T040000", LAT1, LON1);
        BOOST_TEST(before == ParamValueMissing);
      });
}

BOOST_FIXTURE_TEST_CASE(readable_data_does_not_flag_a_data_server_error, Fixture)
{
  withFmiErrors(
      [&]
      {
        // A value, and a point outside the grid without one: the data was read in both
        auto inside = temperatureQuery(*world, LAT1, LON1);
        BOOST_TEST(firstValue(inside) != ParamValueMissing);
        BOOST_TEST((inside.mFlags & QueryServer::Query::Flags::DataServerError) == 0);

        auto outside = temperatureQuery(*world, 0.0, 25.0);
        BOOST_TEST(firstValue(outside) == ParamValueMissing);
        BOOST_TEST((outside.mFlags & QueryServer::Query::Flags::DataServerError) == 0);
      });
}

BOOST_AUTO_TEST_CASE(missing_grid_file_flags_a_data_server_error)
{
  withFmiErrors(
      [&]
      {
        // The file is registered but not on the disk (for example not mounted yet): the value is
        // missing as for a point outside the grid, but the result is flagged as not to be cached
        TempDir tmp("querymissing");
        const std::string name = tmp.name() + "/pal.grib";
        std::filesystem::copy_file(PAL, name);

        GridWorld world;
        world.addProducer(PRODUCER, "20080805T050000", {name});
        std::filesystem::remove(name);
        world.start();

        const auto errors = DataServer::getDataErrorCount();
        auto q = temperatureQuery(world, LAT1, LON1);
        BOOST_TEST(firstValue(q) == ParamValueMissing);
        BOOST_TEST((q.mFlags & QueryServer::Query::Flags::DataServerError) != 0);
        BOOST_TEST(DataServer::getDataErrorCount() > errors);
      });
}

BOOST_FIXTURE_TEST_CASE(points_outside_the_grid_have_no_value, Fixture)
{
  withFmiErrors(
      [&]
      {
        // The equator and the south pole are far outside the Scandinavian grid
        BOOST_TEST(query("Temperature", "20080805T050000", 0.0, 25.0) == ParamValueMissing);
        BOOST_TEST(query("Temperature", "20080805T050000", -89.0, 25.0) == ParamValueMissing);
      });
}

BOOST_FIXTURE_TEST_CASE(unknown_producers_and_parameters, Fixture)
{
  withFmiErrors(
      [&]
      {
        int result = 0;
        const double v = query("NoSuchParameter", "20080805T050000", LAT1, LON1, T::AreaInterpolationMethod::Linear,
                               T::TimeInterpolationMethod::Linear, &result);
        BOOST_TEST((result != 0 || v == ParamValueMissing));

        T::ParamValue value = 0;
        int ret = world->queryServer.getParameterValueByPointAndTime(
            0, "no_such_producer", "Temperature", T::CoordinateTypeValue::LATLON_COORDINATES, LON1, LAT1,
            "20080805T050000", 1, 1, 1, value);
        BOOST_TEST((ret != 0 || value == ParamValueMissing));
      });
}

BOOST_FIXTURE_TEST_CASE(execute_query_time_series, Fixture)
{
  // The Query interface used by the grid engine: a point time series over the whole data
  withFmiErrors(
      [&]
      {
        T::AttributeList attributes;
        attributes.addAttribute("starttime", "20080805T050000");
        attributes.addAttribute("endtime", "20080806T040000");
        attributes.addAttribute("timestep", "data");
        attributes.addAttribute("producer", PRODUCER);
        attributes.addAttribute("param", "Temperature");
        attributes.addAttribute("areaInterpolationMethod", "1");

        QueryServer::Query q;
        QueryServer::QueryConfigurator configurator;
        configurator.configure(q, attributes);
        q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
        T::Coordinate_vec point;
        point.emplace_back(LON1, LAT1);
        q.mAreaCoordinates.push_back(point);

        BOOST_TEST_REQUIRE(world->queryServer.executeQuery(0, q) == 0);
        BOOST_TEST_REQUIRE(q.mQueryParameterList.size() == 1U);
        const auto &values = q.mQueryParameterList[0].mValueList;
        BOOST_TEST_REQUIRE(values.size() == 24U);

        for (const auto &pv : values)
        {
          BOOST_TEST_REQUIRE(pv->mValueList.getLength() == 1U);
          T::GridValue gv;
          pv->mValueList.getGridValueByIndex(0, gv);
          const std::string time = utcTimeFromTimeT(pv->mForecastTimeUTC);
          const double expected = direct("Temperature", time, LAT1, LON1, T::AreaInterpolationMethod::Linear);
          BOOST_TEST_CONTEXT(time) { BOOST_TEST(close(gv.mValue, expected), "query " << gv.mValue << ", grib " << expected); }
        }
      });
}

BOOST_FIXTURE_TEST_CASE(execute_query_areas, Fixture)
{
  // The Query interface with the area location types the timeseries plugin uses for bbox, wkt
  // and radius: every grid point inside the area, the values those of the GRIB file
  withFmiErrors(
      [&]
      {
        const std::string time = "20080805T060000";
        auto run = [&](uchar locationType, const T::Coordinate_vec &coordinates, double radius)
        {
          T::AttributeList attributes;
          attributes.addAttribute("starttime", time);
          attributes.addAttribute("endtime", time);
          attributes.addAttribute("timestep", "data");
          attributes.addAttribute("producer", PRODUCER);
          attributes.addAttribute("param", "Temperature");
          attributes.addAttribute("areaInterpolationMethod", "1");

          QueryServer::Query q;
          QueryServer::QueryConfigurator configurator;
          configurator.configure(q, attributes);
          q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
          q.mAreaCoordinates.push_back(coordinates);
          q.mRadius = radius;
          for (auto &qp : q.mQueryParameterList)
            qp.mLocationType = locationType;

          BOOST_TEST_REQUIRE(world->queryServer.executeQuery(0, q) == 0);
          BOOST_TEST_REQUIRE(q.mQueryParameterList.size() == 1U);
          const auto &values = q.mQueryParameterList[0].mValueList;
          BOOST_TEST_REQUIRE(values.size() == 1U);
          return values[0]->mValueList;
        };

        // A box around Helsinki
        T::Coordinate_vec box;
        box.emplace_back(LON1 - 0.5, LAT1 - 0.25);
        box.emplace_back(LON1 + 0.5, LAT1 - 0.25);
        box.emplace_back(LON1 + 0.5, LAT1 + 0.25);
        box.emplace_back(LON1 - 0.5, LAT1 + 0.25);
        box.emplace_back(LON1 - 0.5, LAT1 - 0.25);

        // A 20 km circle around Helsinki
        T::Coordinate_vec centre;
        centre.emplace_back(LON1, LAT1);

        auto check = [&](const std::string &context)
        {
          for (const auto &[name, list] :
               {std::pair{"polygon", run(QueryServer::QueryParameter::LocationType::Polygon, box, 0)},
                std::pair{"circle", run(QueryServer::QueryParameter::LocationType::Circle, centre, 20)}})
          {
            BOOST_TEST_CONTEXT(context << " " << name)
            {
              BOOST_TEST(list.getLength() > 1U);
              for (uint i = 0; i < list.getLength(); i++)
              {
                T::GridValue gv;
                list.getGridValueByIndex(i, gv);
                BOOST_TEST_REQUIRE(gv.mValue != ParamValueMissing);
                const double expected = direct("Temperature", time, gv.mY, gv.mX, T::AreaInterpolationMethod::Nearest);
                BOOST_TEST(close(gv.mValue, expected), "at " << gv.mY << "," << gv.mX << " query " << gv.mValue << ", grib " << expected);
              }
            }
          }
        };

        check("producers_test.csv");

        // The producer is also concatenated to a nowcast producer on an earlier line of the
        // producer file, like VIRE is to VIRENWC in production
        world = std::make_unique<GridWorld>();
        world->addProducer(PRODUCER, "20080805T050000", {PAL});
        world->start("nowcast:5900;" + PRODUCER + ":5900\n" + PRODUCER + ":5900\n");
        check("concatenated");

        // The producer is continued with another geometry which has no data (yet), like
        // VIRE:1110;VIRE:1125. The other geometry is not concatenated to an area, but the
        // producer itself is used.
        world = std::make_unique<GridWorld>();
        world->addProducer(PRODUCER, "20080805T050000", {PAL});
        world->start(PRODUCER + ":5900;" + PRODUCER + ":5908\n" + PRODUCER + ":5908\n");
        check("continued with another geometry");
      });
}

BOOST_AUTO_TEST_CASE(concatenated_producer_continues_on_the_query_time_steps)
{
  // A nowcast (05-07 UTC, value 9) continued with the forecast (hourly from 05 UTC): a time
  // range query with a three hour time step from 06 UTC continues in the forecast at 09 and 12
  // UTC, on the time steps of the query, not from the first forecast time after the last time
  // found in the nowcast (07 UTC)
  requireFixture(PAL);
  requireFixture("ensemble/deterministic.grib");
  withFmiErrors(
      []
      {
        GridWorld world;
        world.addProducer("nowcast", "20080805T050000", {"ensemble/deterministic.grib"});
        world.addProducer(PRODUCER, "20080805T050000", {PAL});
        world.start("nowcast:5900;" + PRODUCER + ":5900\n" + PRODUCER + ":5900\n");

        T::AttributeList attributes;
        attributes.addAttribute("starttime", "20080805T060000");
        attributes.addAttribute("endtime", "20080805T120000");
        attributes.addAttribute("producer", "nowcast");
        attributes.addAttribute("param", "Temperature");

        QueryServer::Query q;
        QueryServer::QueryConfigurator configurator;
        configurator.configure(q, attributes);
        // A time range search with a fixed time step, as the timeseries plugin makes it
        q.mSearchType = QueryServer::Query::SearchType::TimeRange;
        q.mTimestepSizeInMinutes = 180;
        q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
        T::Coordinate_vec point;
        point.emplace_back(LON1, LAT1);
        q.mAreaCoordinates.push_back(point);
        BOOST_TEST_REQUIRE(world.queryServer.executeQuery(0, q) == 0);

        std::map<std::string, double> series;
        for (const auto &qp : q.mQueryParameterList)
          for (const auto &v : qp.mValueList)
          {
            T::GridValue gv;
            series[utcTimeFromTimeT(v->mForecastTimeUTC)] =
                (v->mValueList.getGridValueByIndex(0, gv) ? gv.mValue : ParamValueMissing);
          }
        std::vector<std::string> times;
        for (const auto &item : series)
          times.push_back(item.first);
        const std::vector<std::string> expected = {"20080805T060000", "20080805T090000", "20080805T120000"};
        BOOST_TEST(times == expected, boost::test_tools::per_element());
        BOOST_TEST(series["20080805T060000"] == 9.0);
        BOOST_TEST(series["20080805T090000"] != 9.0);
      });
}

BOOST_AUTO_TEST_CASE(grid_time_steps_keep_the_run_of_the_first_time_step)
{
  // A query requiring the same analysis time for all values keeps the run of the first time step
  // with values, also when the time steps return grids. The newer run has 05-07 UTC and the older
  // one hourly times from 05 UTC: 08 UTC must not come from the older run when 06 UTC came from
  // the newer one.
  requireFixture(PAL);
  requireFixture("ensemble/deterministic.grib");
  withFmiErrors(
      []
      {
        GridWorld world;
        world.addProducer(PRODUCER, "20080805T040000", {PAL});
        world.addProducer(PRODUCER, "20080805T050000", {"ensemble/deterministic.grib"});
        world.start(PRODUCER + ":5900\n");

        std::map<bool, std::map<std::string, std::string>> runs;
        for (bool grid : {false, true})
        {
          T::AttributeList attributes;
          attributes.addAttribute("timelist", "20080805T060000,20080805T080000");
          attributes.addAttribute("producer", PRODUCER);
          attributes.addAttribute("param", "Temperature");

          QueryServer::Query q;
          QueryServer::QueryConfigurator configurator;
          configurator.configure(q, attributes);
          BOOST_TEST_REQUIRE(q.mQueryParameterList.size() == 1U);
          q.mFlags |= QueryServer::Query::Flags::SameAnalysisTime;
          if (grid)
          {
            q.mQueryParameterList[0].mType = QueryServer::QueryParameter::Type::Vector;
            q.mQueryParameterList[0].mLocationType = QueryServer::QueryParameter::LocationType::Geometry;
            q.mAttributeList.addAttribute("grid.geometryId", "5900");
          }
          else
          {
            q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
            T::Coordinate_vec point;
            point.emplace_back(LON1, LAT1);
            q.mAreaCoordinates.push_back(point);
          }
          BOOST_TEST_REQUIRE(world.queryServer.executeQuery(0, q) == 0);

          for (const auto &values : q.mQueryParameterList[0].mValueList)
            if ((values->mFlags & QueryServer::ParameterValues::Flags::DataAvailable) != 0)
              runs[grid][utcTimeFromTimeT(values->mForecastTimeUTC)] = values->mAnalysisTime;
        }
        for (bool grid : {false, true})
        {
          BOOST_TEST_CONTEXT((grid ? "grid" : "point"))
          {
            std::set<std::string> analysisTimes;
            for (const auto &run : runs[grid])
              analysisTimes.insert(run.second);
            BOOST_TEST(runs[grid].count("20080805T060000") == 1U);
            BOOST_TEST(analysisTimes.size() == 1U);
          }
        }
      });
}

BOOST_AUTO_TEST_CASE(printed_fetch_error_describes_the_request)
{
  // The errors of a parameter fetch are printed and not thrown. The printed error tells which
  // request failed: the parameter, the producers, the location type and coordinates, the times.
  requireFixture(PAL);
  withFmiErrors(
      []
      {
        GridWorld world;
        world.addProducer(PRODUCER, "20080805T050000", {PAL});
        world.start();

        for (bool timeRange : {true, false})
        {
          T::AttributeList attributes;
          if (timeRange)
          {
            attributes.addAttribute("starttime", "20080805T050000");
            attributes.addAttribute("endtime", "20080805T070000");
            attributes.addAttribute("timestep", "data");
          }
          else
            attributes.addAttribute("timelist", "20080805T060000");
          attributes.addAttribute("producer", PRODUCER);
          attributes.addAttribute("param", "Temperature");

          QueryServer::Query q;
          QueryServer::QueryConfigurator configurator;
          configurator.configure(q, attributes);
          BOOST_TEST_REQUIRE(q.mQueryParameterList.size() == 1U);

          // A polygon of two points is refused
          q.mQueryParameterList[0].mLocationType = QueryServer::QueryParameter::LocationType::Polygon;
          q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
          T::Coordinate_vec area;
          area.emplace_back(25.5, 60.25);
          area.emplace_back(26.5, 61.25);
          q.mAreaCoordinates.push_back(area);

          std::ostringstream errors;
          std::streambuf *old = std::cerr.rdbuf(errors.rdbuf());
          int result = world.queryServer.executeQuery(0, q);
          std::cerr.rdbuf(old);
          BOOST_TEST(result == 0);

          const std::string text = errors.str();
          BOOST_TEST_CONTEXT((timeRange ? "time range" : "time steps") << ":\n" << text)
          {
            BOOST_TEST(text.find("at least 3") != std::string::npos);
            BOOST_TEST(text.find("Temperature") != std::string::npos);
            BOOST_TEST(text.find(PRODUCER) != std::string::npos);
            BOOST_TEST(text.find("Polygon") != std::string::npos);
            BOOST_TEST(text.find("[2: 25.5,60.25 26.5,61.25]") != std::string::npos);
            BOOST_TEST(text.find(timeRange ? "TimeRange" : "TimeSteps") != std::string::npos);
          }
        }
      });
}

BOOST_AUTO_TEST_CASE(grid_time_steps_use_the_producers_of_point_time_steps)
{
  // A query of several time steps returning grids uses the same producers for its time steps
  // as the same query for a point: the producer of the first time step is kept (a producer
  // list "nowcast,forecast"), and a concatenated producer continues (nowcast;forecast).
  // The nowcast has 05-07 UTC, the forecast hourly times from 05 UTC.
  requireFixture(PAL);
  requireFixture("ensemble/deterministic.grib");
  withFmiErrors(
      []
      {
        for (bool concatenated : {false, true})
        {
          GridWorld world;
          world.addProducer("nowcast", "20080805T050000", {"ensemble/deterministic.grib"});
          world.addProducer(PRODUCER, "20080805T050000", {PAL});
          if (concatenated)
            world.start("nowcast:5900;" + PRODUCER + ":5900\n" + PRODUCER + ":5900\n");
          else
            world.start("nowcast:5900\n" + PRODUCER + ":5900\n");

          std::map<bool, std::map<std::string, T::ProducerId>> producers;
          for (bool grid : {false, true})
          {
            T::AttributeList attributes;
            attributes.addAttribute("timelist", "20080805T060000,20080805T080000");
            attributes.addAttribute("producer", concatenated ? std::string("nowcast") : "nowcast," + PRODUCER);
            attributes.addAttribute("param", "Temperature");

            QueryServer::Query q;
            QueryServer::QueryConfigurator configurator;
            configurator.configure(q, attributes);
            BOOST_TEST_REQUIRE(q.mQueryParameterList.size() == 1U);
            if (grid)
            {
              q.mQueryParameterList[0].mType = QueryServer::QueryParameter::Type::Vector;
              q.mQueryParameterList[0].mLocationType = QueryServer::QueryParameter::LocationType::Geometry;
              q.mAttributeList.addAttribute("grid.geometryId", "5900");
            }
            else
            {
              q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
              T::Coordinate_vec point;
              point.emplace_back(LON1, LAT1);
              q.mAreaCoordinates.push_back(point);
            }
            BOOST_TEST_REQUIRE(world.queryServer.executeQuery(0, q) == 0);

            for (const auto &values : q.mQueryParameterList[0].mValueList)
              if ((values->mFlags & QueryServer::ParameterValues::Flags::DataAvailable) != 0)
                producers[grid][utcTimeFromTimeT(values->mForecastTimeUTC)] = values->mProducerId;
          }
          BOOST_TEST_CONTEXT("concatenated " << concatenated)
          {
            BOOST_TEST(producers[true] == producers[false]);
            BOOST_TEST(producers[false].count("20080805T060000") == 1U);
          }
        }
      });
}

BOOST_FIXTURE_TEST_CASE(cyclic_producer_concatenation_ends, Fixture)
{
  // Producers concatenated to each other (a configuration error) must not make a query without
  // data loop from one to the other until the maximum processing time
  withFmiErrors(
      [&]
      {
        world = std::make_unique<GridWorld>();
        world->addProducer(PRODUCER, "20080805T050000", {PAL});
        world->start("nowcast:5900;" + PRODUCER + ":5900\n" + PRODUCER + ":5900;nowcast:5900\n");

        T::AttributeList attributes;
        attributes.addAttribute("timelist", "20080801T000000");
        attributes.addAttribute("producer", PRODUCER);
        attributes.addAttribute("param", "Temperature");

        QueryServer::Query q;
        QueryServer::QueryConfigurator configurator;
        configurator.configure(q, attributes);
        q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
        T::Coordinate_vec point;
        point.emplace_back(LON1, LAT1);
        q.mAreaCoordinates.push_back(point);

        const auto start = std::chrono::steady_clock::now();
        world->queryServer.executeQuery(0, q);
        const auto seconds =
            std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start).count();
        BOOST_TEST(seconds < 20);
      });
}

BOOST_FIXTURE_TEST_CASE(valid_selects_the_first_parameter_with_data, Fixture)
{
  // VALID{nowcast;forecast} takes the first parameter which has data for the time, and its
  // value as such: a missing nowcast value (say no precipitation) is not filled from the
  // forecast. A parameter without data for the time, or whose grid does not cover the point,
  // is skipped. Here pal starts at 05 UTC and does not cover 40N 10E, ECMWF covers both.
  requireFixture(EC);
  withFmiErrors(
      [&]
      {
        world = std::make_unique<GridWorld>();
        world->addProducer(PRODUCER, "20080805T050000", {PAL});
        world->addProducer("ecmwf_eurooppa_pinta", "20080804T120000", {EC});
        world->start();

        auto run = [&](const std::string &param, const std::string &time, double lat, double lon)
        {
          T::AttributeList attributes;
          attributes.addAttribute("starttime", time);
          attributes.addAttribute("endtime", time);
          attributes.addAttribute("timestep", "data");
          attributes.addAttribute("producer", PRODUCER);
          attributes.addAttribute("param", param);
          attributes.addAttribute("areaInterpolationMethod", "1");

          QueryServer::Query q;
          QueryServer::QueryConfigurator configurator;
          configurator.configure(q, attributes);
          q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
          T::Coordinate_vec point;
          point.emplace_back(lon, lat);
          q.mAreaCoordinates.push_back(point);
          BOOST_TEST_REQUIRE(world->queryServer.executeQuery(0, q) == 0);

          double value = ParamValueMissing;
          for (const auto &qp : q.mQueryParameterList)
          {
            T::GridValue gv;
            if (qp.mParam == param && !qp.mValueList.empty() &&
                qp.mValueList[0]->mValueList.getGridValueByIndex(0, gv))
              value = gv.mValue;
          }
          return value;
        };

        const std::string nwc = "Temperature:pal_skandinavia:5900";
        const std::string fc = "Temperature:ecmwf_eurooppa_pinta:5903";
        const std::string valid = "VALID{" + nwc + ";" + fc + "}";

        // Both have data: the first one
        const double helsinki = run(nwc, "20080805T060000", LAT1, LON1);
        BOOST_TEST_REQUIRE(helsinki != ParamValueMissing);
        BOOST_TEST(close(run(valid, "20080805T060000", LAT1, LON1), helsinki));

        // The first one has no data for the time: the second one
        BOOST_TEST_REQUIRE(run(nwc, "20080805T000000", LAT1, LON1) == ParamValueMissing);
        const double ec = run(fc, "20080805T000000", LAT1, LON1);
        BOOST_TEST_REQUIRE(ec != ParamValueMissing);
        BOOST_TEST(close(run(valid, "20080805T000000", LAT1, LON1), ec));

        // The point is outside the grid of the first one: the second one
        BOOST_TEST_REQUIRE(run(nwc, "20080805T060000", 40.0, 10.0) == ParamValueMissing);
        const double south = run(fc, "20080805T060000", 40.0, 10.0);
        BOOST_TEST_REQUIRE(south != ParamValueMissing);
        BOOST_TEST(close(run(valid, "20080805T060000", 40.0, 10.0), south));

        // The first one has a missing value inside its grid: missing. (Multiplying by the
        // missing value gives a pal parameter which is missing everywhere.)
        const std::string none = "MUL{" + nwc + ";-16777216}";
        BOOST_TEST_REQUIRE(run(none, "20080805T060000", LAT1, LON1) == ParamValueMissing);
        BOOST_TEST(run("VALID{" + none + ";" + fc + "}", "20080805T060000", LAT1, LON1) == ParamValueMissing);
      });
}

BOOST_FIXTURE_TEST_CASE(point_values_of_a_long_time_list, Fixture)
{
  // The time list was formatted into a buffer of 10000 bytes, which 626 times overflowed
  withFmiErrors(
      [&]
      {
        std::vector<std::string> times;
        for (int i = 0; i < 1000; i++)
          times.push_back(i % 2 == 0 ? "20080805T060000" : "20080805T070000");

        T::ParamValue_vec values;
        int ret = world->queryServer.getParameterValuesByPointAndTimeList(
            0,
            PRODUCER,
            "Temperature",
            T::CoordinateTypeValue::LATLON_COORDINATES,
            LON1,
            LAT1,
            times,
            T::AreaInterpolationMethod::Linear,
            T::TimeInterpolationMethod::Linear,
            T::LevelInterpolationMethod::Linear,
            values);
        BOOST_TEST_REQUIRE(ret == 0);
        BOOST_TEST_REQUIRE(values.size() == 2U);
        BOOST_TEST(close(values[0], query("Temperature", "20080805T060000", LAT1, LON1)));
        BOOST_TEST(close(values[1], query("Temperature", "20080805T070000", LAT1, LON1)));
      });
}

BOOST_FIXTURE_TEST_CASE(value_vector_of_a_geometry, Fixture)
{
  // The grid of the parameter in the requested geometry (here the geometry of the data itself)
  withFmiErrors(
      [&]
      {
        const std::string time = "20080805T060000";
        GRID::Message *m = message("Temperature", time);
        T::ParamValue_vec expected;
        m->getGridValueVector(expected);
        BOOST_TEST_REQUIRE(!expected.empty());

        T::AttributeList attributes;
        attributes.addAttribute("grid.geometryId", std::to_string(m->getGridGeometryId()));
        const uint attributeCount = attributes.getLength();

        T::ParamValue_vec values;
        int ret = world->queryServer.getParameterValueVectorByGeometryAndTime(
            0, PRODUCER, "Temperature", time, attributes, values);
        BOOST_TEST_REQUIRE(ret == 0);
        BOOST_TEST_REQUIRE(values.size() == expected.size());
        for (std::size_t i = 0; i < values.size(); i += 97)
          BOOST_TEST(close(values[i], expected[i]), "index " << i << " query " << values[i] << ", grib " << expected[i]);

        // The attribute list of the caller is not changed
        BOOST_TEST(attributes.getLength() == attributeCount);
      });
}

BOOST_AUTO_TEST_CASE(height_level_values_of_point_lists_with_the_same_first_point)
{
  // The value at a height is interpolated between the pressure levels around it using the
  // geopotential heights at the point. The heights of a point list are cached: a second list
  // of the same length and first point must not get the heights of the first list.
  requireFixture(ECP);
  withFmiErrors(
      []
      {
        GridWorld world;
        world.addProducer(PRESSURE_PRODUCER, "20080909T000000", {ECP});
        world.start("", PRESSURE_PRODUCER + ";2;" + PRESSURE_PRODUCER + ";GeopHeight;1.0\n");

        const std::string param = "Temperature:" + PRESSURE_PRODUCER + ":5901:2:M2000";
        const std::string time = "20080909T120000";

        auto run = [&](std::vector<T::Coordinate> points)
        {
          std::vector<T::ParamValue> values;
          int ret = world.queryServer.getParameterValuesByPointListAndTime(
              0,
              PRESSURE_PRODUCER,
              param,
              T::CoordinateTypeValue::LATLON_COORDINATES,
              points,
              time,
              T::AreaInterpolationMethod::Linear,
              T::TimeInterpolationMethod::Linear,
              T::LevelInterpolationMethod::Linear,
              values);
          BOOST_TEST_REQUIRE(ret == 0);
          BOOST_TEST_REQUIRE(values.size() == points.size());
          for (auto v : values)
            BOOST_TEST_REQUIRE(v != ParamValueMissing);
          return values;
        };

        const T::Coordinate helsinki(LON1, LAT1);
        const T::Coordinate lapland(LON2, LAT2);
        const T::Coordinate norway(8.0, 61.0);

        const double expected = run({norway})[0];
        const auto first = run({helsinki, lapland});
        const auto second = run({helsinki, norway});
        BOOST_TEST(first[0] == second[0]);
        BOOST_TEST(first[1] != second[1]);
        BOOST_TEST(second[1] == expected, "in a list " << second[1] << ", alone " << expected);
      });
}

BOOST_AUTO_TEST_CASE(heights_after_a_switch_come_from_the_new_content)
{
  // After a switch of the content source the same file id and message index can name another
  // message: the cached heights of the old message must not be used. Here the same file is
  // registered again with the message indexes of neighbouring levels of each parameter swapped,
  // so the correct value is the same as before the switch, and the old heights under the same
  // keys are of other levels.
  requireFixture(ECP);
  withFmiErrors(
      []
      {
        GridWorld world;
        world.addProducer(PRESSURE_PRODUCER, "20080909T000000", {ECP});
        world.start("", PRESSURE_PRODUCER + ";2;" + PRESSURE_PRODUCER + ";GeopHeight;1.0\n");

        const std::string param = "Temperature:" + PRESSURE_PRODUCER + ":5901:2:M2000";
        const std::string time = "20080909T120000";
        std::vector<T::Coordinate> points = {T::Coordinate(LON1, LAT1), T::Coordinate(8.0, 61.0)};

        auto run = [&]()
        {
          std::vector<T::ParamValue> values;
          int ret = world.queryServer.getParameterValuesByPointListAndTime(
              0,
              PRESSURE_PRODUCER,
              param,
              T::CoordinateTypeValue::LATLON_COORDINATES,
              points,
              time,
              T::AreaInterpolationMethod::Linear,
              T::TimeInterpolationMethod::Linear,
              T::LevelInterpolationMethod::Linear,
              values);
          if (ret != 0)
            values.clear();
          return values;
        };

        const auto expected = run();
        BOOST_TEST_REQUIRE(expected.size() == points.size());
        for (auto v : expected)
          BOOST_TEST_REQUIRE(v != ParamValueMissing);

        T::ContentInfoList before;
        BOOST_TEST_REQUIRE(world.contentServer.getContentList(0, 0, 0, 1000000, before) == 0);

        world.contentServer.switchStorage();
        world.forgetProducers();
        world.addProducer(PRESSURE_PRODUCER, "20080909T000000", {ECP}, true);
        world.dataServer.fullUpdate();

        T::ContentInfoList after;
        BOOST_TEST_REQUIRE(world.contentServer.getContentList(0, 0, 0, 1000000, after) == 0);
        BOOST_TEST_REQUIRE(after.getLength() == before.getLength());
        BOOST_TEST_REQUIRE(after.getContentInfoByIndex(0)->mFileId ==
                           before.getContentInfoByIndex(0)->mFileId);

        // The grid-files value cache of the data server is keyed by the file id and message index
        // too (fixed in grid-files). It is flushed here, so that only the cache of the query
        // server is tested also with an older grid-files.
        for (int i = 0; i < 400; i++)
        {
          std::vector<T::Coordinate> other = {T::Coordinate(20.0 + i * 0.01, 60.0)};
          T::ParamValue_vec values;
          double_vec none;
          world.dataServer.getGridValueVectorByCoordinateList(
              0, after.getContentInfoByIndex(0)->mFileId, i % after.getLength(),
              T::CoordinateTypeValue::LATLON_COORDINATES, other, T::AreaInterpolationMethod::Linear,
              0, none, values);
        }

        // The query server sees the switch within a few seconds
        std::vector<T::ParamValue> values;
        for (int i = 0; i < 100; i++)
        {
          values = run();
          if (values == expected)
            break;
          std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        BOOST_TEST(values == expected, boost::test_tools::per_element());
      });
}

BOOST_AUTO_TEST_CASE(height_far_outside_the_levels_is_missing)
{
  // A height is extrapolated at most half a level beyond the lowest or highest level: near the
  // ground there is a value, far above the highest pressure level there is none
  requireFixture(ECP);
  withFmiErrors(
      []
      {
        GridWorld world;
        world.addProducer(PRESSURE_PRODUCER, "20080909T000000", {ECP});
        world.start("", PRESSURE_PRODUCER + ";2;" + PRESSURE_PRODUCER + ";GeopHeight;1.0\n");

        auto value = [&](const std::string &height)
        {
          T::ParamValue v = ParamValueMissing;
          world.queryServer.getParameterValueByPointAndTime(
              0,
              PRESSURE_PRODUCER,
              "Temperature:" + PRESSURE_PRODUCER + ":5901:2:" + height,
              T::CoordinateTypeValue::LATLON_COORDINATES,
              LON1,
              LAT1,
              "20080909T120000",
              T::AreaInterpolationMethod::Linear,
              T::TimeInterpolationMethod::Linear,
              T::LevelInterpolationMethod::Linear,
              v);
          return v;
        };

        BOOST_TEST(value("M2000") != ParamValueMissing);
        BOOST_TEST(value("M0") != ParamValueMissing);
        BOOST_TEST(value("M100000") == ParamValueMissing);

        // The same for a point list
        std::vector<T::Coordinate> points = {T::Coordinate(LON1, LAT1), T::Coordinate(LON2, LAT2)};
        std::vector<T::ParamValue> values;
        world.queryServer.getParameterValuesByPointListAndTime(
            0,
            PRESSURE_PRODUCER,
            "Temperature:" + PRESSURE_PRODUCER + ":5901:2:M100000",
            T::CoordinateTypeValue::LATLON_COORDINATES,
            points,
            "20080909T120000",
            T::AreaInterpolationMethod::Linear,
            T::TimeInterpolationMethod::Linear,
            T::LevelInterpolationMethod::Linear,
            values);
        for (auto v : values)
          BOOST_TEST(v == ParamValueMissing);
      });
}

BOOST_AUTO_TEST_CASE(height_polygon_in_grid_coordinates)
{
  // A polygon query at a height gives the same grid points and values whether the polygon is
  // given in latlon or in grid coordinates. The grid points found inside the polygon are latlon
  // coordinates, but were passed on with the coordinate type of the query.
  requireFixture(ECP);
  withFmiErrors(
      []
      {
        GridWorld world;
        world.addProducer(PRESSURE_PRODUCER, "20080909T000000", {ECP});
        world.start("", PRESSURE_PRODUCER + ";2;" + PRESSURE_PRODUCER + ";GeopHeight;1.0\n");

        GRID::GridFile file;
        file.read(ECP);
        GRID::Message *message = file.getMessageByIndex(0);

        T::Coordinate_vec box;
        box.emplace_back(LON1 - 1, LAT1 - 1);
        box.emplace_back(LON1 + 1, LAT1 - 1);
        box.emplace_back(LON1 + 1, LAT1 + 1);
        box.emplace_back(LON1 - 1, LAT1 + 1);
        box.emplace_back(LON1 - 1, LAT1 - 1);

        T::Coordinate_vec gridBox;
        for (const auto &c : box)
        {
          double i = 0, j = 0;
          BOOST_TEST_REQUIRE(message->getGridPointByLatLonCoordinates(c.y(), c.x(), i, j));
          gridBox.emplace_back(i, j);
        }

        auto run = [&](T::CoordinateType coordinateType, const T::Coordinate_vec &coordinates)
        {
          T::AttributeList attributes;
          attributes.addAttribute("timelist", "20080909T120000");
          attributes.addAttribute("producer", PRESSURE_PRODUCER);
          attributes.addAttribute("param", "Temperature:" + PRESSURE_PRODUCER + ":5901:2:M2000");

          QueryServer::Query q;
          QueryServer::QueryConfigurator configurator;
          configurator.configure(q, attributes);
          q.mCoordinateType = coordinateType;
          q.mAreaCoordinates.push_back(coordinates);
          for (auto &qp : q.mQueryParameterList)
            qp.mLocationType = QueryServer::QueryParameter::LocationType::Polygon;

          BOOST_TEST_REQUIRE(world.queryServer.executeQuery(0, q) == 0);
          BOOST_TEST_REQUIRE(q.mQueryParameterList.size() == 1U);
          const auto &values = q.mQueryParameterList[0].mValueList;
          BOOST_TEST_REQUIRE(values.size() == 1U);
          std::vector<double> result;
          for (uint i = 0; i < values[0]->mValueList.getLength(); i++)
          {
            T::GridValue gv;
            values[0]->mValueList.getGridValueByIndex(i, gv);
            result.push_back(gv.mValue);
          }
          return result;
        };

        const auto latlon = run(T::CoordinateTypeValue::LATLON_COORDINATES, box);
        const auto grid = run(T::CoordinateTypeValue::GRID_COORDINATES, gridBox);
        BOOST_TEST_REQUIRE(latlon.size() > 1U);
        for (auto v : latlon)
          BOOST_TEST_REQUIRE(v != ParamValueMissing);
        BOOST_TEST(grid == latlon, boost::test_tools::per_element());
      });
}

BOOST_AUTO_TEST_CASE(level_interpolated_point_values_name_both_messages)
{
  // The value list of a level interpolated point query names both messages it was computed from
  requireFixture(ECP);
  withFmiErrors(
      []
      {
        GridWorld world;
        world.addProducer(PRESSURE_PRODUCER, "20080909T000000", {ECP});
        world.start();

        GRID::GridFile file;
        file.read(ECP);

        T::AttributeList attributes;
        attributes.addAttribute("timelist", "20080909T120000");
        attributes.addAttribute("producer", PRESSURE_PRODUCER);
        attributes.addAttribute("param", "Temperature:" + PRESSURE_PRODUCER + ":5901:2:87500");
        attributes.addAttribute("levelInterpolationMethod", "1");

        QueryServer::Query q;
        QueryServer::QueryConfigurator configurator;
        configurator.configure(q, attributes);
        q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
        T::Coordinate_vec point;
        point.emplace_back(LON1, LAT1);
        q.mAreaCoordinates.push_back(point);
        BOOST_TEST_REQUIRE(world.queryServer.executeQuery(0, q) == 0);
        BOOST_TEST_REQUIRE(q.mQueryParameterList.size() == 1U);
        BOOST_TEST_REQUIRE(q.mQueryParameterList[0].mValueList.size() == 1U);
        const auto &v = *q.mQueryParameterList[0].mValueList[0];
        BOOST_TEST_REQUIRE((v.mFlags & QueryServer::ParameterValues::Flags::DataAvailableByLevelInterpolation) != 0U);

        GRID::Message *m1 = file.getMessageByIndex(v.mMessageIndex[0]);
        GRID::Message *m2 = file.getMessageByIndex(v.mMessageIndex[1]);
        BOOST_TEST(m1->getFmiParameterName() == "Temperature");
        BOOST_TEST(m2->getFmiParameterName() == "Temperature");
        BOOST_TEST(m2->getForecastTime() == m1->getForecastTime());
        BOOST_TEST(m1->getGridParameterLevel() != m2->getGridParameterLevel());
      });
}

BOOST_AUTO_TEST_CASE(producer_file_lines_with_a_comment_or_without_a_newline)
{
  // The last field of a line ends at a comment or at the end of the file too
  withFmiErrors(
      []
      {
        GridWorld world;
        world.addProducer(PRODUCER, "20080805T050000", {PAL});
        world.start("first:1 # comment\n# comment\n\nsecond:2;third:3 # comment\nfourth:4;\nlast:5");

        string_vec producers;
        BOOST_TEST_REQUIRE(world.queryServer.getProducerList(0, producers) == 0);
        const string_vec expected = {"FIRST", "SECOND", "FOURTH", "LAST"};
        BOOST_TEST(producers == expected, boost::test_tools::per_element());
      });
}

BOOST_AUTO_TEST_CASE(height_conversion_file_without_a_final_newline)
{
  requireFixture(ECP);
  withFmiErrors(
      []
      {
        GridWorld world;
        world.addProducer(PRESSURE_PRODUCER, "20080909T000000", {ECP});
        world.start("", PRESSURE_PRODUCER + ";2;" + PRESSURE_PRODUCER + ";GeopHeight;1.0");

        T::ParamValue value = ParamValueMissing;
        int ret = world.queryServer.getParameterValueByPointAndTime(0,
                                                                    PRESSURE_PRODUCER,
                                                                    "Temperature:" + PRESSURE_PRODUCER + ":5901:2:M2000",
                                                                    T::CoordinateTypeValue::LATLON_COORDINATES,
                                                                    LON1,
                                                                    LAT1,
                                                                    "20080909T120000",
                                                                    T::AreaInterpolationMethod::Linear,
                                                                    T::TimeInterpolationMethod::Linear,
                                                                    T::LevelInterpolationMethod::Linear,
                                                                    value);
        BOOST_TEST_REQUIRE(ret == 0);
        BOOST_TEST(value != ParamValueMissing);
      });
}


BOOST_AUTO_TEST_CASE(forecast_without_a_type_is_the_control_forecast)
{
  // An ensemble queried without a forecast type gives the control forecast at every time. (The
  // perturbed members sort first, so the first content of each time used to be member 1.) The
  // forecasts have constant values: the control forecast 4, the members their number
  // (ensemble/make_ensemble.sh).
  withFmiErrors(
      []
      {
        auto world = ensembleWorld({"ensemble/member1.grib", "ensemble/member2.grib", "ensemble/control.grib"});

        const std::string param = "Temperature:" + PRODUCER;
        const std::vector<double> control = {4, 4, 4};
        const std::vector<double> member1 = {1, 1, 1};
        const std::vector<double> member2 = {2, 2, 2};

        BOOST_TEST(dataTimeValues(*world, param) == control, boost::test_tools::per_element());
        for (const char *time : {"20080805T050000", "20080805T060000", "20080805T070000"})
          BOOST_TEST(pointValue(*world, param, time) == 4.0, time);

        // An explicit forecast is used as such
        BOOST_TEST(dataTimeValues(*world, param + "::::4") == control, boost::test_tools::per_element());
        BOOST_TEST(dataTimeValues(*world, param + "::::3:2") == member2, boost::test_tools::per_element());
        BOOST_TEST(pointValue(*world, param + "::::3:2", "20080805T060000") == 2.0);

        // A perturbed forecast without a number is the first member
        BOOST_TEST(dataTimeValues(*world, param + "::::3") == member1, boost::test_tools::per_element());
      });
}

BOOST_AUTO_TEST_CASE(forecast_without_a_type_is_the_deterministic_forecast)
{
  // A deterministic forecast (GRIB2 without an ensemble, forecast type 0) is preferred to the
  // control forecast and the perturbed members of the same generation
  withFmiErrors(
      []
      {
        auto world = ensembleWorld({"ensemble/member1.grib",
                                    "ensemble/member2.grib",
                                    "ensemble/control.grib",
                                    "ensemble/deterministic.grib"});

        const std::string param = "Temperature:" + PRODUCER;
        const std::vector<double> deterministic = {9, 9, 9};

        BOOST_TEST(dataTimeValues(*world, param) == deterministic, boost::test_tools::per_element());
        for (const char *time : {"20080805T050000", "20080805T060000", "20080805T070000"})
          BOOST_TEST(pointValue(*world, param, time) == 9.0, time);

        // The ensemble forecasts are still available explicitly
        BOOST_TEST(dataTimeValues(*world, param + "::::4") == std::vector<double>({4, 4, 4}),
                   boost::test_tools::per_element());
        BOOST_TEST(pointValue(*world, param + "::::3:2", "20080805T060000") == 2.0);
      });
}

BOOST_AUTO_TEST_CASE(forecast_without_a_type_or_control_is_the_first_member)
{
  // Without a deterministic or a control forecast the smallest forecast type and number is
  // selected, i.e. the first perturbed member, for every time
  withFmiErrors(
      []
      {
        auto world = ensembleWorld({"ensemble/member2.grib", "ensemble/member1.grib"});

        const std::string param = "Temperature:" + PRODUCER;
        const std::vector<double> member1 = {1, 1, 1};

        BOOST_TEST(dataTimeValues(*world, param) == member1, boost::test_tools::per_element());
        for (const char *time : {"20080805T050000", "20080805T060000", "20080805T070000"})
          BOOST_TEST(pointValue(*world, param, time) == 1.0, time);
      });
}

BOOST_AUTO_TEST_CASE(forecast_without_a_type_uses_the_newest_run)
{
  // Two complete runs with a control forecast: 05 UTC (control 4) and 06 UTC (06-08 UTC, control
  // 14). The times of the newest run come from its control forecast, 05 UTC continues from the
  // previous run, and the values agree with the values queried at the same times.
  withFmiErrors(
      []
      {
        auto world = ensembleRuns(
            {{"20080805T050000", {"ensemble/member1.grib", "ensemble/member2.grib", "ensemble/control.grib"}},
             {"20080805T060000",
              {"ensemble/next_member1.grib", "ensemble/next_member2.grib", "ensemble/next_control.grib"}}});
        const std::string param = "Temperature:" + PRODUCER;
        const std::map<std::string, double> expected = {{"20080805T050000", 4},
                                                        {"20080805T060000", 14},
                                                        {"20080805T070000", 14},
                                                        {"20080805T080000", 14}};
        for (auto [start, end] : {std::pair{"20080805T050000", "20080805T080000"}, std::pair{"data", "data"}})
        {
          BOOST_TEST_CONTEXT("starttime " << start << " endtime " << end)
          {
            auto series = dataTimeSeries(*world, param, start, end);
            BOOST_TEST(series.size() == expected.size());
            for (const auto &[time, value] : expected)
            {
              BOOST_TEST(series.count(time) == 1, time);
              if (series.count(time) == 1)
                BOOST_TEST(series[time] == value, time);
            }
            checkDataTimesAgree(*world, series, param);
          }
        }
      });
}

BOOST_AUTO_TEST_CASE(analysis_time_between_two_runs_selects_the_newer_run)
{
  // An analysis time between the runs (05 UTC, control 4, and 06 UTC, control 14) selects the
  // newer run in time step queries and in time range (timestep=data) queries alike
  withFmiErrors(
      []
      {
        auto world = ensembleRuns(
            {{"20080805T050000", {"ensemble/member1.grib", "ensemble/member2.grib", "ensemble/control.grib"}},
             {"20080805T060000",
              {"ensemble/next_member1.grib", "ensemble/next_member2.grib", "ensemble/next_control.grib"}}});
        const std::string param = "Temperature:" + PRODUCER;
        for (const char *timestep : {"data", "60"})
        {
          BOOST_TEST_CONTEXT("timestep " << timestep)
          {
            T::AttributeList attributes;
            attributes.addAttribute("starttime", "20080805T060000");
            attributes.addAttribute("endtime", "20080805T070000");
            attributes.addAttribute("timestep", timestep);
            attributes.addAttribute("analysisTime", "20080805T053000");
            attributes.addAttribute("producer", PRODUCER);
            attributes.addAttribute("param", param);

            QueryServer::Query q;
            QueryServer::QueryConfigurator configurator;
            configurator.configure(q, attributes);
            q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
            T::Coordinate_vec point;
            point.emplace_back(LON1, LAT1);
            q.mAreaCoordinates.push_back(point);
            BOOST_TEST_REQUIRE(world->queryServer.executeQuery(0, q) == 0);

            std::map<std::string, double> series;
            for (const auto &qp : q.mQueryParameterList)
              for (const auto &v : qp.mValueList)
              {
                T::GridValue gv;
                series[utcTimeFromTimeT(v->mForecastTimeUTC)] =
                    (v->mValueList.getGridValueByIndex(0, gv) ? gv.mValue : ParamValueMissing);
              }
            BOOST_TEST(series.size() == 2U);
            BOOST_TEST(series["20080805T060000"] == 14.0);
            BOOST_TEST(series["20080805T070000"] == 14.0);
          }
        }
      });
}

BOOST_AUTO_TEST_CASE(unit_conversion_aliases_follow_a_reloaded_mapping_file)
{
  // The unit conversion aliases (MyTemp-C from MyTemp-K) of an alias mapping file are rebuilt
  // when the file is reloaded. The query server checks the files every 30 seconds.
  withFmiErrors(
      []
      {
        GridWorld world;
        world.addProducer(PRODUCER, "20080805T050000", {PAL});
        world.start("", "", "# no mappings yet\n", "K;C;SUM{$,-273.15};SUM{$,273.15}\n");

        const std::string kelvin = "MyTemp-K:" + PRODUCER;
        const std::string celsius = "MyTemp-C:" + PRODUCER;
        const std::string time = "20080805T060000";
        BOOST_TEST_REQUIRE(pointValue(world, kelvin, time) == ParamValueMissing);

        // The geometry and the level of the temperature of the data
        GRID::GridFile file;
        file.read(PAL);
        GRID::Message *temperature = nullptr;
        for (uint i = 0; i < file.getNumberOfMessages() && temperature == nullptr; i++)
          if (std::string(file.getMessageByIndex(i)->getFmiParameterName()) == "Temperature")
            temperature = file.getMessageByIndex(i);
        BOOST_TEST_REQUIRE(temperature != nullptr);

        {
          std::ofstream out(world.aliasMappingFileName(), std::ios::trunc);
          out << PRODUCER << ";MyTemp-K;2;Temperature;" << temperature->getGridGeometryId() << ";1;"
              << temperature->getFmiParameterLevelId() << ";" << temperature->getGridParameterLevel()
              << ";1;1;1;0;E;;;1;\n";
        }
        // A file is reloaded once it is older than 10 seconds
        std::filesystem::last_write_time(world.aliasMappingFileName(),
                                         std::filesystem::file_time_type::clock::now() - std::chrono::minutes(1));

        double k = ParamValueMissing;
        for (int i = 0; i < 90 && k == ParamValueMissing; i++)
        {
          std::this_thread::sleep_for(std::chrono::milliseconds(500));
          k = pointValue(world, kelvin, time);
        }
        BOOST_TEST_REQUIRE(k != ParamValueMissing, "the mapping file was not reloaded");
        BOOST_TEST(close(pointValue(world, celsius, time), k - 273.15));
      });
}

BOOST_AUTO_TEST_CASE(unit_conversion_file_with_an_empty_last_field_and_no_final_newline)
{
  // The reverse conversion function may be empty. Such a line is read also when it is the last
  // line of the file and has no newline: the alias MyTemp-C is generated from MyTemp-K with it.
  requireFixture(PAL);
  withFmiErrors(
      []
      {
        GridWorld world;

        // The geometry and the level of the temperature of the data
        GRID::GridFile file;
        file.read(PAL);
        GRID::Message *temperature = nullptr;
        for (uint i = 0; i < file.getNumberOfMessages() && temperature == nullptr; i++)
          if (std::string(file.getMessageByIndex(i)->getFmiParameterName()) == "Temperature")
            temperature = file.getMessageByIndex(i);
        BOOST_TEST_REQUIRE(temperature != nullptr);

        std::ostringstream mapping;
        mapping << PRODUCER << ";MyTemp-K;2;Temperature;" << temperature->getGridGeometryId() << ";1;"
                << temperature->getFmiParameterLevelId() << ";" << temperature->getGridParameterLevel()
                << ";1;1;1;0;E;;;1;\n";

        world.addProducer(PRODUCER, "20080805T050000", {PAL});
        world.start("", "", mapping.str(), "K;C;SUM{$,-273.15};");

        const std::string time = "20080805T060000";
        double k = pointValue(world, "MyTemp-K:" + PRODUCER, time);
        BOOST_TEST_REQUIRE(k != ParamValueMissing);
        BOOST_TEST(close(pointValue(world, "MyTemp-C:" + PRODUCER, time), k - 273.15));
      });
}

BOOST_AUTO_TEST_CASE(forecast_without_a_type_with_two_control_forecasts)
{
  // Two control forecasts (numbers 0 and 1): the values come from one forecast and agree with the
  // values at the same times, and both control forecasts are available explicitly
  withFmiErrors(
      []
      {
        auto world = ensembleWorld(
            {"ensemble/member1.grib", "ensemble/member2.grib", "ensemble/control.grib", "ensemble/control2.grib"});
        const std::string param = "Temperature:" + PRODUCER;
        auto series = dataTimeSeries(*world, param, "20080805T050000", "20080805T070000");
        BOOST_TEST(!series.empty());
        checkDataTimesAgree(*world, series, param);
        std::set<double> values;
        for (const auto &[time, value] : series)
          values.insert(value);
        BOOST_TEST(values.size() == 1);

        BOOST_TEST(pointValue(*world, param + "::::4:0", "20080805T050000") == 4.0);
        BOOST_TEST(pointValue(*world, param + "::::4:1", "20080805T060000") == 5.0);
      });
}

BOOST_AUTO_TEST_CASE(parameter_with_empty_parentheses_is_an_error)
{
  // "name(parameter:before:after)" is a time series function of the parameter: without a
  // parameter the request is refused
  for (const char *param : {"Temperature()", "()", "mean_t()"})
  {
    T::AttributeList attributes;
    attributes.addAttribute("producer", PRODUCER);
    attributes.addAttribute("param", param);

    QueryServer::Query q;
    QueryServer::QueryConfigurator configurator;
    BOOST_CHECK_THROW(configurator.configure(q, attributes), Fmi::Exception);
  }

  T::AttributeList attributes;
  attributes.addAttribute("producer", PRODUCER);
  attributes.addAttribute("param", "mean_t(Temperature:3h:1h)");
  QueryServer::Query q;
  QueryServer::QueryConfigurator configurator;
  configurator.configure(q, attributes);
  BOOST_TEST_REQUIRE(q.mQueryParameterList.size() == 1U);
  BOOST_TEST(q.mQueryParameterList[0].mParam == "Temperature");
  BOOST_TEST(q.mQueryParameterList[0].mTimestepsBefore == 3U);
  BOOST_TEST(q.mQueryParameterList[0].mTimestepsAfter == 1U);
}

BOOST_FIXTURE_TEST_CASE(aggregation_time_step_count, Fixture)
{
  // Every aggregation time step is searched separately: a count nobody needs is refused, for a
  // time series function and for a grid function
  auto execute = [&](const std::string &param)
  {
    T::AttributeList attributes;
    attributes.addAttribute("timelist", "20080805T060000");
    attributes.addAttribute("producer", PRODUCER);
    attributes.addAttribute("param", param);
    QueryServer::Query q;
    QueryServer::QueryConfigurator configurator;
    configurator.configure(q, attributes);
    q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
    T::Coordinate_vec point;
    point.emplace_back(LON1, LAT1);
    q.mAreaCoordinates.push_back(point);
    return world->queryServer.executeQuery(0, q);
  };

  BOOST_TEST(execute("mean_t(Temperature:24h:24h)") == 0);
  BOOST_TEST(execute("/AVG{Temperature;-24;24;60}") == 0);
  BOOST_CHECK_THROW(execute("mean_t(Temperature:87600h)"), Fmi::Exception);
  BOOST_CHECK_THROW(execute("/AVG{Temperature;-2000000000;0;1}"), Fmi::Exception);
  BOOST_CHECK_THROW(execute("/AVG{Temperature;-6000;6000;1}"), Fmi::Exception);
}

BOOST_FIXTURE_TEST_CASE(grid_file_of_a_small_grid, Fixture)
{
  // A GRIB file of the parameter in a requested latlon grid: also a grid of a few points, whose
  // GRIB headers take more room than its values
  withFmiErrors(
      [&]
      {
        for (const char *size : {"50,50", "4,4", "1,1"})
        {
          BOOST_TEST_CONTEXT("grid.size " << size)
          {
            T::AttributeList attributes;
            attributes.addAttribute("timelist", "20080805T060000");
            attributes.addAttribute("producer", PRODUCER);
            attributes.addAttribute("param", "Temperature");

            QueryServer::Query q;
            QueryServer::QueryConfigurator configurator;
            configurator.configure(q, attributes);
            BOOST_TEST_REQUIRE(q.mQueryParameterList.size() == 1U);
            q.mQueryParameterList[0].mType = QueryServer::QueryParameter::Type::GridFile;
            q.mAttributeList.addAttribute("grid.crs", "EPSG:4326");
            q.mAttributeList.addAttribute("grid.bbox", "20,60,30,70");
            q.mAttributeList.addAttribute("grid.size", size);
            q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
            T::Coordinate_vec point;
            point.emplace_back(LON1, LAT1);
            q.mAreaCoordinates.push_back(point);
            BOOST_TEST_REQUIRE(world->queryServer.executeQuery(0, q) == 0);

            BOOST_TEST_REQUIRE(q.mQueryParameterList[0].mValueList.size() == 1U);
            const auto &data = q.mQueryParameterList[0].mValueList[0]->mValueData;
            BOOST_TEST_REQUIRE(data.size() == 1U);
            BOOST_TEST_REQUIRE(data[0].size() > 8U);
            BOOST_TEST(std::string(data[0].begin(), data[0].begin() + 4) == "GRIB");
            BOOST_TEST(std::string(data[0].end() - 4, data[0].end()) == "7777");
          }
        }
      });
}

BOOST_AUTO_TEST_CASE(levels_of_a_parameter_that_arrives_after_the_first_query)
{
  // A parameter queried before the generation has any content of it is cached as "no content on
  // any level". When the content arrives, the cached entry must not be refreshed with the
  // content of the level of the next query only: the other levels are searched from it too.
  requireFixture(ECP);
  withFmiErrors(
      []
      {
        // The same file under two names: first without the temperatures, then they only
        TempLink ecp(ECP);
        const std::string link = ecp.name();
        auto isTemperature = [](const GRID::Message &m) { return m.getFmiParameterName() == std::string("Temperature"); };

        GridWorld world;
        const auto generationId = world.addProducer(PRESSURE_PRODUCER, "20080909T000000", {});
        world.addFiles(PRESSURE_PRODUCER, generationId, {link}, [&](const GRID::Message &m) { return !isTemperature(m); });
        world.start();

        auto query = [&](int level)
        {
          T::ParamValue value = ParamValueMissing;
          world.queryServer.getParameterValueByPointAndTime(
              0,
              PRESSURE_PRODUCER,
              "Temperature:" + PRESSURE_PRODUCER + ":5901:2:" + std::to_string(level),
              T::CoordinateTypeValue::LATLON_COORDINATES,
              LON1,
              LAT1,
              "20080909T120000",
              T::AreaInterpolationMethod::Linear,
              T::TimeInterpolationMethod::Linear,
              T::LevelInterpolationMethod::Linear,
              value);
          return value;
        };

        BOOST_TEST(query(85000) == ParamValueMissing);

        world.addFiles(PRESSURE_PRODUCER, generationId, {ECP}, isTemperature);
        world.contentServer.contentChanged();

        BOOST_TEST(query(85000) != ParamValueMissing);
        BOOST_TEST(query(50000) != ParamValueMissing);
        BOOST_TEST(query(85000) != query(50000));
      });
}

BOOST_AUTO_TEST_CASE(height_level_point_value_beyond_the_newest_run)
{
  // The 06 run ends at 00 UTC of the next day, the 00 run goes on: a time after the end of the
  // newest run comes from the previous run, on a height level as on a pressure level
  requireFixture(ECP);
  withFmiErrors(
      []
      {
        TempLink ecp(ECP);
        GridWorld world;
        world.addProducer(PRESSURE_PRODUCER, "20080909T000000", {ECP});
        const auto next = world.addProducer(PRESSURE_PRODUCER, "20080909T060000", {});
        world.addFiles(PRESSURE_PRODUCER,
                       next,
                       {ecp.name()},
                       [](const GRID::Message &m) { return m.getForecastTime() <= std::string("20080910T000000"); });
        world.start("", PRESSURE_PRODUCER + ";2;" + PRESSURE_PRODUCER + ";GeopHeight;1.0\n");

        auto query = [&](const std::string &level, const std::string &time)
        {
          T::ParamValue value = ParamValueMissing;
          world.queryServer.getParameterValueByPointAndTime(0,
                                                            PRESSURE_PRODUCER,
                                                            "Temperature::5901:2:" + level,
                                                            T::CoordinateTypeValue::LATLON_COORDINATES,
                                                            LON1,
                                                            LAT1,
                                                            time,
                                                            T::AreaInterpolationMethod::Linear,
                                                            T::TimeInterpolationMethod::Linear,
                                                            T::LevelInterpolationMethod::Linear,
                                                            value);
          return value;
        };

        BOOST_TEST(query("85000", "20080909T120000") != ParamValueMissing);
        BOOST_TEST(query("M2000", "20080909T120000") != ParamValueMissing);
        BOOST_TEST(query("85000", "20080912T120000") != ParamValueMissing);
        BOOST_TEST(query("M2000", "20080912T120000") != ParamValueMissing);
      });
}

BOOST_AUTO_TEST_CASE(data_times_come_from_the_newest_run_that_has_them)
{
  // The 06 run ends at 00 UTC of the next day, the 00 run goes on. As in a time step query, a
  // timestep=data query takes each time from the newest run that has it: the times until 00 UTC
  // from the 06 run and the later ones from the 00 run. The 06 run was left out, since the runs
  // were limited to the one extending furthest.
  requireFixture(ECP);
  withFmiErrors(
      []
      {
        TempLink ecp(ECP);
        GridWorld world;
        world.addProducer(PRESSURE_PRODUCER, "20080909T000000", {ECP});
        const auto next = world.addProducer(PRESSURE_PRODUCER, "20080909T060000", {});
        world.addFiles(PRESSURE_PRODUCER,
                       next,
                       {ecp.name()},
                       [](const GRID::Message &m) { return m.getForecastTime() <= std::string("20080910T000000"); });
        world.start();

        // The analysis times of the values of a time range (timestep) or time list query by their times
        auto runs = [&](const std::string &name, const std::string &value)
        {
          T::AttributeList attributes;
          if (name == "timestep")
          {
            attributes.addAttribute("starttime", "20080909T000000");
            attributes.addAttribute("endtime", "20080911T000000");
          }
          attributes.addAttribute(name, value);
          attributes.addAttribute("producer", PRESSURE_PRODUCER);
          attributes.addAttribute("param", "Temperature::5901:2:85000");

          QueryServer::Query q;
          QueryServer::QueryConfigurator configurator;
          configurator.configure(q, attributes);
          q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
          T::Coordinate_vec point;
          point.emplace_back(LON1, LAT1);
          q.mAreaCoordinates.push_back(point);
          BOOST_TEST_REQUIRE(world.queryServer.executeQuery(0, q) == 0);

          std::map<std::string, std::string> analysisTimes;
          for (const auto &qp : q.mQueryParameterList)
            for (const auto &values : qp.mValueList)
              if ((values->mFlags & QueryServer::ParameterValues::Flags::DataAvailable) != 0)
                analysisTimes[utcTimeFromTimeT(values->mForecastTimeUTC)] = values->mAnalysisTime;
          return analysisTimes;
        };

        const auto dataRuns = runs("timestep", "data");
        BOOST_TEST(dataRuns.count("20080910T000000") == 1U);
        BOOST_TEST(dataRuns.count("20080911T000000") == 1U);
        for (const auto &[time, analysisTime] : dataRuns)
          BOOST_TEST(analysisTime == (time <= "20080910T000000" ? "20080909T060000" : "20080909T000000"), time);

        // Six hour time steps and a time list of the same times come from the same runs
        const std::string timeList =
            "20080909T000000,20080909T060000,20080909T120000,20080909T180000,20080910T000000,"
            "20080910T060000,20080910T120000,20080910T180000,20080911T000000";
        for (const auto &[name, value] : {std::pair<std::string, std::string>{"timestep", "360"},
                                          std::pair<std::string, std::string>{"timelist", timeList}})
        {
          BOOST_TEST_CONTEXT(name)
          {
            const auto stepRuns = runs(name, value);
            BOOST_TEST(stepRuns.size() == 9U);
            for (const auto &[time, analysisTime] : stepRuns)
              if (dataRuns.count(time) == 1)
                BOOST_TEST(analysisTime == dataRuns.at(time), time);
          }
        }
      });
}

BOOST_AUTO_TEST_CASE(height_level_value_vector_has_its_source_information)
{
  // The grid of a height level tells where it came from and that data was found, like the grid
  // of a pressure level
  requireFixture(ECP);
  withFmiErrors(
      []
      {
        GridWorld world;
        const auto generationId = world.addProducer(PRESSURE_PRODUCER, "20080909T000000", {ECP});
        world.start("", PRESSURE_PRODUCER + ";2;" + PRESSURE_PRODUCER + ";GeopHeight;1.0\n");

        for (const char *level : {"85000", "M2000"})
        {
          BOOST_TEST_CONTEXT("level " << level)
          {
            T::AttributeList attributes;
            attributes.addAttribute("timelist", "20080909T120000");
            attributes.addAttribute("producer", PRESSURE_PRODUCER);
            attributes.addAttribute("param", "Temperature:" + PRESSURE_PRODUCER + ":5901:2:" + level);

            QueryServer::Query q;
            QueryServer::QueryConfigurator configurator;
            configurator.configure(q, attributes);
            BOOST_TEST_REQUIRE(q.mQueryParameterList.size() == 1U);
            q.mQueryParameterList[0].mType = QueryServer::QueryParameter::Type::Vector;
            q.mQueryParameterList[0].mLocationType = QueryServer::QueryParameter::LocationType::Geometry;
            q.mAttributeList.addAttribute("grid.geometryId", "5901");
            BOOST_TEST_REQUIRE(world.queryServer.executeQuery(0, q) == 0);

            BOOST_TEST_REQUIRE(q.mQueryParameterList[0].mValueList.size() == 1U);
            const auto &values = *q.mQueryParameterList[0].mValueList[0];
            BOOST_TEST(!values.mValueVector.empty());
            BOOST_TEST((values.mFlags & QueryServer::ParameterValues::Flags::DataAvailable) != 0U);
            BOOST_TEST(values.mProducerId != 0U);
            BOOST_TEST(values.mGenerationId == generationId);
            BOOST_TEST(values.mGeometryId == 5901);
            BOOST_TEST(values.mAnalysisTime == "20080909T000000");
            BOOST_TEST(values.mForecastTimeUTC == utcTimeToTimeT("20080909T120000"));
          }
        }
      });
}

BOOST_FIXTURE_TEST_CASE(grid_file_header_covers_the_bounding_box, Fixture)
{
  // The values are sampled with the first and last grid points on the bbox corners (as the
  // header says), so the header step must be (lon2-lon1)/(width-1)
  withFmiErrors(
      [&]
      {
        T::AttributeList attributes;
        attributes.addAttribute("timelist", "20080805T060000");
        attributes.addAttribute("producer", PRODUCER);
        attributes.addAttribute("param", "Temperature");

        QueryServer::Query q;
        QueryServer::QueryConfigurator configurator;
        configurator.configure(q, attributes);
        BOOST_TEST_REQUIRE(q.mQueryParameterList.size() == 1U);
        q.mQueryParameterList[0].mType = QueryServer::QueryParameter::Type::GridFile;
        q.mAttributeList.addAttribute("grid.crs", "EPSG:4326");
        q.mAttributeList.addAttribute("grid.bbox", "20,60,30,70");
        q.mAttributeList.addAttribute("grid.size", "11,11");
        q.mCoordinateType = T::CoordinateTypeValue::LATLON_COORDINATES;
        T::Coordinate_vec point;
        point.emplace_back(LON1, LAT1);
        q.mAreaCoordinates.push_back(point);
        BOOST_TEST_REQUIRE(world->queryServer.executeQuery(0, q) == 0);

        BOOST_TEST_REQUIRE(q.mQueryParameterList[0].mValueList.size() == 1U);
        auto data = q.mQueryParameterList[0].mValueList[0]->mValueData;
        BOOST_TEST_REQUIRE(data.size() == 1U);
        TempFile tmp(std::string(data[0].begin(), data[0].end()), "grib");
        GRID::GridFile gridFile;
        gridFile.read(tmp.name());
        BOOST_TEST_REQUIRE(gridFile.getNumberOfMessages() == 1U);
        GRID::Message *m = gridFile.getMessageByIndex(0);
        // The output is GRIB2 (the step in millionths of a degree)
        Int64 di = 0, dj = 0, ni = 0;
        BOOST_TEST_REQUIRE(m->getProperty(GRIB2::Property::GridSection::LatLon::IDirectionIncrement, di));
        BOOST_TEST_REQUIRE(m->getProperty(GRIB2::Property::GridSection::LatLon::JDirectionIncrement, dj));
        BOOST_TEST_REQUIRE(m->getProperty(GRIB2::Property::GridSection::Grid::Ni, ni));
        BOOST_TEST(ni == 11);
        BOOST_TEST(di == 1000000);
        BOOST_TEST(dj == 1000000);
      });
}

BOOST_AUTO_TEST_SUITE_END()
