#include "mm/MarketMaker.hpp"
#include <cmath>

using namespace std;

namespace mm {
    MarketMaker::MarketMaker(portfolio::Portfolio& portfolio,
                             ::execution::MatchingEngine& matching_engine,
                             double spread_pct,
                             double stale_threshold_seconds)
        : portfolio_(portfolio),
          matching_engine_(matching_engine),
          spread_pct_(spread_pct),
          stale_threshold_seconds_(stale_threshold_seconds) {}

    void MarketMaker::on_event(const events::Event* event) {
        if (event->type == events::EventType::MARKET_DATA) {
            auto md_event = static_cast<const events::MarketDataEvent*>(event);
            handle_market_data(md_event);
            
            // Check for stale orders every time we get market data
            // In a real system, this might be driven by a TimerEvent
            check_stale_orders(md_event->timestamp);
        }
    }

    void MarketMaker::handle_market_data(const events::MarketDataEvent* event) {
        const std::string& instrument = event->instrument;
        const auto& md = event->data;

        // Skip spreads (BTC-FS, BTC-DS, etc.) or any non-standard instruments
        if (instrument.find("-FS-") != std::string::npos || 
            instrument.find("-DS-") != std::string::npos ||
            instrument.find("-SPR-") != std::string::npos ||
            instrument.find("_") != std::string::npos) {
            return;
        }
        
        // Skip non-options (like BTC-PERP) if we only want to quote options
        // For simplicity, we quote whatever comes in, except spreads handled above.
        
        // Use portfolio to silence unused warning (in future, we use it for skewing)
        (void)portfolio_;
        
        double mid = md.mark_price;
        if (mid == 0.0 && md.ask_price > 0 && md.bid_price > 0) {
            mid = (md.ask_price + md.bid_price) / 2.0;
        }

        if (mid <= 0) return; // Cannot quote without a valid mid

        // Cancel existing quotes for this instrument
        auto it = active_quotes_.find(instrument);
        if (it != active_quotes_.end()) {
            if (it->second.bid_order_id > 0) {
                matching_engine_.cancel_order(it->second.bid_order_id);
            }
            if (it->second.ask_order_id > 0) {
                matching_engine_.cancel_order(it->second.ask_order_id);
            }
        }

        // Calculate simple symmetrical quotes
        // TODO: Implement advanced multi-instrument quoting logic
        // - Adjusting quotes based on portfolio-level Greek exposures
        // - Skewing quotes based on specific instrument inventory
        // - Dynamic spreading based on volatility
        double half_spread = mid * spread_pct_ * 0.5;
        double bid_price = mid - half_spread;
        double ask_price = mid + half_spread;

        // Create new orders
        execution::Order bid_order;
        bid_order.id = next_order_id_++;
        bid_order.instrument = instrument;
        bid_order.side = execution::OrderSide::Buy;
        bid_order.price = bid_price;
        bid_order.qty = 1.0; // Default size
        bid_order.timestamp = event->timestamp;

        execution::Order ask_order;
        ask_order.id = next_order_id_++;
        ask_order.instrument = instrument;
        ask_order.side = execution::OrderSide::Sell;
        ask_order.price = ask_price;
        ask_order.qty = 1.0; // Default size
        ask_order.timestamp = event->timestamp;

        // Submit to matching engine
        matching_engine_.submit_order(bid_order);
        matching_engine_.submit_order(ask_order);

        // Track active quotes
        ActiveQuotes quotes;
        quotes.bid_order_id = bid_order.id;
        quotes.ask_order_id = ask_order.id;
        quotes.last_update_time = event->timestamp;
        active_quotes_[instrument] = quotes;
    }

    void MarketMaker::check_stale_orders(double current_time) {
        for (auto it = active_quotes_.begin(); it != active_quotes_.end(); ) {
            // Check if time elapsed exceeds threshold (assuming timestamps are in seconds or we scale appropriately)
            // If timestamps are in nanoseconds/milliseconds, this needs adjustment. 
            // Assuming seconds for simulation logic right now based on typical Unix timestamps
            // In Tardis data, it's microseconds. We'll divide by 1e6 to convert current_time to seconds for diff
            double diff_seconds = (current_time - it->second.last_update_time);
            
            // If the timestamps are huge (e.g. microseconds from epoch), convert to seconds. 
            // For safety, let's assume they might be standard seconds or microseconds.
            // A simple heuristic: if time > 1e10, it's probably micro/milli.
            if (current_time > 1e10) {
                diff_seconds = (current_time - it->second.last_update_time) / 1e6;
            }

            if (diff_seconds > stale_threshold_seconds_) {
                // Cancel stale orders
                if (it->second.bid_order_id > 0) matching_engine_.cancel_order(it->second.bid_order_id);
                if (it->second.ask_order_id > 0) matching_engine_.cancel_order(it->second.ask_order_id);
                
                // Remove from active tracking
                it = active_quotes_.erase(it);
            } else {
                ++it;
            }
        }
    }
} 