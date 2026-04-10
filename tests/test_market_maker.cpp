#include <gtest/gtest.h>
#include "mm/MarketMaker.hpp"
#include "portfolio/Portfolio.hpp"
#include "execution/MatchingEngine.hpp"
#include "events/EventDispatcher.hpp"

using namespace mm;
using namespace portfolio;
using namespace execution;
using namespace events;

TEST(MarketMakerTest, SimpleQuotingLogic) {
    EventDispatcher dispatcher;
    Portfolio portfolio;
    MatchingEngine matching_engine(dispatcher);
    
    MarketMakerConfig config;
    config.base_spread_edge = 0.01;
    config.volatility_penalty = 0.0;
    config.inventory_skew_factor = 0.0;
    config.vega_skew_factor = 0.0;
    config.tick_size = 0.005;
    config.stale_threshold_seconds = 3.0;

    MarketMaker market_maker(portfolio, matching_engine, config);
    dispatcher.subscribe(&market_maker);

    // Simulate MarketDataEvent
    pricing::MarketData md;
    md.mark_price = 100.0;
    md.underlying_price = 1000.0;
    MarketDataEvent event1(1.0, "BTC-OPT", md);
    
    dispatcher.push_event(std::make_unique<MarketDataEvent>(event1));
    dispatcher.dispatch_all();

    // Verify quotes were generated
    const auto& quotes = market_maker.get_active_quotes();
    ASSERT_EQ(quotes.size(), 1);
    ASSERT_TRUE(quotes.find("BTC-OPT") != quotes.end());
    
    auto active_quote = quotes.at("BTC-OPT");
    ASSERT_GT(active_quote.bid_order_id, 0);
    ASSERT_GT(active_quote.ask_order_id, 0);
    ASSERT_EQ(active_quote.last_update_time, 1.0);
}

TEST(MarketMakerTest, StaleOrderCancellation) {
    EventDispatcher dispatcher;
    Portfolio portfolio;
    MatchingEngine matching_engine(dispatcher);
    
    MarketMakerConfig config;
    config.base_spread_edge = 0.01;
    config.stale_threshold_seconds = 3.0;
    
    MarketMaker market_maker(portfolio, matching_engine, config);
    dispatcher.subscribe(&market_maker);

    // 1. Initial MarketDataEvent at T=1.0s
    pricing::MarketData md1;
    md1.mark_price = 100.0;
    md1.underlying_price = 1000.0;
    dispatcher.push_event(std::make_unique<MarketDataEvent>(1.0, "BTC-OPT-1", md1));
    dispatcher.dispatch_all();

    ASSERT_EQ(market_maker.get_active_quotes().size(), 1);

    // 2. Another MarketDataEvent for a DIFFERENT instrument at T=2.0s
    pricing::MarketData md2;
    md2.mark_price = 200.0;
    dispatcher.push_event(std::make_unique<MarketDataEvent>(2.0, "BTC-OPT-2", md2));
    dispatcher.dispatch_all();

    // Both should be active (1.0s difference < 3.0s)
    ASSERT_EQ(market_maker.get_active_quotes().size(), 2);

    // 3. Another MarketDataEvent for the second instrument at T=5.0s
    // This should trigger stale check. 
    // BTC-OPT-1 is at 1.0s, so diff is 4.0s (> 3.0s) -> Should be cancelled.
    // BTC-OPT-2 gets updated to 5.0s
    dispatcher.push_event(std::make_unique<MarketDataEvent>(5.0, "BTC-OPT-2", md2));
    dispatcher.dispatch_all();

    const auto& quotes = market_maker.get_active_quotes();
    ASSERT_EQ(quotes.size(), 1);
    ASSERT_TRUE(quotes.find("BTC-OPT-2") != quotes.end());
    ASSERT_TRUE(quotes.find("BTC-OPT-1") == quotes.end());
}
