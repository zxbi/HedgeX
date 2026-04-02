#include "events/FeedAdapter_csv.hpp"
#include "events/Event.hpp"
#include "util/Logger.hpp"
#include <iostream>
#include <sstream>
#include <vector>

namespace events {

FeedAdapter_csv::FeedAdapter_csv(EventDispatcher& dispatcher, const sim::SimulationConfig& cfg)
    : dispatcher_(dispatcher), cfg_(cfg) {
}

FeedAdapter_csv::~FeedAdapter_csv() {
    if (options_pipe_) pclose(options_pipe_);
    if (greeks_pipe_) pclose(greeks_pipe_);
}

bool FeedAdapter_csv::initialize() {
    if (cfg_.historical_data_file.empty()) {
        util::log_error("No historical CSV file provided to FeedAdapter_csv");
        return false;
    }

    std::string l2_file = cfg_.historical_data_file;
    std::string greeks_file = l2_file;
    // Attempt to deduce greeks file name
    size_t pos = greeks_file.find("incremental_book_L2");
    if (pos != std::string::npos) {
        greeks_file.replace(pos, 19, "options_chain");
    } else {
        util::log_info("Could not deduce options_chain file from: " + l2_file);
    }

    std::string cmd1 = "gunzip -c " + l2_file;
    options_pipe_ = popen(cmd1.c_str(), "r");
    if (!options_pipe_) {
        util::log_error("Failed to open pipe for file: " + l2_file);
        return false;
    }

    // Try to open greeks pipe
    std::string cmd2 = "gunzip -c " + greeks_file;
    greeks_pipe_ = popen(cmd2.c_str(), "r");
    if (!greeks_pipe_) {
        util::log_info("Failed to open greeks pipe: " + greeks_file + " (Proceeding with L2 only)");
    }

    // Read and discard headers
    read_l2_line();
    read_greeks_line();

    // Read first data lines
    if (read_l2_line()) next_l2_ts_ = extract_timestamp(l2_line_);
    if (read_greeks_line()) next_greeks_ts_ = extract_timestamp(greeks_line_);
    
    return true;
}

bool FeedAdapter_csv::read_l2_line() {
    l2_line_.clear();
    if (options_pipe_) {
        char buffer[4096];
        while (fgets(buffer, sizeof(buffer), options_pipe_) != nullptr) {
            l2_line_ += buffer;
            if (!l2_line_.empty() && l2_line_.back() == '\n') {
                l2_line_.pop_back();
                return true;
            }
        }
        return !l2_line_.empty();
    }
    return false;
}

bool FeedAdapter_csv::read_greeks_line() {
    greeks_line_.clear();
    if (greeks_pipe_) {
        char buffer[4096];
        while (fgets(buffer, sizeof(buffer), greeks_pipe_) != nullptr) {
            greeks_line_ += buffer;
            if (!greeks_line_.empty() && greeks_line_.back() == '\n') {
                greeks_line_.pop_back();
                return true;
            }
        }
        return !greeks_line_.empty();
    }
    return false;
}

double FeedAdapter_csv::fast_stod(const std::string& str, size_t start, size_t end) {
    if (start >= str.length() || start >= end) return 0.0;
    try {
        return std::stod(str.substr(start, end - start));
    } catch (...) {
        return 0.0;
    }
}

double FeedAdapter_csv::extract_timestamp(const std::string& line) {
    // Both incremental_book_L2 and options_chain have timestamp at index 2
    size_t comma1 = line.find(',');
    if (comma1 == std::string::npos) return -1.0;
    size_t comma2 = line.find(',', comma1 + 1);
    if (comma2 == std::string::npos) return -1.0;
    size_t comma3 = line.find(',', comma2 + 1);
    if (comma3 == std::string::npos) return -1.0;
    
    return fast_stod(line, comma2 + 1, comma3);
}

bool FeedAdapter_csv::process_next_message() {
    if (next_l2_ts_ < 0 && next_greeks_ts_ < 0) {
        return false; // EOF for both
    }

    // Process whichever event is earlier
    if (next_l2_ts_ >= 0 && (next_greeks_ts_ < 0 || next_l2_ts_ <= next_greeks_ts_)) {
        process_l2_line();
        if (read_l2_line()) {
            next_l2_ts_ = extract_timestamp(l2_line_);
        } else {
            next_l2_ts_ = -1.0;
        }
    } else {
        process_greeks_line();
        if (read_greeks_line()) {
            next_greeks_ts_ = extract_timestamp(greeks_line_);
        } else {
            next_greeks_ts_ = -1.0;
        }
    }

    return true;
}

void FeedAdapter_csv::process_l2_line() {
    std::vector<std::string> tokens;
    size_t start = 0;
    size_t end = l2_line_.find(',');
    while (end != std::string::npos) {
        tokens.push_back(l2_line_.substr(start, end - start));
        start = end + 1;
        end = l2_line_.find(',', start);
    }
    tokens.push_back(l2_line_.substr(start));

    if (tokens.size() < 8) return;

    const std::string& symbol = tokens[1];
    if (symbol.rfind("BTC-", 0) != 0 || symbol.find("BTC-FS") == 0) return;

    double timestamp = fast_stod(tokens[2], 0, tokens[2].length());
    if (timestamp <= 0.0) return;

    dispatcher_.dispatch_until(timestamp);

    bool is_snapshot = (tokens[4] == "true");
    bool is_bid = (tokens[5] == "bid");
    double price = fast_stod(tokens[6], 0, tokens[6].length());
    double amount = fast_stod(tokens[7], 0, tokens[7].length());

    auto md_opt = book_builder_.process_l2_update(symbol, timestamp, is_snapshot, is_bid, price, amount);
    if (md_opt) {
        dispatcher_.push_event(std::make_unique<MarketDataEvent>(timestamp, symbol, md_opt.value()));
    }
}

void FeedAdapter_csv::process_greeks_line() {
    std::vector<std::string> tokens;
    size_t start = 0;
    size_t end = greeks_line_.find(',');
    while (end != std::string::npos) {
        tokens.push_back(greeks_line_.substr(start, end - start));
        start = end + 1;
        end = greeks_line_.find(',', start);
    }
    tokens.push_back(greeks_line_.substr(start));

    if (tokens.size() < 24) return;

    const std::string& symbol = tokens[1];
    if (symbol.rfind("BTC-", 0) != 0 || symbol.find("BTC-FS") == 0) return;

    double timestamp = fast_stod(tokens[2], 0, tokens[2].length());
    if (timestamp <= 0.0) return;

    dispatcher_.dispatch_until(timestamp);

    double mark_price = fast_stod(tokens[15], 0, tokens[15].length());
    double mark_iv = fast_stod(tokens[16], 0, tokens[16].length());
    double underlying_price = fast_stod(tokens[18], 0, tokens[18].length());
    double delta = fast_stod(tokens[19], 0, tokens[19].length());
    double gamma = fast_stod(tokens[20], 0, tokens[20].length());
    double vega = fast_stod(tokens[21], 0, tokens[21].length());
    double theta = fast_stod(tokens[22], 0, tokens[22].length());
    double rho = fast_stod(tokens[23], 0, tokens[23].length());

    auto md_opt = book_builder_.process_greeks_update(
        symbol, timestamp, mark_price, mark_iv, underlying_price, delta, gamma, vega, theta, rho
    );

    if (md_opt) {
        dispatcher_.push_event(std::make_unique<MarketDataEvent>(timestamp, symbol, md_opt.value()));
    }
}

} // namespace events
