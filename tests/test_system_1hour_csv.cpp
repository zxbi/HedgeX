#include <gtest/gtest.h>
#include "events/EventDispatcher.hpp"
#include "events/FeedAdapter_csv.hpp"
#include "portfolio/Portfolio.hpp"
#include "hedging/DeltaHedger.hpp"
#include "mm/MarketMaker.hpp"
#include "execution/MatchingEngine.hpp"
#include "util/SystemLogger.hpp"
#include "sim/SimulationConfig.hpp"
#include "util/Logger.hpp"

#include <iostream>
#include <filesystem>
#include <memory>
#include <cstdlib>

using namespace events;
using namespace portfolio;
using namespace hedging;
using namespace mm;
using namespace execution;
using namespace util;

// A simple mock to generate underlying market data from options underlying price
class MockUnderlyingFeed : public EventListener {
public:
    MockUnderlyingFeed(EventDispatcher& d, const std::string& underlying_inst) 
        : dispatcher_(d), underlying_inst_(underlying_inst) {}

    void on_event(const Event* event) override {
        if (event->type == EventType::MARKET_DATA) {
            auto md_event = static_cast<const MarketDataEvent*>(event);
            if (md_event->instrument != underlying_inst_ && md_event->data.underlying_price > 0.0) {
                if (md_event->data.underlying_price != last_underlying_price_) {
                    last_underlying_price_ = md_event->data.underlying_price;
                    
                    pricing::MarketData underlying_md;
                    underlying_md.mark_price = last_underlying_price_;
                    underlying_md.bid_price = last_underlying_price_ - 0.5;
                    underlying_md.ask_price = last_underlying_price_ + 0.5;
                    underlying_md.underlying_price = last_underlying_price_;
                    
                    dispatcher_.push_event(std::make_unique<MarketDataEvent>(
                        md_event->timestamp, underlying_inst_, underlying_md));
                }
            }
        }
    }
private:
    EventDispatcher& dispatcher_;
    std::string underlying_inst_;
    double last_underlying_price_ = 0.0;
};

TEST(SystemTest, RunOneHourCSVBacktest) {
    // 1. Setup Configuration
    sim::SimulationConfig config;
    // Set the path to the merged CSV file
    config.historical_data_file = "/Users/alex/Desktop/OMM/HedgeX/data/merged_L2_2025-06-01_BTC.csv.gz";
    
    // Read Target Tenor from environment, default to 250627
    const char* env_tenor = std::getenv("TARGET_TENOR");
    config.target_tenor = env_tenor ? env_tenor : "250627";
    
    // We expect the simulator to auto-construct "BTC-USD-<tenor>" as the hedge instrument
    // but we can explicitly pass it here for the DeltaHedger construction
    std::string hedge_inst = "BTC-USD-" + config.target_tenor;
    config.hedge_instrument = hedge_inst;
    
    // 2. Setup Core Components
    EventDispatcher dispatcher;
    Portfolio portfolio;
    MatchingEngine matching_engine(dispatcher);
    SystemLogger logger("test_logs", portfolio);
    
    // 3. Setup Trading Logic
    DeltaHedger hedger(portfolio, matching_engine, hedge_inst);
    mm::MarketMakerConfig mm_config;
    mm_config.base_spread_edge = 0.01;
    mm_config.stale_threshold_seconds = 3.0;
    MarketMaker market_maker(portfolio, matching_engine, mm_config);
    MockUnderlyingFeed mock_feed(dispatcher, hedge_inst);

    // 4. Setup CSV Feed Adapter
    FeedAdapter_csv feed_adapter(dispatcher, config);
    ASSERT_TRUE(feed_adapter.initialize()) << "Failed to initialize CSV feed adapter";

    // 5. Register Listeners
    dispatcher.subscribe(&mock_feed);
    dispatcher.subscribe(&hedger);
    dispatcher.subscribe(&market_maker);
    dispatcher.subscribe(&matching_engine);
    dispatcher.subscribe(&portfolio);
    dispatcher.subscribe(&logger);

    std::cout << "Starting 1-Hour CSV Backtest Simulation..." << std::endl;
    
    // 6. Run Simulation loop
    size_t msg_count = 0;
    long long event_count = 0;
    
    // One hour is 3.6 billion microseconds
    const double ONE_HOUR_US = 3600000000.0;
    long long start_timestamp = 0;
    
    while (feed_adapter.process_next_message()) {
        msg_count++;
        
        // Dispatch pending events
        while (dispatcher.has_events()) {
            auto event = dispatcher.peek_event();
            if (event) {
                if (start_timestamp == 0) {
                    start_timestamp = event->timestamp;
                } else if (event->timestamp - start_timestamp > ONE_HOUR_US) {
                    std::cout << "Reached 1 hour of simulated time. Stopping." << std::endl;
                    goto simulation_end;
                }
            }
            
            // capture timestamp before consuming the event
            long long current_timestamp = event ? event->timestamp : 0;
            
            dispatcher.dispatch_next();
            event_count++;
            
            if (event_count % 100000 == 0 && start_timestamp > 0) {
                std::cout << "Processed " << event_count << " events. Simulated time elapsed: " 
                          << (current_timestamp - start_timestamp) / 1000000.0 << "s" << std::endl;
            }
        }
    }

simulation_end:
    std::cout << "Simulation completed. Messages read: " << msg_count << ", Events processed: " << event_count << std::endl;
    std::cout << "Total PnL: " << portfolio.get_total_pnl() << std::endl;
    
    // Ensure all logs are written to disk
    logger.flush();
    
    // 7. Verify Results
    ASSERT_TRUE(std::filesystem::exists("test_logs/trades.csv"));
    ASSERT_TRUE(std::filesystem::exists("test_logs/orders.csv"));
    ASSERT_TRUE(std::filesystem::exists("test_logs/pnl.csv"));
    ASSERT_TRUE(std::filesystem::exists("test_logs/greeks.csv"));
    ASSERT_TRUE(std::filesystem::exists("test_logs/positions.csv"));
}
