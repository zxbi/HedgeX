#ifndef ORDER_HPP
#define ORDER_HPP

#include <string>
using namespace std;

/*
 * Simple order struct representing a trade in the underlying.
 */

namespace execution {
    enum class OrderSide { 
        Buy, 
        Sell 
    };

    enum class OrderStatus {
        NEW,
        PARTIALLY_FILLED,
        FILLED,
        CANCELED,
        REJECTED
    };

    struct Order {
        uint64_t id;
        std::string instrument;
        OrderSide side;
        double qty;
        double price;
        double filled_qty;
        double queue_position; // Position in the queue for limit order simulation
        OrderStatus status;
        double timestamp;

        Order(uint64_t order_id = 0, const std::string& inst = "", OrderSide s = OrderSide::Buy, double q = 0.0, double p = 0.0, double ts = 0.0)
            : id(order_id), instrument(inst), side(s), qty(q), price(p), filled_qty(0.0), queue_position(0.0), status(OrderStatus::NEW), timestamp(ts) {}
    };
} 

#endif