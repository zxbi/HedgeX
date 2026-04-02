#include <iostream>
#include <vector>
#include <memory>
#include <cassert>
#include <iomanip>

#include "events/EventDispatcher.hpp"
#include "events/Event.hpp"
#include "events/EventListener.hpp"
#include "events/FeedAdapter.hpp"
#include "execution/MatchingEngine.hpp"
#include "portfolio/Portfolio.hpp"

using namespace events;

class OrderTrackerListener : public EventListener {
public:
    ::execution::MatchingEngine& matching_engine;
    ::portfolio::Portfolio& portfolio;
    int instruments_traded = 0;
    std::unordered_set<std::string> traded_instruments;
    int fill_count = 0;

    OrderTrackerListener(::execution::MatchingEngine& me, ::portfolio::Portfolio& pf) : matching_engine(me), portfolio(pf) {}

    void on_event(const Event* event) override {
        if (event->type == EventType::MARKET_DATA && instruments_traded < 5) {
            const auto* md_event = static_cast<const MarketDataEvent*>(event);
            
            if (traded_instruments.find(md_event->instrument) == traded_instruments.end()) {
                // Only place orders for actual options that likely have frequent updates
                bool is_option = (md_event->instrument.find("-C") != std::string::npos || 
                                  md_event->instrument.find("-P") != std::string::npos) &&
                                  md_event->instrument.find("_PERP") == std::string::npos;
                
                if (is_option && md_event->data.bid_price > 0 && md_event->data.ask_price > 0) {
                    traded_instruments.insert(md_event->instrument);
                    instruments_traded++;
                    
                    std::cout << "\n>>> [Strategy] Received first Market Data for " << md_event->instrument 
                              << ". Bid: " << md_event->data.bid_price 
                              << ", Ask: " << md_event->data.ask_price << "\n";

                    uint64_t base_id = instruments_traded * 10;
                    ::execution::Order buy_agg(base_id + 1, md_event->instrument, ::execution::OrderSide::Buy, 5.0, md_event->data.ask_price * 1.05, md_event->timestamp);
                    ::execution::Order sell_pas(base_id + 2, md_event->instrument, ::execution::OrderSide::Sell, 10.0, md_event->data.ask_price * 1.5, md_event->timestamp);
                    ::execution::Order buy_pas(base_id + 3, md_event->instrument, ::execution::OrderSide::Buy, 2.0, md_event->data.bid_price, md_event->timestamp);

                    matching_engine.submit_order(buy_agg);
                    matching_engine.submit_order(sell_pas);
                    matching_engine.submit_order(buy_pas);
                }
            }
        }
        else if (event->type == EventType::FILL) {
            const auto* fill_event = static_cast<const FillEvent*>(event);
            std::cout << "\n=== [FILL EVENT] ==="
                      << "\n Order ID : " << fill_event->order_id
                      << "\n Instrument: " << fill_event->instrument
                      << "\n Side     : " << (fill_event->side == ::execution::OrderSide::Buy ? "Buy" : "Sell")
                      << "\n Fill Qty : " << fill_event->fill_qty
                      << "\n Fill Px  : " << fill_event->fill_price
                      << "\n====================\n\n";
            fill_count++;

            // Wait until the end of the event loop step to see the portfolio's updated PnL, or just let portfolio handle it via its own on_event
        }
        else if (event->type == EventType::ORDER_UPDATE) {
            const auto* update = static_cast<const OrderUpdateEvent*>(event);
            std::string status_str;
            switch(update->order.status) {
                case ::execution::OrderStatus::NEW: status_str = "NEW"; break;
                case ::execution::OrderStatus::PARTIALLY_FILLED: status_str = "PARTIALLY_FILLED"; break;
                case ::execution::OrderStatus::FILLED: status_str = "FILLED"; break;
                case ::execution::OrderStatus::CANCELED: status_str = "CANCELED"; break;
                case ::execution::OrderStatus::REJECTED: status_str = "REJECTED"; break;
            }
            std::cout << "[OrderUpdate] Order " << update->order.id << " status changed to " << status_str 
                      << " (Filled: " << update->order.filled_qty << "/" << update->order.qty << ")\n";
        }
    }
};

void run_matching_engine_test() {
    std::cout << "Starting Matching Engine Integration Test...\n";

    EventDispatcher dispatcher;
    ::execution::MatchingEngine matching_engine(dispatcher);
    ::portfolio::Portfolio portfolio;
    OrderTrackerListener tracker(matching_engine, portfolio);

    // Subscribe both the MatchingEngine and our Strategy Tracker
    dispatcher.subscribe(&matching_engine);
    dispatcher.subscribe(&tracker);
    dispatcher.subscribe(&portfolio);

    // Configure FeedAdapter to stream real data from Tardis
    sim::SimConfig config;
    config.exchange = "deribit";
    config.start_time_iso = "2025-06-01T00:00:00.000Z";
    config.symbols = {}; // Filter to process only BTC options internally in FeedAdapter

    FeedAdapter feed_adapter(dispatcher, config);

    if (!feed_adapter.initialize()) {
        std::cerr << "Failed to initialize FeedAdapter.\n";
        assert(false);
    }

    std::cout << "Streaming data (processing up to 50000 lines)...\n";
    
    int lines_processed = 0;
    int max_lines = 50000; 

    while (lines_processed < max_lines) {
        if (!feed_adapter.process_next_message()) {
            break;
        }
        lines_processed++;

        // Important: dispatch events after parsing each line to ensure real-time feedback
        dispatcher.dispatch_all();
    }

    std::cout << "\nTest Finished. Processed " << lines_processed << " messages.\n";
    std::cout << "Total Fills Received: " << tracker.fill_count << "\n";
    
    std::cout << "\n=== [PORTFOLIO SUMMARY] ===\n";
    std::cout << "Realized PnL:   " << std::fixed << std::setprecision(6) << portfolio.get_realized_pnl() << "\n";
    std::cout << "Unrealized PnL: " << portfolio.get_unrealized_pnl() << "\n";
    std::cout << "Total PnL:      " << portfolio.get_total_pnl() << "\n";
    std::cout << "Active Positions:\n";
    for (const auto& [inst, pos] : portfolio.positions()) {
        std::cout << "  " << inst << ": " << pos.quantity << "\n";
    }
    std::cout << "===========================\n";

    assert(tracker.instruments_traded > 0 && "Orders should have been placed");
    assert(tracker.fill_count > 0 && "At least one aggressive order should have been filled");
}

int main() {
    run_matching_engine_test();
    return 0;
}
