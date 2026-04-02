#include <iostream>
#include <vector>
#include <memory>
#include <cassert>
#include <iomanip>

#include "events/EventDispatcher.hpp"
#include "events/Event.hpp"
#include "events/EventListener.hpp"
#include "events/FeedAdapter.hpp"

using namespace events;

class IntegrationListener : public EventListener {
public:
    double last_timestamp = 0.0;
    int market_data_count = 0;
    int public_trade_count = 0;

    void on_event(const Event* event) override {
        // Assert chronological ordering
        if (last_timestamp > 0.0) {
            if (event->timestamp < last_timestamp) {
                std::cerr << "OUT OF ORDER EVENT DETECTED!\n"
                          << "Previous timestamp: " << std::fixed << std::setprecision(6) << last_timestamp << "\n"
                          << "Current timestamp:  " << std::fixed << std::setprecision(6) << event->timestamp << "\n";
            }
            assert(event->timestamp >= last_timestamp && "Events must be dispatched in chronological order");
        }
        last_timestamp = event->timestamp;

        if (event->type == EventType::MARKET_DATA) {
            market_data_count++;
            const auto* md_event = static_cast<const MarketDataEvent*>(event);
            std::cout << "[MarketDataEvent] " << md_event->instrument 
                      << " | Bid: " << std::fixed << std::setprecision(4) << md_event->data.bid_price 
                      << " | Ask: " << std::fixed << std::setprecision(4) << md_event->data.ask_price
                      << " | Mark: " << std::fixed << std::setprecision(4) << md_event->data.mark_price;
            
            // If we have options greeks, print them
            if (md_event->data.mark_iv > 0.0) {
                std::cout << " | IV: " << md_event->data.mark_iv 
                          << " | Delta: " << md_event->data.delta
                          << " | Gamma: " << md_event->data.gamma
                          << " | Vega: " << md_event->data.vega
                          << " | Theta: " << md_event->data.theta;
            }
            
            std::cout << " | Time: " << std::fixed << std::setprecision(6) << md_event->timestamp << "\n";
        } 
        else if (event->type == EventType::PUBLIC_TRADE) {
            public_trade_count++;
            const auto* trade_event = static_cast<const PublicTradeEvent*>(event);
            std::cout << "[PublicTradeEvent] " << trade_event->instrument 
                      << " | Price: " << std::fixed << std::setprecision(4) << trade_event->price 
                      << " | Size: " << trade_event->size 
                      << " | Side: " << (trade_event->side == ::execution::OrderSide::Buy ? "Buy" : "Sell")
                      << " | Time: " << std::fixed << std::setprecision(6) << trade_event->timestamp << "\n";
        }
    }
};

void run_tardis_integration_test() {
    std::cout << "Starting Tardis Integration Test...\n";

    EventDispatcher dispatcher;
    IntegrationListener listener;
    dispatcher.subscribe(&listener);

    // Configure FeedAdapter to stream real data from Tardis
    // Empty symbols list will stream all instruments on Deribit.
    // The FeedAdapter will filter to process only BTC options.
    sim::SimConfig config;
    config.exchange = "deribit";
    config.start_time_iso = "2025-06-01T00:00:00.000Z";
    config.symbols = {}; // Test on all available BTC option instruments

    FeedAdapter feed_adapter(dispatcher, config);

    if (!feed_adapter.initialize()) {
        std::cerr << "Failed to initialize FeedAdapter.\n";
        assert(false);
    }

    std::cout << "Streaming data (processing up to 20000 lines)...\n";
    
    int lines_processed = 0;
    int max_lines = 20000; 

    // Inject a dummy internal event in the future to ensure priority queue interleaving works
    // 2024-01-01T00:00:00.000Z is roughly timestamp 1704067200000000 in microseconds (tardis uses microseconds)
    // We will just push a TimerEvent with a very high timestamp so it stays in queue
    dispatcher.push_event(std::make_unique<TimerEvent>(1e16));

    while (lines_processed < max_lines) {
        if (!feed_adapter.process_next_message()) {
            std::cout << "End of stream reached early at line " << lines_processed << "\n";
            break;
        }
        lines_processed++;
    }

    // Dispatch any remaining events that the FeedAdapter might not have reached via dispatch_until
    dispatcher.dispatch_all();

    std::cout << "\nTest Summary:\n";
    std::cout << "Total Lines Processed: " << lines_processed << "\n";
    std::cout << "Market Data Events Received: " << listener.market_data_count << "\n";
    std::cout << "Public Trade Events Received: " << listener.public_trade_count << "\n";

    assert(listener.market_data_count > 0 && "Should have received market data events");
    // We might not get trade events in the first 2000 lines depending on market activity,
    // but usually on Deribit BTC-PERP we do. We won't strictly assert trades > 0 to avoid flaky tests,
    // but we will log it.
    
    std::cout << "\nTardis Integration Test PASSED!\n";
}

int main() {
    run_tardis_integration_test();
    return 0;
}
