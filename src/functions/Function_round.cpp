#include "Function_round.h"
#include <grid-files/grid/Typedefs.h>
#include <macgyver/Exception.h>
#include <cmath>
#include <string>
#include <vector>
#include "Function.h"


namespace SmartMet
{
namespace Functions
{



/*! \brief Function: Constructor. */

Function_round::Function_round()
{
  try
  {
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Function: Constructor. */

Function_round::Function_round(const Function_round& function)
:Function(function)
{
  try
  {
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Function: Destructor. */

Function_round::~Function_round()
{
  try
  {
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Function: Execute function call1. */

float Function_round::executeFunctionCall1(std::vector<float>& parameters)
{
  try
  {
    if (parameters.size() == 2)
    {
      if (parameters[0] != ParamValueMissing  &&  parameters[1] != ParamValueMissing)
      {
        double mp = pow(10,(int)parameters[1]);
        auto  nw = (Int64)std::llround(parameters[0]*mp);
        return (float)nw/mp;
      }
      return ParamValueMissing;
    }

    throw Fmi::Exception(BCP, "The parameters vector should contain two values!");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Function: Execute function call1. */

double Function_round::executeFunctionCall1(std::vector<double>& parameters)
{
  try
  {
    if (parameters.size() == 2)
    {
      if (parameters[0] != ParamValueMissing  &&  parameters[1] != ParamValueMissing)
      {
        double mp = pow(10,(int)parameters[1]);
        auto  nw = (Int64)std::llround(parameters[0]*mp);
        return (double)nw/mp;
      }
      return ParamValueMissing;
    }

    throw Fmi::Exception(BCP, "The parameters vector should contain two values!");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}







/*! \brief Function: Execute function call9. */

void Function_round::executeFunctionCall9(uint columns,uint rows,std::vector<std::vector<float>>& inParameters,const std::vector<double>& extParameters,std::vector<float>& outParameters)
{
  try
  {
    uint sz = columns*rows;
    outParameters.reserve(sz);

    if (inParameters.size() == 1  &&  extParameters.size() == 1)
    {
      // No integer cast: with negative decimals the multiplier is a fraction
      double mp = pow(10,(int)extParameters[0]);

      for (uint s=0; s<sz; s++)
      {
        float val = ParamValueMissing;
        if (mp != ParamValueMissing  &&  s < inParameters[0].size())
        {
          float val1 = inParameters[0][s];
          if (val1 != ParamValueMissing)
          {
            auto  nw = (Int64)std::llround(val1*mp);
            val = (float)nw/mp;
          }
        }
        outParameters.emplace_back(val);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Function: Execute function call9. */

void Function_round::executeFunctionCall9(uint columns,uint rows,std::vector<std::vector<double>>& inParameters,const std::vector<double>& extParameters,std::vector<double>& outParameters)
{
  try
  {
    uint sz = columns*rows;
    outParameters.reserve(sz);

    if (inParameters.size() == 1  &&  extParameters.size() == 1)
    {
      // No integer cast: with negative decimals the multiplier is a fraction
      double mp = pow(10,(int)extParameters[0]);

      for (uint s=0; s<sz; s++)
      {
        double val = ParamValueMissing;
        if (mp != ParamValueMissing  &&  s < inParameters[0].size())
        {
          double val1 = inParameters[0][s];
          if (val1 != ParamValueMissing)
          {
            auto  nw = (Int64)std::llround(val1*mp);
            val = (double)nw/mp;
          }
        }
        outParameters.emplace_back(val);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}




/*! \brief Function: Duplicate. */

Function* Function_round::duplicate()
{
  try
  {
    return (Function*)new Function_round(*this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}






}  // namespace Functions
}  // namespace SmartMet
