#ifndef PORTFOLIO_HPP
#define PORTFOLIO_HPP

#include <unordered_map>
#include <string>
#include <optional>
#include "pricing/OptionSpecification.hpp"
#include "pricing/MarketData.hpp"
#include "events/EventListener.hpp"
#include "events/Event.hpp"

namespace portfolio {

    struct OptionPosition {
        pricing::OptionSpecification spec;
        double quantity = 0.0; // Positive for long, negative for short
        double average_cost = 0.0;
    };

    class Portfolio : public events::EventListener {
    public:
        Portfolio() = default;
        
        void on_event(const events::Event* event) override;

        // Position management
        void update_position(const std::string& instrument_name, const pricing::OptionSpecification& spec, double qty_change, double fill_price);
        std::optional<portfolio::OptionPosition> get_position(const std::string& instrument_name) const;

        // Market data cache management
        void update_market_data(const std::string& instrument_name, const pricing::MarketData& data);
        std::optional<pricing::MarketData> get_market_data(const std::string& instrument_name) const;
        void remove_instrument(const std::string& instrument_name);

        // PnL Calculation
        double get_realized_pnl() const { return realized_pnl_; }
        double get_unrealized_pnl() const;
        double get_total_pnl() const;

        // Fast O(N) aggregate exposure calculations using cached exchange Greeks
        double net_delta() const;
        double net_gamma() const;
        double net_vega() const;
        double net_theta() const;
        double net_rho() const;
        
        // Expose positions and market data for quoting and other portfolio operations
        const std::unordered_map<std::string, OptionPosition>& positions() const { return positions_; }
        const std::unordered_map<std::string, pricing::MarketData>& market_data() const { return market_cache_; }

    private:
        std::unordered_map<std::string, OptionPosition> positions_;
        std::unordered_map<std::string, pricing::MarketData> market_cache_;
        double realized_pnl_{0.0};
    };

}

#endif // PORTFOLIO_HPP
