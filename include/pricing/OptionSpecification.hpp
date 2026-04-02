#ifndef OPTION_SPECIFICATION_HPP
#define OPTION_SPECIFICATION_HPP

#include "core/Types.hpp"
using namespace std;

/*
 * OptionSpecification holds basic option instrument data:
 *  - type (call/put)
 *  - strike price
 *  - maturity (in years)
 */

namespace pricing {
    struct OptionSpecification {
        core::OptionType type;
        double strike;
        double expiration_time; // Absolute expiration timestamp
        double sigma;           // Implied volatility for this specific option

        OptionSpecification(core::OptionType t = core::OptionType::Call,
                            double k = 100.0,
                            double exp_time = 0.5,
                            double vol = 0.2)
            : type(t), strike(k), expiration_time(exp_time), sigma(vol) {}
    };
} 

#endif 