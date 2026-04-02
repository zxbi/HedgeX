#pragma once

#include "market/OrderBook.hpp"
#include "pricing/MarketData.hpp"
#include <unordered_map>
#include <string>
#include <optional>

namespace market {

class BookBuilder {
public:
    BookBuilder() = default;

    // Parses a single NDJSON line from Tardis incremental_book_L2 feed.
    // If the line updates an instrument's top of book (or mid), it returns a populated MarketData object.
    // If it's a deep level update that doesn't change the best bid/ask, or if parsing fails, returns std::nullopt.
    std::optional<pricing::MarketData> process_incremental_message(const std::string& json_line);

    // Processes a single L2 update (e.g. from a CSV row).
    // Returns MarketData if the top-of-book changed.
    std::optional<pricing::MarketData> process_l2_update(
        const std::string& instrument,
        double timestamp,
        bool is_snapshot,
        bool is_bid,
        double price,
        double amount
    );

    std::optional<pricing::MarketData> process_greeks_update(
        const std::string& instrument,
        double timestamp,
        double mark_price,
        double mark_iv,
        double underlying_price,
        double delta,
        double gamma,
        double vega,
        double theta,
        double rho
    );

    // Fetches an initial orderbook snapshot from Tardis HTTP API for a specific time T,
    // and initializes the orderbook for the given instrument.
    bool initialize_from_snapshot(const std::string& exchange, const std::string& symbol, const std::string& timestamp);

    // Returns a reference to the current order book for a given instrument
    const OrderBook* get_book(const std::string& instrument) const {
        auto it = books_.find(instrument);
        if (it != books_.end()) {
            return &it->second;
        }
        return nullptr;
    }

    // Removes an instrument's book (e.g., when it expires)
    void remove_book(const std::string& instrument) {
        books_.erase(instrument);
        latest_market_data_.erase(instrument);
    }

private:
    std::unordered_map<std::string, OrderBook> books_;
    std::unordered_map<std::string, pricing::MarketData> latest_market_data_;
    
    // Simple helper to extract string value for a key in JSON
    std::optional<std::string> extract_string(const std::string& json, const std::string& key) const;
    
    // Simple helper to extract double value for a key in JSON
    std::optional<double> extract_double(const std::string& json, const std::string& key) const;
    
    // Parses a nested array of [price, size] pairs for bids or asks
    void parse_and_apply_levels(const std::string& json, const std::string& key, OrderBook& book, bool is_bid);
};

} // namespace market
