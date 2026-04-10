#ifndef MARKETMAKER_HPP
#define MARKETMAKER_HPP

#include <vector>
#include <string>
#include <unordered_map>
#include <deque>
#include "portfolio/Portfolio.hpp"
#include "events/EventListener.hpp"
#include "events/Event.hpp"
#include "execution/MatchingEngine.hpp"

/*
 * MarketMaker: 
 * Quotes multi-instrument based on current market data and portfolio state.
 * Event-driven: listens to market data to update quotes and cancels stale quotes.
 */

namespace mm {
    struct ActiveQuotes {
        uint64_t bid_order_id = 0;
        uint64_t ask_order_id = 0;
        double last_update_time = 0.0;
    };

    struct MarketMakerConfig {
        double base_spread_edge = 0.0;
        double volatility_penalty = 1.0;
        double inventory_skew_factor = 0.001;
        double vega_skew_factor = 0.001;
        double min_allowed_distance_bps = 5.0; // Minimum distance from mid in basis points (e.g. 5 bps = 0.0005)
        double tick_size = 0.0005; // Fixed tick size for rounding prices
        double stale_threshold_seconds = 3.0;
    };

    class MarketMaker : public events::EventListener {
    public:
        MarketMaker(portfolio::Portfolio& portfolio,
                    ::execution::MatchingEngine& matching_engine,
                    const MarketMakerConfig& config = MarketMakerConfig());
        
        // Inherited via EventListener
        void on_event(const events::Event* event) override;

        // For testing/inspection
        const std::unordered_map<std::string, ActiveQuotes>& get_active_quotes() const {
            return active_quotes_;
        }

    private:
        portfolio::Portfolio& portfolio_;
        ::execution::MatchingEngine& matching_engine_;
        MarketMakerConfig config_;
        
        std::unordered_map<std::string, ActiveQuotes> active_quotes_;
        uint64_t next_order_id_ = 1;

        std::deque<std::pair<double, double>> underlying_price_history_; // <timestamp_sec, underlying_price>
        double current_rv_ = 0.0;

        void handle_market_data(const events::MarketDataEvent* event);
        void check_stale_orders(double current_time);
        void update_realized_volatility(double timestamp_ms, double underlying_price);
    };
} 

#endif 