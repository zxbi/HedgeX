#ifndef MATCHING_ENGINE_HPP
#define MATCHING_ENGINE_HPP

#include <unordered_map>
#include <vector>
#include <string>
#include <memory>
#include "events/EventListener.hpp"
#include "events/EventDispatcher.hpp"
#include "execution/Order.hpp"

namespace execution {

    class MatchingEngine : public events::EventListener {
    public:
        MatchingEngine(events::EventDispatcher& dispatcher);
        ~MatchingEngine() override = default;

        // Implement EventListener interface
        void on_event(const events::Event* event) override;

        // Strategy calls these to manage simulated orders
        void submit_order(const Order& order);
        void cancel_order(uint64_t order_id);

    private:
        events::EventDispatcher& dispatcher_;

        // Active orders mapped by instrument -> vector of orders
        // This makes it fast to iterate orders for a specific instrument when a trade/quote happens
        std::unordered_map<std::string, std::vector<Order>> active_orders_;

        // Helpers
        void handle_public_trade(const events::PublicTradeEvent* event);
        void handle_market_data(const events::MarketDataEvent* event);

        // Generates a FillEvent and updates/removes the order
        void execute_fill(Order& order, double fill_qty, double fill_price, double timestamp);
    };

} // namespace execution

#endif // MATCHING_ENGINE_HPP
