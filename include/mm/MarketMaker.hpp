#ifndef MARKETMAKER_HPP
#define MARKETMAKER_HPP

#include <vector>
#include <string>
#include <unordered_map>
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

    class MarketMaker : public events::EventListener {
    public:
        MarketMaker(portfolio::Portfolio& portfolio,
                    ::execution::MatchingEngine& matching_engine,
                    double spread_pct = 0.01,
                    double stale_threshold_seconds = 3.0);
        
        // Inherited via EventListener
        void on_event(const events::Event* event) override;

        // For testing/inspection
        const std::unordered_map<std::string, ActiveQuotes>& get_active_quotes() const {
            return active_quotes_;
        }

    private:
        portfolio::Portfolio& portfolio_;
        ::execution::MatchingEngine& matching_engine_;
        double spread_pct_;
        double stale_threshold_seconds_;
        
        std::unordered_map<std::string, ActiveQuotes> active_quotes_;
        uint64_t next_order_id_ = 1;

        void handle_market_data(const events::MarketDataEvent* event);
        void check_stale_orders(double current_time);
    };
} 

#endif 