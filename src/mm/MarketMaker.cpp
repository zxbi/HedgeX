#include "mm/MarketMaker.hpp"
#include <cmath>

using namespace std;

namespace mm {
    MarketMaker::MarketMaker(portfolio::Portfolio& portfolio,
                             ::execution::MatchingEngine& matching_engine,
                             const MarketMakerConfig& config)
        : portfolio_(portfolio),
          matching_engine_(matching_engine),
          config_(config) {}

    void MarketMaker::update_realized_volatility(double timestamp_ms, double underlying_price) {
        if (underlying_price <= 0.0) return;
        
        // Handle potentially different timestamp scales
        double timestamp_sec = timestamp_ms;
        if (timestamp_sec > 1e10) {
            timestamp_sec /= 1000.0;
            if (timestamp_sec > 1e10) {
                timestamp_sec /= 1000.0;
            }
        }

        // Sample at most once per second
        if (!underlying_price_history_.empty() && (timestamp_sec - underlying_price_history_.back().first) < 1.0) {
            return;
        }

        underlying_price_history_.push_back({timestamp_sec, underlying_price});

        // Remove elements older than 5 minutes (300 seconds)
        while (!underlying_price_history_.empty() && (timestamp_sec - underlying_price_history_.front().first) > 300.0) {
            underlying_price_history_.pop_front();
        }

        if (underlying_price_history_.size() < 2) {
            current_rv_ = 0.0;
            return;
        }

        double sum_log_returns = 0.0;
        double sum_sq_log_returns = 0.0;
        int n = 0;

        for (size_t i = 1; i < underlying_price_history_.size(); ++i) {
            double ret = std::log(underlying_price_history_[i].second / underlying_price_history_[i-1].second);
            sum_log_returns += ret;
            sum_sq_log_returns += ret * ret;
            n++;
        }

        double mean = sum_log_returns / n;
        double variance = (sum_sq_log_returns / n) - (mean * mean);
        if (variance < 0.0) variance = 0.0;

        // Annualize the volatility (assuming 1-second steps on average)
        // 31536000 seconds in a year
        current_rv_ = std::sqrt(variance) * std::sqrt(31536000.0);
    }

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
        // (void)portfolio_; // Now used below
        
        // Update 5-minute RV tracker
        update_realized_volatility(event->timestamp, md.underlying_price);

        // TODO: This mark_price could be extended by adding a Volatility Surface.
        // Instead of using the raw mark_price, we would read the implied volatility
        // from a calibrated surface and compute the theoretical fair value here.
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

        // Get Portfolio Risk
        auto pos_opt = portfolio_.get_position(instrument);
        double q_inst = pos_opt ? pos_opt->quantity : 0.0;
        double v_net = portfolio_.net_vega();

        // 1. Calculate Base Spread
        double base_half_spread = config_.base_spread_edge + (config_.volatility_penalty * current_rv_);

        // 2. Calculate Skew
        double skew = (config_.inventory_skew_factor * q_inst) + (config_.vega_skew_factor * v_net);

        // 3. Apply Distances
        double d_bid = base_half_spread + skew;
        double d_ask = base_half_spread - skew;

        // 4. Enforce Minimum Distance (5 bps = 0.0005)
        double min_dist = mid * (config_.min_allowed_distance_bps / 10000.0);
        d_bid = std::max(d_bid, min_dist);
        d_ask = std::max(d_ask, min_dist);

        // 5. Calculate Raw Prices
        double raw_bid = mid - d_bid;
        double raw_ask = mid + d_ask;

        // 6. Round to Tick Size (further from mid)
        double bid_price = std::floor(raw_bid / config_.tick_size) * config_.tick_size;
        double ask_price = std::ceil(raw_ask / config_.tick_size) * config_.tick_size;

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

            if (diff_seconds > config_.stale_threshold_seconds) {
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