#include <iostream>
#include <vector>
#include <memory>
#include <cassert>
#include "events/EventDispatcher.hpp"
#include "events/Event.hpp"
#include "events/EventListener.hpp"

using namespace events;

// A simple listener that records the order and timestamp of events it receives
class MockEventListener : public EventListener {
public:
    struct RecordedEvent {
        EventType type;
        double timestamp;
    };

    std::vector<RecordedEvent> recorded_events;

    void on_event(const Event* event) override {
        recorded_events.push_back({event->type, event->timestamp});
    }
};

void test_priority_queue_ordering() {
    EventDispatcher dispatcher;
    MockEventListener listener;
    dispatcher.subscribe(&listener);

    // Push events out of order
    dispatcher.push_event(std::make_unique<TimerEvent>(100.0));
    dispatcher.push_event(std::make_unique<TimerEvent>(50.0));
    dispatcher.push_event(std::make_unique<TimerEvent>(150.0));
    dispatcher.push_event(std::make_unique<TimerEvent>(10.0));

    // Dispatch all
    dispatcher.dispatch_all();

    // Verify they were processed in chronological order (ascending timestamp)
    assert(listener.recorded_events.size() == 4);
    assert(listener.recorded_events[0].timestamp == 10.0);
    assert(listener.recorded_events[1].timestamp == 50.0);
    assert(listener.recorded_events[2].timestamp == 100.0);
    assert(listener.recorded_events[3].timestamp == 150.0);
    
    // Verify current_time_ is updated
    assert(dispatcher.current_time() == 150.0);
    std::cout << "test_priority_queue_ordering PASSED\n";
}

void test_dispatch_until() {
    EventDispatcher dispatcher;
    MockEventListener listener;
    dispatcher.subscribe(&listener);

    // Push events
    dispatcher.push_event(std::make_unique<TimerEvent>(10.0));
    dispatcher.push_event(std::make_unique<TimerEvent>(20.0));
    dispatcher.push_event(std::make_unique<TimerEvent>(30.0));
    dispatcher.push_event(std::make_unique<TimerEvent>(40.0));

    // Dispatch only until t=25.0
    dispatcher.dispatch_until(25.0);

    // Should only process 10.0 and 20.0
    assert(listener.recorded_events.size() == 2);
    assert(listener.recorded_events[0].timestamp == 10.0);
    assert(listener.recorded_events[1].timestamp == 20.0);
    
    // Current time should be 20.0
    assert(dispatcher.current_time() == 20.0);

    // The queue should still have events
    assert(dispatcher.has_events() == true);

    // Dispatch the rest
    dispatcher.dispatch_all();
    assert(listener.recorded_events.size() == 4);
    assert(listener.recorded_events[2].timestamp == 30.0);
    assert(listener.recorded_events[3].timestamp == 40.0);
    assert(dispatcher.current_time() == 40.0);
    std::cout << "test_dispatch_until PASSED\n";
}

void test_event_types() {
    EventDispatcher dispatcher;
    MockEventListener listener;
    dispatcher.subscribe(&listener);

    // Test the new event types
    dispatcher.push_event(std::make_unique<PublicTradeEvent>(1.0, "BTC-PERP", 50000.0, 1.5, execution::OrderSide::Buy));
    
    execution::Order ord(1, "BTC-PERP", execution::OrderSide::Sell, 1.0, 51000.0, 2.0);
    dispatcher.push_event(std::make_unique<OrderUpdateEvent>(2.0, ord));
    
    dispatcher.push_event(std::make_unique<FillEvent>(3.0, 1, "BTC-PERP", 51000.0, 1.0, execution::OrderSide::Sell));

    dispatcher.dispatch_all();

    assert(listener.recorded_events.size() == 3);
    assert(listener.recorded_events[0].type == EventType::PUBLIC_TRADE);
    assert(listener.recorded_events[1].type == EventType::ORDER_UPDATE);
    assert(listener.recorded_events[2].type == EventType::FILL);
    std::cout << "test_event_types PASSED\n";
}

int main() {
    std::cout << "Running EventDispatcher tests...\n";
    test_priority_queue_ordering();
    test_dispatch_until();
    test_event_types();
    std::cout << "All EventDispatcher tests PASSED!\n";
    return 0;
}
