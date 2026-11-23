#include "Function_sub.h"
#include <grid-files/grid/Typedefs.h>
#include <macgyver/Exception.h>
#include <string>
#include <vector>
#include "Function.h"


namespace SmartMet
{
namespace Functions
{


/*! \brief Function: Constructor. */

Function_sub::Function_sub()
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

Function_sub::Function_sub(const Function_sub& function)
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

Function_sub::~Function_sub()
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

float Function_sub::executeFunctionCall1(std::vector<float>& parameters)
{
  try
  {
    if (parameters.size() == 2)
    {
      if (parameters[0] != ParamValueMissing  &&  parameters[1] != ParamValueMissing)
        return parameters[0] - parameters[1];
      return ParamValueMissing;
    }

    throw Fmi::Exception(BCP, "The parameters vector should contain only two values!");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Function: Execute function call1. */

double Function_sub::executeFunctionCall1(std::vector<double>& parameters)
{
  try
  {
    if (parameters.size() == 2)
    {
      if (parameters[0] != ParamValueMissing && parameters[1] != ParamValueMissing)
        return parameters[0] - parameters[1];
      return ParamValueMissing;
    }

    throw Fmi::Exception(BCP, "The parameters vector should contain only two values!");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Function: Execute function call9. */

void Function_sub::executeFunctionCall9(uint /*columns*/,uint /*rows*/,std::vector<std::vector<float>>& inParameters,const std::vector<double>& extParameters,std::vector<float>& outParameters)
{
  try
  {
    if (inParameters.size() == 2)
    {
      uint len = inParameters[0].size();
      outParameters.reserve(len);

      for (uint t=0; t<len; t++)
      {
        double a = inParameters[0][t];
        double b = ParamValueMissing;
        if (t < inParameters[1].size())
          b = inParameters[1][t];

        if (a != ParamValueMissing  &&  b != ParamValueMissing)
        {
          float c = a-b;
          outParameters.emplace_back(c);
        }
        else
        {
          outParameters.emplace_back(ParamValueMissing);
        }
      }
      return;
    }

    if (inParameters.size() == 1  &&  extParameters.size() == 1)
    {
      double b = extParameters[0];
      uint len = inParameters[0].size();
      outParameters.reserve(len);

      for (uint t=0; t<len; t++)
      {
        double a = inParameters[0][t];

        if (a != ParamValueMissing)
        {
          float c = a-b;
          outParameters.emplace_back(c);
        }
        else
        {
          outParameters.emplace_back(ParamValueMissing);
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Function: Execute function call9. */

void Function_sub::executeFunctionCall9(uint /*columns*/,uint /*rows*/,std::vector<std::vector<double>>& inParameters,const std::vector<double>& extParameters,std::vector<double>& outParameters)
{
  try
  {
    if (inParameters.size() == 2)
    {
      uint len = inParameters[0].size();
      outParameters.reserve(len);

      for (uint t=0; t<len; t++)
      {
        double a = inParameters[0][t];
        double b = ParamValueMissing;
        if (t < inParameters[1].size())
          b = inParameters[1][t];

        if (a != ParamValueMissing  &&  b != ParamValueMissing)
        {
          float c = a-b;
          outParameters.emplace_back(c);
        }
        else
        {
          outParameters.emplace_back(ParamValueMissing);
        }
      }
      return;
    }

    if (inParameters.size() == 1  &&  extParameters.size() == 1)
    {
      double b = extParameters[0];
      uint len = inParameters[0].size();
      outParameters.reserve(len);

      for (uint t=0; t<len; t++)
      {
        double a = inParameters[0][t];

        if (a != ParamValueMissing)
        {
          float c = a-b;
          outParameters.emplace_back(c);
        }
        else
        {
          outParameters.emplace_back(ParamValueMissing);
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Function: Duplicate. */

Function* Function_sub::duplicate()
{
  try
  {
    return (Function*)new Function_sub(*this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}






}  // namespace Functions
}  // namespace SmartMet
