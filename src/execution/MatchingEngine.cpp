#include "execution/MatchingEngine.hpp"
#include <iostream>
#include <algorithm>

namespace execution {

MatchingEngine::MatchingEngine(events::EventDispatcher& dispatcher)
    : dispatcher_(dispatcher) {}

void MatchingEngine::submit_order(const Order& order) {
    // Basic queue position simulation:
    // Ideally we would query BookBuilder to find the total volume ahead of us.
    // For now, we will add it to our tracking map and set an initial queue position.
    // (If we have L2 data in MarketData, we can refine this. For now, assume queue_position = 0 or some estimate)
    Order new_order = order;
    
    // In a real simulation with full L2, we would calculate queue_position based on book size at 'price'.
    // We'll leave it as 0.0 for now, meaning we are front of queue (or queue position logic can be added later).
    new_order.status = OrderStatus::NEW;
    
    active_orders_[new_order.instrument].push_back(new_order);
    
    // Emit OrderUpdateEvent to acknowledge placement
    dispatcher_.push_event(std::make_unique<events::OrderUpdateEvent>(new_order.timestamp, new_order));
}

void MatchingEngine::cancel_order(uint64_t order_id) {
    for (auto& pair : active_orders_) {
        auto& orders = pair.second;
        auto it = std::find_if(orders.begin(), orders.end(), [order_id](const Order& o) {
            return o.id == order_id;
        });

        if (it != orders.end()) {
            it->status = OrderStatus::CANCELED;
            dispatcher_.push_event(std::make_unique<events::OrderUpdateEvent>(dispatcher_.current_time(), *it));
            orders.erase(it);
            return;
        }
    }
}

void MatchingEngine::on_event(const events::Event* event) {
    if (event->type == events::EventType::PUBLIC_TRADE) {
        handle_public_trade(static_cast<const events::PublicTradeEvent*>(event));
    } else if (event->type == events::EventType::MARKET_DATA) {
        handle_market_data(static_cast<const events::MarketDataEvent*>(event));
    }
}

void MatchingEngine::handle_public_trade(const events::PublicTradeEvent* event) {
    auto it = active_orders_.find(event->instrument);
    if (it == active_orders_.end()) return;

    auto& orders = it->second;
    for (auto ord_it = orders.begin(); ord_it != orders.end(); ) {
        Order& ord = *ord_it;

        // Check if trade price touches our order price
        bool price_hit = false;
        if (ord.side == OrderSide::Buy && event->price <= ord.price) price_hit = true;
        if (ord.side == OrderSide::Sell && event->price >= ord.price) price_hit = true;

        if (price_hit) {
            // Reduce queue position
            ord.queue_position -= event->size;

            if (ord.queue_position <= 0.0) {
                // Queue cleared, we are filled
                double available_qty = event->size;
                if (ord.queue_position < 0.0) {
                    available_qty = -ord.queue_position; // Only the portion that crossed 0
                }

                double remaining_ord_qty = ord.qty - ord.filled_qty;
                double fill_qty = std::min(available_qty, remaining_ord_qty);

                if (fill_qty > 0) {
                    execute_fill(ord, fill_qty, ord.price, event->timestamp);
                    // Adjust queue_position back to 0 so subsequent trades fill remaining if any
                    ord.queue_position = 0.0;
                }
            }
        }

        if (ord.status == OrderStatus::FILLED) {
            ord_it = orders.erase(ord_it);
        } else {
            ++ord_it;
        }
    }
}

void MatchingEngine::handle_market_data(const events::MarketDataEvent* event) {
    // Check for immediate crossing of the spread (e.g. we placed a bid higher than the ask)
    auto it = active_orders_.find(event->instrument);
    if (it == active_orders_.end()) return;

    auto& orders = it->second;
    for (auto ord_it = orders.begin(); ord_it != orders.end(); ) {
        Order& ord = *ord_it;
        bool immediate_fill = false;
        double fill_price = ord.price;

        if (ord.side == OrderSide::Buy && event->data.ask_price > 0 && ord.price >= event->data.ask_price) {
            immediate_fill = true;
            fill_price = event->data.ask_price;
        } else if (ord.side == OrderSide::Sell && event->data.bid_price > 0 && ord.price <= event->data.bid_price) {
            immediate_fill = true;
            fill_price = event->data.bid_price;
        }

        if (immediate_fill) {
            double fill_qty = ord.qty - ord.filled_qty;
            execute_fill(ord, fill_qty, fill_price, event->timestamp);
        }

        if (ord.status == OrderStatus::FILLED) {
            ord_it = orders.erase(ord_it);
        } else {
            ++ord_it;
        }
    }
}

void MatchingEngine::execute_fill(Order& order, double fill_qty, double fill_price, double timestamp) {
    order.filled_qty += fill_qty;
    
    if (order.filled_qty >= order.qty - 1e-8) {
        order.status = OrderStatus::FILLED;
        order.filled_qty = order.qty;
    } else {
        order.status = OrderStatus::PARTIALLY_FILLED;
    }

    // Emit FillEvent
    dispatcher_.push_event(std::make_unique<events::FillEvent>(
        timestamp, order.id, order.instrument, fill_price, fill_qty, order.side
    ));

    // Emit OrderUpdateEvent
    dispatcher_.push_event(std::make_unique<events::OrderUpdateEvent>(timestamp, order));
}

} // namespace execution
