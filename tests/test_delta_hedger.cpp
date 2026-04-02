#include <gtest/gtest.h>
#include <cmath>

#include "hedging/ThresholdHedging.hpp"
#include "hedging/DeltaHedger.hpp"
#include "execution/Order.hpp"
#include "portfolio/Portfolio.hpp"
#include "execution/MatchingEngine.hpp"
#include "events/EventDispatcher.hpp"

using namespace std;
using namespace hedging;

/*
 * Tests DeltaHedger logic.
 */
TEST(DeltaHedgerTest, EventDrivenHedgingLogic) {
    events::EventDispatcher dispatcher;
    portfolio::Portfolio portfolio;
    execution::MatchingEngine matching_engine(dispatcher);

    // DeltaHedger with threshold 0.5
    DeltaHedger dh(portfolio, matching_engine, "BTC-PERP", 0.5);

    // Add an option position with delta to the portfolio
    // Assume we have 10 contracts of a call option, each with delta 0.3
    // Total net delta = 3.0
    pricing::OptionSpecification spec;
    spec.type = core::OptionType::Call;
    spec.strike = 100000;
    
    portfolio.update_position("BTC-26DEC25-100000-C", spec, 10.0, 5000.0);
    
    // Simulate market data for the option to set its greek
    pricing::MarketData option_md;
    option_md.delta = 0.3;
    portfolio.update_market_data("BTC-26DEC25-100000-C", option_md);

    ASSERT_NEAR(portfolio.net_delta(), 3.0, 1e-6);
    
    // Target underlying position should be -3.0 (to neutralize delta)
    // Send MarketDataEvent for BTC-PERP to trigger hedge
    pricing::MarketData pmd;
    pmd.bid_price = 90000;
    pmd.ask_price = 90010;
    pmd.mark_price = 90005;
    events::MarketDataEvent perp_md(0.0, "BTC-PERP", pmd);
    
    // The hedger should submit a Sell order for 3.0 BTC-PERP
    // We can't easily intercept the order without a custom listener, 
    // but we can dispatch the event and let the matching engine fill it immediately!
    
    dispatcher.subscribe(&dh);
    dispatcher.subscribe(&matching_engine);
    
    dispatcher.push_event(std::make_unique<events::MarketDataEvent>(perp_md));
    dispatcher.dispatch_all();

    // Since it's a Sell order for 3.0 at 0.95 * spot = 85504.75, 
    // and matching engine only has MarketData for BTC-PERP (which hasn't been submitted to matching engine yet)
    // Actually, matching engine needs market data to fill. Let's send the market data to matching engine too.
    
    // Check if the underlying position in DeltaHedger updated to -3.0
    ASSERT_NEAR(dh.get_underlying_position(), -3.0, 1e-6);
}