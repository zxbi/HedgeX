#include "hedging/DeltaHedger.hpp"
#include "events/Event.hpp"
#include <cmath>
#include <iostream>

namespace hedging {

DeltaHedger::DeltaHedger(portfolio::Portfolio& portfolio, 
                         ::execution::MatchingEngine& matching_engine,
                         const std::string& underlying_instrument,
                         double threshold)
    : portfolio_(portfolio), 
      matching_engine_(matching_engine), 
      underlying_instrument_(underlying_instrument),
      threshold_(threshold) {}

void DeltaHedger::on_event(const events::Event* event) {
    if (event->type == events::EventType::MARKET_DATA) {
        auto md_event = static_cast<const events::MarketDataEvent*>(event);
        // Only evaluate hedge when we get a market update for the underlying
        if (md_event->instrument == underlying_instrument_) {
            double spot_price = md_event->data.mark_price;
            if (spot_price == 0.0 && md_event->data.bid_price > 0 && md_event->data.ask_price > 0) {
                spot_price = (md_event->data.bid_price + md_event->data.ask_price) / 2.0;
            }
            if (spot_price > 0.0) {
                evaluate_hedge(spot_price, md_event->timestamp);
            }
        }
    } else if (event->type == events::EventType::FILL) {
        auto fill_event = static_cast<const events::FillEvent*>(event);
        // Update our underlying position if the fill is for the hedge instrument
        if (fill_event->instrument == underlying_instrument_) {
            if (fill_event->side == ::execution::OrderSide::Buy) {
                current_underlying_position_ += fill_event->fill_qty;
            } else {
                current_underlying_position_ -= fill_event->fill_qty;
            }
        }
    }
}

void DeltaHedger::evaluate_hedge(double spot_price, double timestamp) {
    // Calculate the target delta we want to neutralize
    double portfolio_delta = portfolio_.net_delta();
    
    // For OKX BTC-USD-SWAP inverse contract, 1 contract = $100 USD.
    // The delta is typically in BTC. 
    // If we have a delta of +1 BTC, we need to short 1 BTC worth of contracts.
    // How many contracts is 1 BTC? 
    // Contract Value in BTC = 100 / Price
    // Number of contracts = Target BTC / (100 / Price) = (Target BTC * Price) / 100
    // So if target is -portfolio_delta BTC:
    // Target position (in contracts) = (-portfolio_delta * spot_price) / 100.0
    
    double target_underlying_pos = 0.0;
    if (underlying_instrument_.find("SWAP") != std::string::npos || 
        underlying_instrument_.find("USD-") != std::string::npos) {
        // Inverse contract logic (assuming $100 contract multiplier for BTC)
        // TODO: This could be configurable or fetched from instrument spec.
        double contract_multiplier = 100.0; 
        target_underlying_pos = (-portfolio_delta * spot_price) / contract_multiplier;
    } else {
        // Linear contract logic (1 contract = 1 BTC)
        target_underlying_pos = -portfolio_delta; 
    }
    
    double diff = target_underlying_pos - current_underlying_position_;

    if (std::fabs(diff) < threshold_) {
        return; // No trade required
    }

    // Generate hedge order
    ::execution::Order hedge_order;
    hedge_order.id = next_order_id_++;
    hedge_order.instrument = underlying_instrument_;
    hedge_order.qty = std::fabs(diff);
    hedge_order.timestamp = timestamp;
    
    if (diff > 0) {
        hedge_order.side = ::execution::OrderSide::Buy;
        // Use mid price (or spot_price which falls back to mid price) for execution
        hedge_order.price = spot_price; 
    } else {
        hedge_order.side = ::execution::OrderSide::Sell;
        // Use mid price (or spot_price which falls back to mid price) for execution
        hedge_order.price = spot_price; 
    }

    matching_engine_.submit_order(hedge_order);
}

} 