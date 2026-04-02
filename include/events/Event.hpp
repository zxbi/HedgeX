#pragma once
#include <string>
#include "pricing/MarketData.hpp"
#include "execution/Order.hpp"

namespace events {

enum class EventType {
    MARKET_DATA,
    TIMER,
    INSTRUMENT_EXPIRED,
    PUBLIC_TRADE,
    ORDER_UPDATE,
    FILL
};

struct Event {
    EventType type;
    double timestamp;
    virtual ~Event() = default;
    
protected:
    Event(EventType t, double ts) : type(t), timestamp(ts) {}
};

struct MarketDataEvent : public Event {
    std::string instrument;
    pricing::MarketData data;

    MarketDataEvent(double ts, const std::string& inst, const pricing::MarketData& d)
        : Event(EventType::MARKET_DATA, ts), instrument(inst), data(d) {}
};

struct TimerEvent : public Event {
    TimerEvent(double ts) : Event(EventType::TIMER, ts) {}
};

struct InstrumentExpiredEvent : public Event {
    std::string instrument;

    InstrumentExpiredEvent(double ts, const std::string& inst)
        : Event(EventType::INSTRUMENT_EXPIRED, ts), instrument(inst) {}
};

struct PublicTradeEvent : public Event {
    std::string instrument;
    double price;
    double size;
    ::execution::OrderSide side;

    PublicTradeEvent(double ts, const std::string& inst, double p, double s, ::execution::OrderSide sd)
        : Event(EventType::PUBLIC_TRADE, ts), instrument(inst), price(p), size(s), side(sd) {}
};

struct OrderUpdateEvent : public Event {
    ::execution::Order order;

    OrderUpdateEvent(double ts, const ::execution::Order& ord)
        : Event(EventType::ORDER_UPDATE, ts), order(ord) {}
};

struct FillEvent : public Event {
    uint64_t order_id;
    std::string instrument;
    double fill_price;
    double fill_qty;
    ::execution::OrderSide side;

    FillEvent(double ts, uint64_t oid, const std::string& inst, double fp, double fq, ::execution::OrderSide sd)
        : Event(EventType::FILL, ts), order_id(oid), instrument(inst), fill_price(fp), fill_qty(fq), side(sd) {}
};

} // namespace events