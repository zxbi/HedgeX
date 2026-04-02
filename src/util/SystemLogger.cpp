#include "util/SystemLogger.hpp"
#include <iomanip>
#include <sstream>
#include <cstdlib>
#include <iostream>
#include <map>

namespace util {

static std::string side_to_string(execution::OrderSide side) {
    return side == execution::OrderSide::Buy ? "Buy" : "Sell";
}

static std::string status_to_string(execution::OrderStatus status) {
    switch (status) {
        case execution::OrderStatus::NEW: return "NEW";
        case execution::OrderStatus::PARTIALLY_FILLED: return "PARTIALLY_FILLED";
        case execution::OrderStatus::FILLED: return "FILLED";
        case execution::OrderStatus::CANCELED: return "CANCELED";
        case execution::OrderStatus::REJECTED: return "REJECTED";
        default: return "UNKNOWN";
    }
}

SystemLogger::SystemLogger(const std::string& output_dir, const portfolio::Portfolio& portfolio)
    : portfolio_(portfolio),
      output_dir_(output_dir),
      trades_csv_(output_dir + "/trades.csv"),
      orders_csv_(output_dir + "/orders.csv"),
      pnl_csv_(output_dir + "/pnl.csv"),
      greeks_csv_(output_dir + "/greeks.csv"),
      positions_csv_(output_dir + "/positions.csv")
{
    // Write Headers
    trades_csv_.write_header({"Timestamp", "OrderID", "Instrument", "Side", "FillPrice", "FillQty"});
    orders_csv_.write_header({"Timestamp", "OrderID", "Instrument", "Side", "Price", "Qty", "FilledQty", "Status"});
    pnl_csv_.write_header({"Timestamp", "RealizedPnL", "UnrealizedPnL", "TotalPnL"});
    greeks_csv_.write_header({"Timestamp", "NetDelta", "NetGamma", "NetVega", "NetTheta", "NetRho"});
    positions_csv_.write_header({"Timestamp", "Tenor", "NetPosition", "MarkPrice"});
}

void SystemLogger::on_event(const events::Event* event) {
    // Initialize last_pnl_log_time_ on the very first event
    if (last_pnl_log_time_ == 0.0 && event->timestamp > 0.0) {
        last_pnl_log_time_ = event->timestamp;
    }

    if (event->type == events::EventType::ORDER_UPDATE) {
        auto ord_event = static_cast<const events::OrderUpdateEvent*>(event);
        const auto& ord = ord_event->order;
        orders_csv_.write_row({
            std::to_string(event->timestamp),
            std::to_string(ord.id),
            ord.instrument,
            side_to_string(ord.side),
            std::to_string(ord.price),
            std::to_string(ord.qty),
            std::to_string(ord.filled_qty),
            status_to_string(ord.status)
        });
    }
    else if (event->type == events::EventType::FILL) {
        auto fill_event = static_cast<const events::FillEvent*>(event);
        trades_csv_.write_row({
            std::to_string(event->timestamp),
            std::to_string(fill_event->order_id),
            fill_event->instrument,
            side_to_string(fill_event->side),
            std::to_string(fill_event->fill_price),
            std::to_string(fill_event->fill_qty)
        });
    }

    // Log PnL periodically or on every event? 
    // To not overload the disk, let's log PnL every 1,000,000 microseconds (1 second) in simulation time
    if (event->timestamp - last_pnl_log_time_ >= pnl_log_interval_) {
        auto& pf = const_cast<portfolio::Portfolio&>(portfolio_);
        
        double rpnl = pf.get_realized_pnl();
        double upnl = pf.get_unrealized_pnl();
        double tpnl = pf.get_total_pnl();

        pnl_csv_.write_row({
            std::to_string(event->timestamp),
            std::to_string(rpnl),
            std::to_string(upnl),
            std::to_string(tpnl)
        });
        
        // Log Greeks
        greeks_csv_.write_row({
            std::to_string(event->timestamp),
            std::to_string(pf.net_delta()),
            std::to_string(pf.net_gamma()),
            std::to_string(pf.net_vega()),
            std::to_string(pf.net_theta()),
            std::to_string(pf.net_rho())
        });
        
        // Log Positions by Tenor
        std::map<std::string, double> tenor_positions;
        std::map<std::string, double> tenor_mark_prices;
        
        for (const auto& [inst, pos] : pf.positions()) {
            double mark_price = 0.0;
            auto it = pf.market_data().find(inst);
            if (it != pf.market_data().end() && it->second.mark_price > 0) {
                mark_price = it->second.mark_price;
            }

            // Split instrument name by '-'
            std::vector<std::string> parts;
            std::stringstream ss(inst);
            std::string part;
            while (std::getline(ss, part, '-')) {
                parts.push_back(part);
            }

            std::string tenor = "UNKNOWN";
            if (parts.size() >= 5 && parts[1] == "USD") {
                // OKX Options: BTC-USD-250601-100000-C
                tenor = parts[2];
            } else if (parts.size() >= 4 && parts[1] != "USD") {
                // Deribit Options: BTC-250601-100000-C
                tenor = parts[1];
            } else if (parts.size() >= 3 && parts[2] == "SWAP") {
                // OKX Perp: BTC-USD-SWAP
                tenor = "HEDGE";
            } else if (parts.size() >= 2 && (parts[1] == "PERPETUAL" || parts[1] == "PERP")) {
                // Deribit Perp: BTC-PERPETUAL
                tenor = "HEDGE";
            } else {
                tenor = "HEDGE"; // Fallback
            }

            tenor_positions[tenor] += pos.quantity;
            // For mark price, we just keep the last one we see for that tenor
            if (mark_price > 0.0) {
                tenor_mark_prices[tenor] = mark_price;
            }
        }
        
        for (const auto& [tenor, qty] : tenor_positions) {
            double m_price = tenor_mark_prices[tenor];
            positions_csv_.write_row({
                std::to_string(event->timestamp),
                tenor,
                std::to_string(qty),
                std::to_string(m_price)
            });
        }
        
        last_pnl_log_time_ = event->timestamp;
    }
}

void SystemLogger::flush() {
    // If we have some time logged, force a final output write using that last time
    if (last_pnl_log_time_ > 0.0) {
        auto& pf = const_cast<portfolio::Portfolio&>(portfolio_);
        
        double rpnl = pf.get_realized_pnl();
        double upnl = pf.get_unrealized_pnl();
        double tpnl = pf.get_total_pnl();

        pnl_csv_.write_row({
            std::to_string(last_pnl_log_time_),
            std::to_string(rpnl),
            std::to_string(upnl),
            std::to_string(tpnl)
        });
        
        greeks_csv_.write_row({
            std::to_string(last_pnl_log_time_),
            std::to_string(pf.net_delta()),
            std::to_string(pf.net_gamma()),
            std::to_string(pf.net_vega()),
            std::to_string(pf.net_theta()),
            std::to_string(pf.net_rho())
        });
    }
}

void SystemLogger::plot_results() const {
    // Attempt to run from build/ directory
    std::string script_path = "../scripts/plot_results.py";
    // If not found, try current directory
    if (std::system("test -f ../scripts/plot_results.py") != 0) {
        script_path = "scripts/plot_results.py";
    }
    
    std::string cmd = "python3 " + script_path + " --dir " + output_dir_;
    std::cout << "Running plot script: " << cmd << std::endl;
    int ret = std::system(cmd.c_str());
    if (ret != 0) {
        std::cerr << "Warning: Plot script failed with code " << ret << std::endl;
    }
}

} // namespace util
