#include <gtest/gtest.h>
#include "events/EventDispatcher.hpp"
#include "events/Event.hpp"
#include "events/EventListener.hpp"
#include <vector>
#include <memory>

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

TEST(EventDispatcherTest, PriorityQueueOrdering) {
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
    ASSERT_EQ(listener.recorded_events.size(), 4);
    EXPECT_EQ(listener.recorded_events[0].timestamp, 10.0);
    EXPECT_EQ(listener.recorded_events[1].timestamp, 50.0);
    EXPECT_EQ(listener.recorded_events[2].timestamp, 100.0);
    EXPECT_EQ(listener.recorded_events[3].timestamp, 150.0);
    
    // Verify current_time_ is updated
    EXPECT_EQ(dispatcher.current_time(), 150.0);
}

TEST(EventDispatcherTest, DispatchUntil) {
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
    ASSERT_EQ(listener.recorded_events.size(), 2);
    EXPECT_EQ(listener.recorded_events[0].timestamp, 10.0);
    EXPECT_EQ(listener.recorded_events[1].timestamp, 20.0);
    
    // Current time should be 20.0
    EXPECT_EQ(dispatcher.current_time(), 20.0);

    // The queue should still have events
    EXPECT_TRUE(dispatcher.has_events());

    // Dispatch the rest
    dispatcher.dispatch_all();
    ASSERT_EQ(listener.recorded_events.size(), 4);
    EXPECT_EQ(listener.recorded_events[2].timestamp, 30.0);
    EXPECT_EQ(listener.recorded_events[3].timestamp, 40.0);
    EXPECT_EQ(dispatcher.current_time(), 40.0);
}

TEST(EventDispatcherTest, EventTypes) {
    EventDispatcher dispatcher;
    MockEventListener listener;
    dispatcher.subscribe(&listener);

    // Test the new event types
    dispatcher.push_event(std::make_unique<PublicTradeEvent>(1.0, "BTC-PERP", 50000.0, 1.5, execution::OrderSide::Buy));
    
    execution::Order ord(1, "BTC-PERP", execution::OrderSide::Sell, 1.0, 51000.0, 2.0);
    dispatcher.push_event(std::make_unique<OrderUpdateEvent>(2.0, ord));
    
    dispatcher.push_event(std::make_unique<FillEvent>(3.0, 1, "BTC-PERP", 51000.0, 1.0, execution::OrderSide::Sell));

    dispatcher.dispatch_all();

    ASSERT_EQ(listener.recorded_events.size(), 3);
    EXPECT_EQ(listener.recorded_events[0].type, EventType::PUBLIC_TRADE);
    EXPECT_EQ(listener.recorded_events[1].type, EventType::ORDER_UPDATE);
    EXPECT_EQ(listener.recorded_events[2].type, EventType::FILL);
}
