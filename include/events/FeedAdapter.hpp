#pragma once
#include <string>
#include <memory>
#include <fstream>
#include <unordered_set>
#include "events/EventDispatcher.hpp"
#include "sim/Simulator.hpp"
#include "market/BookBuilder.hpp"

namespace events {

class FeedAdapter {
public:
    FeedAdapter(EventDispatcher& dispatcher, const sim::SimConfig& cfg);
    ~FeedAdapter();

    // Opens the file/stream and handles initial setup
    bool initialize();

    // Reads the next line, parses it, and pushes events
    bool process_next_message();

private:
    EventDispatcher& dispatcher_;
    sim::SimConfig cfg_;
    market::BookBuilder book_builder_;

    std::unique_ptr<std::ifstream> file_stream_;
    FILE* pipe_ = nullptr;
    std::string line_;

    std::unordered_set<std::string> active_symbols_;
    int event_count_ = 0;
    
    // Internal helper to get the next raw line
    bool read_line();
    
    // Parses instrument string to find expiration MS
    double get_expiry_ms(const std::string& symbol) const;
};

} // namespace events