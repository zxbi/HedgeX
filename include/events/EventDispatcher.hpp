#pragma once
#include <vector>
#include <queue>
#include <memory>
#include "EventListener.hpp"
#include "Event.hpp"

namespace events {

struct EventCompare {
    bool operator()(const std::unique_ptr<Event>& lhs, const std::unique_ptr<Event>& rhs) const {
        return lhs->timestamp > rhs->timestamp; // Min-heap based on timestamp
    }
};

class EventDispatcher {
public:
    EventDispatcher() : current_time_(0.0) {}

    // Subscribe a component to listen to all events
    void subscribe(EventListener* listener);
    
    // Push a new event into the queue
    void push_event(std::unique_ptr<Event> event);
    
    // Process the next event in the queue
    bool dispatch_next();
    
    // Process all pending events
    void dispatch_all();
    
    // Process all events up to a given timestamp
    void dispatch_until(double target_time);

    bool has_events() const;
    
    // Peek at the next event without removing it (priority_queue uses top)
    const Event* peek_event() const {
        if (!event_queue_.empty()) {
            return event_queue_.top().get();
        }
        return nullptr;
    }

    double current_time() const { return current_time_; }

private:
    std::vector<EventListener*> listeners_;
    std::priority_queue<std::unique_ptr<Event>, std::vector<std::unique_ptr<Event>>, EventCompare> event_queue_;
    double current_time_;
};

} // namespace events