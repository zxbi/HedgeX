#ifndef DELTAHEDGER_HPP
#define DELTAHEDGER_HPP

#include "portfolio/Portfolio.hpp"
#include "execution/MatchingEngine.hpp"
#include "events/EventListener.hpp"
#include "events/Event.hpp"
#include <string>
#include <cstdint>

/*
 * DeltaHedger manages the underlying position to neutralize portfolio delta.
 * It listens to MarketData events to evaluate hedge needs, and FillEvents to
 * update its underlying position.
 *
 * Strategy: threshold-based rebalancing (trade only when |target_delta - current| > threshold)
 */

namespace hedging {
    class DeltaHedger : public events::EventListener {
    public:
        DeltaHedger(portfolio::Portfolio& portfolio, 
                    ::execution::MatchingEngine& matching_engine,
                    const std::string& underlying_instrument = "BTC-PERP",
                    double threshold = 0.01);

        void on_event(const events::Event* event) override;

        double get_underlying_position() const { return current_underlying_position_; }

    private:
        portfolio::Portfolio& portfolio_;
        ::execution::MatchingEngine& matching_engine_;
        std::string underlying_instrument_;
        double threshold_;
        double current_underlying_position_{0.0};
        uint64_t next_order_id_{1000000}; // Distinguish hedge orders from strategy orders

        void evaluate_hedge(double spot_price, double timestamp);
    };
} 

#endif 