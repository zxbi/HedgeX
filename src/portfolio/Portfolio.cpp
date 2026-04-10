#include "portfolio/Portfolio.hpp"
#include "pricing/BlackScholes.hpp"
#include <iostream>
#include <sstream>
#include <vector>

namespace portfolio {

    // Helper to parse instrument name to OptionSpecification
    static pricing::OptionSpecification parse_instrument_to_spec(const std::string& instrument_name) {
        pricing::OptionSpecification spec;
        if (instrument_name.empty()) return spec;

        // E.g. BTC-26DEC25-160000-P
        if (instrument_name.back() == 'C') {
            spec.type = core::OptionType::Call;
        } else if (instrument_name.back() == 'P') {
            spec.type = core::OptionType::Put;
        }

        // Parse strike
        size_t last_dash = instrument_name.find_last_of('-');
        if (last_dash != std::string::npos && last_dash > 0) {
            size_t second_last_dash = instrument_name.find_last_of('-', last_dash - 1);
            if (second_last_dash != std::string::npos) {
                std::string strike_str = instrument_name.substr(second_last_dash + 1, last_dash - second_last_dash - 1);
                try {
                    spec.strike = std::stod(strike_str);
                } catch (...) {
                    spec.strike = 0.0;
                }
            }
        }
        return spec;
    }

    void Portfolio::on_event(const events::Event* event) {
        if (event->type == events::EventType::MARKET_DATA) {
            auto md_event = static_cast<const events::MarketDataEvent*>(event);
            
            // Ignore spreads and combined instruments
            if (md_event->instrument.find("-FS-") != std::string::npos || 
                md_event->instrument.find("-DS-") != std::string::npos ||
                md_event->instrument.find("-SPR-") != std::string::npos ||
                md_event->instrument.find("_") != std::string::npos) {
                return;
            }
            
            update_market_data(md_event->instrument, md_event->data);
        } else if (event->type == events::EventType::INSTRUMENT_EXPIRED) {
            auto exp_event = static_cast<const events::InstrumentExpiredEvent*>(event);
            
            // Settle position if it exists
            auto it_pos = positions_.find(exp_event->instrument);
            if (it_pos != positions_.end()) {
                double qty = it_pos->second.quantity;
                if (std::abs(qty) > 1e-9) {
                    double mark_price = 0.0;
                    auto it_md = market_cache_.find(exp_event->instrument);
                    if (it_md != market_cache_.end()) {
                        mark_price = it_md->second.mark_price;
                    }
                    // Realize PnL by closing out the position at the last known mark price
                    update_position(exp_event->instrument, it_pos->second.spec, -qty, mark_price);
                }
            }
            remove_instrument(exp_event->instrument);
        } else if (event->type == events::EventType::FILL) {
            auto fill_event = static_cast<const events::FillEvent*>(event);
            
            // Ignore spreads and combined instruments
            if (fill_event->instrument.find("-FS-") != std::string::npos || 
                fill_event->instrument.find("-DS-") != std::string::npos ||
                fill_event->instrument.find("-SPR-") != std::string::npos ||
                fill_event->instrument.find("_") != std::string::npos) {
                return;
            }

            // Calculate cash flow and quantity change
            double qty_change = fill_event->fill_qty;
            if (fill_event->side == ::execution::OrderSide::Sell) {
                qty_change = -qty_change;
            }
            
            pricing::OptionSpecification spec;
            // Only parse if it's an option, otherwise leave it empty (for underlying like BTC-PERP)
            if (fill_event->instrument.find("-C") != std::string::npos || 
                fill_event->instrument.find("-P") != std::string::npos) {
                spec = parse_instrument_to_spec(fill_event->instrument);
            }
            
            update_position(fill_event->instrument, spec, qty_change, fill_event->fill_price);
        }
    }

    void Portfolio::update_position(const std::string& instrument_name, const pricing::OptionSpecification& spec, double qty_change, double fill_price) {
        // Guard against garbage fill prices
        if (instrument_name.find("-C") == std::string::npos && instrument_name.find("-P") == std::string::npos) {
            if (fill_price > 0.0 && fill_price < 100.0) {
                std::cerr << "WARNING: Extreme low fill_price (" << fill_price 
                          << ") detected for " << instrument_name << ". ";
                
                // Try to use the last known mark price as a fallback
                auto it = market_cache_.find(instrument_name);
                if (it != market_cache_.end() && it->second.mark_price >= 100.0) {
                    std::cerr << "Using last known mark price: " << it->second.mark_price << std::endl;
                    fill_price = it->second.mark_price;
                } else {
                    std::cerr << "No valid fallback price. Ignoring trade PnL." << std::endl;
                    fill_price = 0.0; // This will bypass the realized PnL calc
                }
            }
        }

        if (positions_.find(instrument_name) != positions_.end()) {
            auto& pos = positions_[instrument_name];
            double old_qty = pos.quantity;
            double new_qty = old_qty + qty_change;
            
            // Check if we are increasing or decreasing the position
            if ((old_qty > 0 && qty_change > 0) || (old_qty < 0 && qty_change < 0)) {
                // Increasing position: average the cost
                double total_cost = std::abs(old_qty) * pos.average_cost + std::abs(qty_change) * fill_price;
                double calculated_avg_cost = total_cost / std::abs(new_qty);
                if (!std::isnan(calculated_avg_cost) && !std::isinf(calculated_avg_cost)) {
                    pos.average_cost = calculated_avg_cost;
                } else {
                    pos.average_cost = fill_price;
                }
                pos.quantity = new_qty;
            } else {
                // Decreasing position: calculate realized PnL
                double closed_qty = std::min(std::abs(old_qty), std::abs(qty_change));
                double direction_multiplier = (old_qty > 0) ? 1.0 : -1.0;
                
                bool is_option = (instrument_name.find("-C") != std::string::npos || instrument_name.find("-P") != std::string::npos);
                double realized = 0.0;
                
                if (is_option) {
                    // Linear PnL in BTC for Options
                    realized = (fill_price - pos.average_cost) * closed_qty * direction_multiplier;
                } else {
                    // Inverse PnL in BTC for Swaps/Perps
                    double multiplier = (instrument_name.find("PERPETUAL") != std::string::npos) ? 10.0 : 100.0;
                    if (pos.average_cost > 0.0 && fill_price > 0.0) {
                        realized = closed_qty * direction_multiplier * multiplier * (1.0 / pos.average_cost - 1.0 / fill_price);
                    }
                }
                
                if (!std::isnan(realized) && !std::isinf(realized)) {
                    // Safety check against extremely large values which indicate bad data
                    if (std::abs(realized) < 1e10) {
                        realized_pnl_ += realized;
                    }
                }
                
                if (std::abs(new_qty) < 1e-9) {
                    // Position fully closed
                    positions_.erase(instrument_name);
                } else if ((old_qty > 0 && new_qty < 0) || (old_qty < 0 && new_qty > 0)) {
                    // Position reversed direction (e.g. was long 1, sold 2 -> now short 1)
                    pos.quantity = new_qty;
                    pos.average_cost = fill_price; // New cost basis is the fill price of the reversing trade
                } else {
                    // Partially closed, average cost remains the same
                    pos.quantity = new_qty;
                }
            }
        } else {
            if (std::abs(qty_change) >= 1e-9) {
                OptionPosition pos;
                pos.spec = spec;
                pos.quantity = qty_change;
                pos.average_cost = fill_price > 0.0 ? fill_price : 0.0;
                positions_[instrument_name] = pos;
            }
        }
    }

    std::optional<portfolio::OptionPosition> Portfolio::get_position(const std::string& instrument_name) const {
        auto it = positions_.find(instrument_name);
        if (it != positions_.end()) {
            return it->second;
        }
        return std::nullopt;
    }

    void Portfolio::update_market_data(const std::string& instrument_name, const pricing::MarketData& data) {
        market_cache_[instrument_name] = data;
    }

    std::optional<pricing::MarketData> Portfolio::get_market_data(const std::string& instrument_name) const {
        auto it = market_cache_.find(instrument_name);
        if (it != market_cache_.end()) {
            return it->second;
        }
        return std::nullopt;
    }

    void Portfolio::remove_instrument(const std::string& instrument_name) {
        positions_.erase(instrument_name);
        market_cache_.erase(instrument_name);
    }

    double Portfolio::get_unrealized_pnl() const {
        double unrealized = 0.0;
        for (const auto& [name, pos] : positions_) {
            auto it = market_cache_.find(name);
            if (it != market_cache_.end()) {
                // Use mark price or mid price for valuation
                double price = it->second.mark_price;
                if (price == 0.0 && it->second.bid_price > 0 && it->second.ask_price > 0) {
                    price = (it->second.bid_price + it->second.ask_price) / 2.0;
                }
                
                // Unrealized PnL calculation
                if (price > 0.0) {
                    bool is_option = (name.find("-C") != std::string::npos || name.find("-P") != std::string::npos);
                    double current_unrealized = 0.0;
                    if (is_option) {
                        // Linear PnL in BTC for Options
                        current_unrealized = (price - pos.average_cost) * pos.quantity;
                    } else {
                        // Inverse PnL in BTC for Swaps/Perps
                        double multiplier = (name.find("PERPETUAL") != std::string::npos) ? 10.0 : 100.0;
                        if (pos.average_cost > 0.0 && price > 0.0) {
                            current_unrealized = pos.quantity * multiplier * (1.0 / pos.average_cost - 1.0 / price);
                        }
                    }
                    
                    if (!std::isnan(current_unrealized) && !std::isinf(current_unrealized)) {
                        // Safety check against extremely large values which indicate bad data
                        if (std::abs(current_unrealized) < 1e10) {
                            unrealized += current_unrealized;
                        }
                    }
                }
            }
        }
        return unrealized;
    }

    double Portfolio::get_total_pnl() const {
        return realized_pnl_ + get_unrealized_pnl();
    }

    double Portfolio::net_delta() const {
        double total_delta = 0.0;
        for (const auto& [name, pos] : positions_) {
            auto it = market_cache_.find(name);
            if (it != market_cache_.end()) {
                total_delta += (it->second.delta * pos.quantity); 
            }
        }
        return total_delta;
    }

    double Portfolio::net_gamma() const {
        double total_gamma = 0.0;
        for (const auto& [name, pos] : positions_) {
            auto it = market_cache_.find(name);
            if (it != market_cache_.end()) {
                total_gamma += (it->second.gamma * pos.quantity); 
            }
        }
        return total_gamma;
    }

    double Portfolio::net_vega() const {
        double total_vega = 0.0;
        for (const auto& [name, pos] : positions_) {
            auto it = market_cache_.find(name);
            if (it != market_cache_.end()) {
                total_vega += (it->second.vega * pos.quantity); 
            }
        }
        return total_vega;
    }

    double Portfolio::net_theta() const {
        double total_theta = 0.0;
        for (const auto& [name, pos] : positions_) {
            auto it = market_cache_.find(name);
            if (it != market_cache_.end()) {
                total_theta += (it->second.theta * pos.quantity); 
            }
        }
        return total_theta;
    }

    double Portfolio::net_rho() const {
        double total_rho = 0.0;
        for (const auto& [name, pos] : positions_) {
            auto it = market_cache_.find(name);
            if (it != market_cache_.end()) {
                total_rho += (it->second.rho * pos.quantity); 
            }
        }
        return total_rho;
    }

} // namespace portfolio
