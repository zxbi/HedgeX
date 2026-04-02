#ifndef MM_QUOTE_GENERATOR_HPP
#define MM_QUOTE_GENERATOR_HPP

#include <utility> 
#include <cmath>  
#include "pricing/OptionSpecification.hpp"
#include "pricing/MarketData.hpp"

namespace mm {
    /*
    * QuoteGenerator:
    * Produces bid/ask option quotes for the market maker.
    * 
    * Typical model:
    *   mid = theoretical_price
    *   bid = mid - spread/2
    *   ask = mid + spread/2
    * 
    * spread may be dynamic depending on sigma, inventory, etc.
    */
    class QuoteGenerator {
    public:
        QuoteGenerator(double base_spread = 0.5)
            : base_spread_(base_spread) {}

        // Generate bid/ask quotes for an option given its market data
        std::pair<double, double> generate(
            const pricing::MarketData& md
        ) const {
            double mid = md.mark_price;
            if (mid == 0.0 && md.ask_price > 0 && md.bid_price > 0) {
                mid = (md.ask_price + md.bid_price) / 2.0;
            }
            const double half = base_spread_ * 0.5;
            return { 
                mid - half, 
                mid + half 
            };
        }

    private:
        double base_spread_;
    };
}

#endif 