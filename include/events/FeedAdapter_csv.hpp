#ifndef EVENTS_FEED_ADAPTER_CSV_HPP
#define EVENTS_FEED_ADAPTER_CSV_HPP

#include "events/EventDispatcher.hpp"
#include "sim/SimulationConfig.hpp"
#include "market/BookBuilder.hpp"
#include <string>
#include <memory>
#include <fstream>
#include <vector>

namespace events {

/**
 * @brief Reads a historical CSV file and dispatches MarketData/Trade events.
 */
class FeedAdapter_csv {
public:
    FeedAdapter_csv(EventDispatcher& dispatcher, const sim::SimulationConfig& cfg);
    ~FeedAdapter_csv();

    /**
     * @brief Opens the CSV files. Returns true if successful.
     */
    bool initialize();

    /**
     * @brief Reads the next line from the CSV and pushes an event to the dispatcher.
     * @return true if a message was processed, false if EOF.
     */
    bool process_next_message();

private:
    EventDispatcher& dispatcher_;
    sim::SimulationConfig cfg_;
    market::BookBuilder book_builder_;
    
    // Command pipe for gunzipping the options chain file
    FILE* options_pipe_ = nullptr;
    FILE* greeks_pipe_ = nullptr;
    
    std::string l2_line_;
    std::string greeks_line_;
    
    double next_l2_ts_ = -1.0;
    double next_greeks_ts_ = -1.0;

    bool read_l2_line();
    bool read_greeks_line();
    double extract_timestamp(const std::string& line);
    void process_l2_line();
    void process_greeks_line();
    
    // Helper to extract double from string slice
    static double fast_stod(const std::string& str, size_t start, size_t end);
};

} // namespace events

#endif // EVENTS_FEED_ADAPTER_CSV_HPP
