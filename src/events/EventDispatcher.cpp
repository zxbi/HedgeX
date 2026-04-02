#include "events/EventDispatcher.hpp"

namespace events {

void EventDispatcher::subscribe(EventListener* listener) {
    if (listener) {
        listeners_.push_back(listener);
    }
}

void EventDispatcher::push_event(std::unique_ptr<Event> event) {
    if (event) {
        if (event->timestamp < current_time_) {
            // Warning: Out of order event detected. 
            // In a live system or multi-channel replay, this can happen.
            // We will just clamp it to current_time_ to maintain the min-heap invariant
            // without crashing.
            event->timestamp = current_time_;
        }
        event_queue_.push(std::move(event));
    }
}

bool EventDispatcher::dispatch_next() {
    if (event_queue_.empty()) {
        return false;
    }
    
    // Take ownership of the event (const_cast is needed for std::priority_queue with unique_ptr)
    auto event = std::move(const_cast<std::unique_ptr<Event>&>(event_queue_.top()));
    event_queue_.pop();
    
    // Update current time
    current_time_ = event->timestamp;

    // Dispatch to all listeners
    for (auto* listener : listeners_) {
        listener->on_event(event.get());
    }
    
    return true;
}

void EventDispatcher::dispatch_all() {
    while (dispatch_next()) {
        // Keep dispatching until the queue is empty
    }
}

void EventDispatcher::dispatch_until(double target_time) {
    while (!event_queue_.empty() && event_queue_.top()->timestamp <= target_time) {
        dispatch_next();
    }
}

bool EventDispatcher::has_events() const {
    return !event_queue_.empty();
}

} // namespace events