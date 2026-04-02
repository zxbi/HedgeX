#pragma once

namespace pricing {

/**
 * @brief Represents the dynamic market data and exchange-provided Greeks for an instrument.
 * This is updated continuously from market data feeds (e.g., Tardis).
 */
struct MarketData {
    double timestamp;         // Time of the update
    double underlying_price;  // Spot or future price
    double mark_price;        // Exchange mark price
    double ask_price;
    double bid_price;
    double mark_iv;           // Implied Volatility
    double ask_iv;
    double bid_iv;
    
    
    // Exchange-provided Greeks
    double delta;
    double gamma;
    double vega;
    double theta;
    double rho;

    MarketData()
        : timestamp(0.0), underlying_price(0.0), mark_price(0.0),
          ask_price(0.0), bid_price(0.0), mark_iv(0.0),
          delta(0.0), gamma(0.0), vega(0.0), theta(0.0), rho(0.0) {}
};

} // namespace pricing