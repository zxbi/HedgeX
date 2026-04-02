#pragma once

#include <map>
#include <vector>
#include <string>
#include <functional>

namespace market {

struct PriceLevel {
    double price;
    double size;
};

class OrderBook {
public:
    OrderBook() = default;

    // Updates the book: if size > 0, inserts/updates the level; if size == 0, removes the level.
    void update_bid(double price, double size) {
        if (size > 0.0) {
            bids_[price] = size;
        } else {
            bids_.erase(price);
        }
    }

    void update_ask(double price, double size) {
        if (size > 0.0) {
            asks_[price] = size;
        } else {
            asks_.erase(price);
        }
    }

    double get_best_bid() const {
        if (bids_.empty()) return 0.0;
        return bids_.begin()->first;
    }

    double get_best_ask() const {
        if (asks_.empty()) return 0.0;
        return asks_.begin()->first;
    }

    double get_mid() const {
        double bid = get_best_bid();
        double ask = get_best_ask();
        if (bid > 0.0 && ask > 0.0) return (bid + ask) / 2.0;
        return 0.0;
    }

    // Retrieve the top N levels (useful if we want to pass deeper data to HedgeX)
    std::vector<PriceLevel> get_top_bids(size_t n) const {
        std::vector<PriceLevel> levels;
        levels.reserve(std::min(n, bids_.size()));
        size_t count = 0;
        for (auto it = bids_.begin(); it != bids_.end() && count < n; ++it, ++count) {
            levels.push_back({it->first, it->second});
        }
        return levels;
    }

    std::vector<PriceLevel> get_top_asks(size_t n) const {
        std::vector<PriceLevel> levels;
        levels.reserve(std::min(n, asks_.size()));
        size_t count = 0;
        for (auto it = asks_.begin(); it != asks_.end() && count < n; ++it, ++count) {
            levels.push_back({it->first, it->second});
        }
        return levels;
    }

    void clear() {
        bids_.clear();
        asks_.clear();
    }

private:
    // Bids are sorted descending (highest price first)
    std::map<double, double, std::greater<double>> bids_;
    // Asks are sorted ascending (lowest price first)
    std::map<double, double, std::less<double>> asks_;
};

} // namespace market
