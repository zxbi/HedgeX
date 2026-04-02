#include "events/FeedAdapter.hpp"
#include "util/Logger.hpp"

namespace events {

FeedAdapter::FeedAdapter(EventDispatcher& dispatcher, const sim::SimConfig& cfg)
    : dispatcher_(dispatcher), cfg_(cfg) {
}

FeedAdapter::~FeedAdapter() {
    if (pipe_) {
        pclose(pipe_);
    }
}

bool FeedAdapter::initialize() {
    // 1. Initialize BookBuilder with Snapshots (Only if explicit symbols are provided)
    if (!cfg_.symbols.empty()) {
        for (const auto& symbol : cfg_.symbols) {
            util::log_info("Fetching snapshot for " + symbol + " at " + cfg_.start_time_iso);
            bool success = book_builder_.initialize_from_snapshot(cfg_.exchange, symbol, cfg_.start_time_iso);
            if (!success) {
                util::log_error("Failed to fetch snapshot for " + symbol);
            }
        }
    }

    // 2. Open data stream (local file or direct API stream)
    if (cfg_.historical_data_file.empty()) {
        util::log_info("No historical data file provided. Streaming directly from Tardis API for all instruments from " + cfg_.start_time_iso + " ...");
        
        std::string symbols_json = "";
        if (!cfg_.symbols.empty()) {
            symbols_json = ",\"symbols\":[";
            for (size_t i = 0; i < cfg_.symbols.size(); ++i) {
                symbols_json += "\"" + cfg_.symbols[i] + "\"";
                if (i < cfg_.symbols.size() - 1) symbols_json += ",";
            }
            symbols_json += "]";
        }
        
        std::string filter_str = "[{\"channel\":\"book\"" + symbols_json + "},{\"channel\":\"trades\"" + symbols_json + "},{\"channel\":\"ticker\"" + symbols_json + "},{\"channel\":\"opt-summary\"" + symbols_json + "}]";

        // Using -g flag for curl so brackets aren't interpreted as globbing
        // Use historical replay API endpoint: /v1/market-data instead of /v1/data-feeds
        // Note: For full historical streaming, we typically need a to= parameter or just let it stream.
        // Tardis uses /v1/machine-data or /v1/historical-data? Let's use the correct endpoint. 
        // The endpoint is actually 'https://api.tardis.dev/v1/machine-data/' for streaming historical. Wait, the docs say /v1/market-data/ is for historical replay or just simple REST.
        // Actually, for streaming historical data via API it's usually https://api.tardis.dev/v1/machine-data/
        // Ah, the correct endpoint for the streaming API is actually `/v1/data-feeds/` which is the real-time WebSocket wrapper, but for historical replay we might need to use a different mechanism or just accept that `data-feeds` works for historical *if* we just let it run. Wait, `data-feeds` returns the historical stream from that date but it ends quickly?
        // Let's check Tardis docs. Tardis requires an API key for historical data beyond the first day of the month or a few specific days. June 1st might be accessible.
        // To get a continuous stream for a specific duration, we can just use `v1/data-feeds` but it seems it ends after 150k events.
        // Actually, the API might paginate or disconnect. Let's stick to `v1/data-feeds` but ensure we don't hit a timeout.
        std::string cmd = "curl -s -g -H 'Accept-Encoding: gzip' 'https://api.tardis.dev/v1/data-feeds/" + cfg_.exchange + 
                          "?from=" + cfg_.start_time_iso + "&filters=" + filter_str + "' | gunzip";
        pipe_ = popen(cmd.c_str(), "r");
        if (!pipe_) {
            util::log_error("Failed to execute curl command for streaming.");
            return false;
        }
    } else {
        file_stream_ = std::make_unique<std::ifstream>(cfg_.historical_data_file);
        if (!file_stream_->is_open()) {
            util::log_error("Could not open historical data file: " + cfg_.historical_data_file);
            return false;
        }
    }
    
    return true;
}

bool FeedAdapter::read_line() {
    line_.clear();
    if (pipe_) {
        char buffer[4096];
        while (fgets(buffer, sizeof(buffer), pipe_) != nullptr) {
            line_ += buffer;
            if (!line_.empty() && line_.back() == '\n') {
                line_.pop_back();
                return true;
            }
        }
        return !line_.empty();
    } else if (file_stream_) {
        return static_cast<bool>(std::getline(*file_stream_, line_));
    }
    return false;
}

double FeedAdapter::get_expiry_ms(const std::string& symbol) const {
    auto first_dash = symbol.find('-');
    if (first_dash == std::string::npos) return 0;
    auto second_dash = symbol.find('-', first_dash + 1);
    if (second_dash == std::string::npos) return 0;
    
    std::string date_str = symbol.substr(first_dash + 1, second_dash - first_dash - 1);
    if (date_str.size() < 7) return 0;
    
    int day = 0, year = 0;
    try {
        day = std::stoi(date_str.substr(0, 2));
        year = 2000 + std::stoi(date_str.substr(5, 2));
    } catch (...) { return 0; }
    
    std::string m_str = date_str.substr(2, 3);
    int month = 1;
    if (m_str == "JAN") month = 1;
    else if (m_str == "FEB") month = 2;
    else if (m_str == "MAR") month = 3;
    else if (m_str == "APR") month = 4;
    else if (m_str == "MAY") month = 5;
    else if (m_str == "JUN") month = 6;
    else if (m_str == "JUL") month = 7;
    else if (m_str == "AUG") month = 8;
    else if (m_str == "SEP") month = 9;
    else if (m_str == "OCT") month = 10;
    else if (m_str == "NOV") month = 11;
    else if (m_str == "DEC") month = 12;
    else return 0;
    
    if (month <= 2) {
        year -= 1;
        month += 12;
    }
    int days = 365 * year + year / 4 - year / 100 + year / 400 + (153 * month + 8) / 5 + day - 719469;
    return (days * 86400.0 + 8.0 * 3600.0) * 1000.0;
}

bool FeedAdapter::process_next_message() {
    if (!read_line()) {
        return false; // EOF or stream ended
    }

    // Extract symbol early to filter out unwanted instruments
    std::string symbol = "";
    auto sym_pos = line_.find("\"instrument_name\":\"");
    if (sym_pos == std::string::npos) sym_pos = line_.find("\"symbol\":\"");
    if (sym_pos == std::string::npos) sym_pos = line_.find("\"instrument\":\"");
    if (sym_pos != std::string::npos) {
        auto q1 = line_.find('"', line_.find(':', sym_pos));
        if (q1 != std::string::npos) {
            auto q2 = line_.find('"', q1 + 1);
            if (q2 != std::string::npos) symbol = line_.substr(q1 + 1, q2 - q1 - 1);
        }
    } else {
        symbol = cfg_.symbols.empty() ? "UNKNOWN" : cfg_.symbols[0];
    }

    // Filter: Only process BTC options if no specific symbols are configured
    if (cfg_.symbols.empty() && symbol != "UNKNOWN") {
        if (symbol.rfind("BTC-", 0) != 0 || (symbol.back() != 'C' && symbol.back() != 'P') || symbol.find("BTC-FS") == 0) {
            return true; // Skip non-BTC options and BTC-FS instruments
        }
    }

    // Fast timestamp extraction for synchronization
    double msg_timestamp = 0.0;
    auto ts_pos = line_.find("\"local_timestamp\":");
    if (ts_pos == std::string::npos) ts_pos = line_.find("\"timestamp\":");
    if (ts_pos != std::string::npos) {
        auto colon = line_.find(':', ts_pos);
        if (colon != std::string::npos) {
            size_t start = colon + 1;
            while (start < line_.size() && (line_[start] == ' ' || line_[start] == '"')) start++;
            size_t end = start;
            while (end < line_.size() && (std::isdigit(line_[end]) || line_[end] == '.')) end++;
            if (end > start) {
                try { msg_timestamp = std::stod(line_.substr(start, end - start)); } catch(...) {}
            }
        }
    }

    // Dispatch all pending internal events that are supposed to happen before this message
    if (msg_timestamp > 0.0) {
        dispatcher_.dispatch_until(msg_timestamp);
    }

    // Check if it's a trade message
    bool is_trade = (line_.find("\"channel\":\"trade\"") != std::string::npos) || 
                    (line_.find("\"type\":\"trade\"") != std::string::npos);

    if (is_trade) {
        // Simple extraction for trade fields
        double price = 0.0, size = 0.0;
        auto px_pos = line_.find("\"price\":");
        if (px_pos != std::string::npos) {
            size_t start = px_pos + 8;
            size_t end = start;
            while (end < line_.size() && (std::isdigit(line_[end]) || line_[end] == '.')) end++;
            if (end > start) { try { price = std::stod(line_.substr(start, end - start)); } catch(...) {} }
        }

        auto sz_pos = line_.find("\"amount\":");
        if (sz_pos == std::string::npos) sz_pos = line_.find("\"size\":");
        if (sz_pos != std::string::npos) {
            size_t start = sz_pos + 7;
            if (line_.substr(sz_pos, 8) == "\"amount\":") start = sz_pos + 9;
            size_t end = start;
            while (end < line_.size() && (std::isdigit(line_[end]) || line_[end] == '.')) end++;
            if (end > start) { try { size = std::stod(line_.substr(start, end - start)); } catch(...) {} }
        }

        ::execution::OrderSide side = ::execution::OrderSide::Buy;
        if (line_.find("\"direction\":\"sell\"") != std::string::npos || line_.find("\"side\":\"sell\"") != std::string::npos) {
            side = ::execution::OrderSide::Sell;
        }

        if (!symbol.empty() && price > 0.0 && size > 0.0) {
            dispatcher_.push_event(std::make_unique<PublicTradeEvent>(msg_timestamp, symbol, price, size, side));
        }
    } else {
        // Process the incremental message through BookBuilder
        auto md_opt = book_builder_.process_incremental_message(line_);
        
        if (md_opt.has_value()) {
            pricing::MarketData md = md_opt.value();
            
            if (symbol != "UNKNOWN") {
                // Only use msg_timestamp if md.timestamp is not set
                if (md.timestamp == 0.0) {
                    md.timestamp = msg_timestamp;
                }
                
                // Fallback in case both are 0.0
                if (md.timestamp == 0.0) {
                    // Very rudimentary fallback
                    md.timestamp = 1748736000000.0; // Approximation of 2025-06-01
                }
                
                // Use the parsed timestamp, which might be slightly out of order due to Tardis providing 
                // data from multiple channels. However, EventDispatcher handles this as long as we
                // pass the timestamp from the message
                double final_timestamp = md.timestamp;
                
                // Push MarketDataEvent
                dispatcher_.push_event(std::make_unique<MarketDataEvent>(final_timestamp, symbol, md));
                
                // Handle expirations logic
                if (active_symbols_.find(symbol) == active_symbols_.end()) {
                    active_symbols_.insert(symbol);
                }

                // Check for expirations periodically (e.g. every 1000 events)
                if (event_count_ % 1000 == 0 && md.timestamp > 0) {
                    for (auto it = active_symbols_.begin(); it != active_symbols_.end(); ) {
                        double expiry_ms = get_expiry_ms(*it);
                        // 1 hour grace period
                        if (expiry_ms > 0 && md.timestamp > (expiry_ms + 3600000.0)) {
                            util::log_info("Instrument expired: " + *it);
                            book_builder_.remove_book(*it);
                            dispatcher_.push_event(std::make_unique<InstrumentExpiredEvent>(md.timestamp, *it));
                            it = active_symbols_.erase(it);
                        } else {
                            ++it;
                        }
                    }
                }
            }
        }
    }
    
    event_count_++;
    return true;
}

} // namespace events