#pragma once
#include "Event.hpp"

namespace events {

class EventListener {
public:
    virtual ~EventListener() = default;
    
    // Called by the Dispatcher when an event occurs
    virtual void on_event(const Event* event) = 0;
};

} // namespace events