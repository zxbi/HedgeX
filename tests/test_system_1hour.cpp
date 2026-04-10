#include <gtest/gtest.h>
#include "events/EventDispatcher.hpp"
#include "events/FeedAdapter.hpp"
#include "sim/Simulator.hpp"
#include "portfolio/Portfolio.hpp"
#include "execution/MatchingEngine.hpp"
#include "mm/MarketMaker.hpp"
#include "hedging/DeltaHedger.hpp"
#include "util/SystemLogger.hpp"
#include <iostream>
#include <cmath>
#include <filesystem>

using namespace events;
using namespace portfolio;
using namespace mm;
using namespace hedging;
using namespace util;

TEST(SystemTest, OneHourRealDataSimulation) {
    // Ensure output directory exists
    std::filesystem::create_directories("test_logs");

    EventDispatcher dispatcher;
    Portfolio portfolio;
    ::execution::MatchingEngine matching_engine(dispatcher);
    
    // Spread 2%, Stale threshold 3.0s
    mm::MarketMakerConfig config;
    config.base_spread_edge = 0.02;
    config.stale_threshold_seconds = 3.0;
    MarketMaker market_maker(portfolio, matching_engine, config);
    
    // Hedger threshold 1.0 delta
    DeltaHedger hedger(portfolio, matching_engine, "BTC-PERP", 1.0);

    SystemLogger logger("test_logs", portfolio);

    dispatcher.subscribe(&portfolio);
    dispatcher.subscribe(&matching_engine);
    dispatcher.subscribe(&market_maker);
    dispatcher.subscribe(&hedger);
    dispatcher.subscribe(&logger);

    sim::SimConfig cfg;
    cfg.exchange = "deribit";
    // Empty symbols means all instruments
    cfg.symbols = {};
    cfg.start_time_iso = "2025-06-01T00:00:00.000Z";
    cfg.historical_data_file = ""; // Use API stream directly
    
    FeedAdapter feed(dispatcher, cfg);
    ASSERT_TRUE(feed.initialize());

    // 1 hour in milliseconds
    double duration_ms = 60.0 * 60.0 * 1000.0; 
    
    std::cout << "Starting 1-hour real data system simulation from Tardis..." << std::endl;

    // Small helper to track the current time from events so we can stop after 1 hour
    class TimeTracker : public events::EventListener {
    public:
        double first_timestamp = 0.0;
        double current_timestamp = 0.0;
        
        void on_event(const events::Event* event) override {
            if (first_timestamp == 0.0 && event->timestamp > 0) {
                first_timestamp = event->timestamp;
            }
            if (event->timestamp > current_timestamp) {
                current_timestamp = event->timestamp;
            }
        }
    };
    
    TimeTracker time_tracker;
    dispatcher.subscribe(&time_tracker);

    int event_count = 0;
    while (feed.process_next_message()) {
        event_count++;
        // process_next_message pushes events to dispatcher but doesn't dispatch them.
        // We dispatch them immediately
        dispatcher.dispatch_all();
        
        if (time_tracker.first_timestamp > 0) {
            double elapsed_ms = (time_tracker.current_timestamp - time_tracker.first_timestamp) / 1000.0; // Tardis feed sends timestamps in microseconds
            if (elapsed_ms >= duration_ms) {
                std::cout << "1 hour of real data processed. Stopping simulation." << std::endl;
                break;
            }
        }
        
        if (event_count % 1000000 == 0) {
            std::cout << "Processed " << event_count << " events. Current elapsed: " 
                      << ((time_tracker.current_timestamp - time_tracker.first_timestamp) / 1e6) << " seconds." << std::endl;
        }
    }
    
    std::cout << "Simulation completed. Events processed: " << event_count << std::endl;
    std::cout << "Total PnL: " << portfolio.get_total_pnl() << std::endl;
    
    logger.flush();
    
    // Verify files were generated
    ASSERT_TRUE(std::filesystem::exists("test_logs/trades.csv"));
    ASSERT_TRUE(std::filesystem::exists("test_logs/orders.csv"));
    ASSERT_TRUE(std::filesystem::exists("test_logs/pnl.csv"));
    ASSERT_TRUE(std::filesystem::exists("test_logs/greeks.csv"));
    ASSERT_TRUE(std::filesystem::exists("test_logs/positions.csv"));
    
    // Plot the results
    logger.plot_results();
}
