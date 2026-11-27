#pragma once

#include <grid-files/common/Typedefs.h>
#include "Function.h"


namespace SmartMet
{
namespace Functions
{


// ====================================================================================
/*! \brief Counts how many ensemble members have a value outside the specified [min, max] range.
 *
 *  Missing values (ParamValueMissing, -16777216) are compared as numbers and so count as
 *  outside the range, unlike in IN_COUNT, which does not count them. OUT_COUNT is therefore not
 *  the member count minus IN_COUNT near the edges of the data. This is the intended behaviour. */
// ====================================================================================

class Function_outCount : public Function
{
  public:
                      Function_outCount();
                      Function_outCount(const Function_outCount& function);
    ~Function_outCount() override;
    Function_outCount& operator=(const Function_outCount&) = default;

    // Type 1: Takes one or several parameters, returns one value
    float     executeFunctionCall1(std::vector<float>& parameters) override;
    double    executeFunctionCall1(std::vector<double>& parameters) override;

    // Type 9: Takes 1 to N vectors and returns one vector
    void      executeFunctionCall9(uint columns,uint rows,std::vector<std::vector<float>>& inParameters,const std::vector<double>& extParameters,std::vector<float>& outParameters) override;
    void      executeFunctionCall9(uint columns,uint rows,std::vector<std::vector<double>>& inParameters,const std::vector<double>& extParameters,std::vector<double>& outParameters) override;

    Function* duplicate() override;
};


}  // namespace Functions
}  // namespace SmartMet
