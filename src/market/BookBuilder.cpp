#include "market/BookBuilder.hpp"
#include <iostream>
#include <vector>
#include <sstream>
#include <cstdio>
#include <memory>
#include <array>
#include <stdexcept>

namespace market {

std::optional<std::string> BookBuilder::extract_string(const std::string& json, const std::string& key) const {
    auto pos = json.find("\"" + key + "\"");
    if (pos == std::string::npos) return std::nullopt;
    auto colon = json.find(':', pos);
    if (colon == std::string::npos) return std::nullopt;
    auto q1 = json.find('"', colon + 1);
    if (q1 == std::string::npos) return std::nullopt;
    auto q2 = json.find('"', q1 + 1);
    if (q2 == std::string::npos || q2 <= q1 + 1) return std::nullopt;
    return json.substr(q1 + 1, q2 - q1 - 1);
}

std::optional<double> BookBuilder::extract_double(const std::string& json, const std::string& key) const {
    auto pos = json.find("\"" + key + "\"");
    if (pos == std::string::npos) return std::nullopt;
    auto colon = json.find(':', pos);
    if (colon == std::string::npos) return std::nullopt;
    
    size_t start = colon + 1;
    while (start < json.size() && (json[start] == ' ' || json[start] == '\t' || json[start] == '"')) {
        start++;
    }
    
    size_t end = start;
    while (end < json.size() && (std::isdigit(json[end]) || json[end] == '.' || json[end] == '-' || json[end] == '+' || json[end] == 'e' || json[end] == 'E')) {
        end++;
    }
    
    if (end > start) {
        try {
            return std::stod(json.substr(start, end - start));
        } catch (...) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

void BookBuilder::parse_and_apply_levels(const std::string& json, const std::string& key, OrderBook& book, bool is_bid) {
    auto pos = json.find("\"" + key + "\"");
    if (pos == std::string::npos) return;
    auto colon = json.find(':', pos);
    if (colon == std::string::npos) return;
    auto bracket1 = json.find('[', colon);
    if (bracket1 == std::string::npos) return;
    
    // We are looking for an array of arrays: [[price, size], [price, size], ...]
    // Or Deribit/Tardis format: [["action", price, size], ...]
    size_t current = bracket1 + 1;
    while (current < json.size()) {
        auto open = json.find('[', current);
        auto close_outer = json.find(']', current);
        if (open == std::string::npos || (close_outer != std::string::npos && close_outer < open)) {
            break; // No more nested arrays
        }
        
        auto comma1 = json.find(',', open);
        auto close = json.find(']', open);
        if (comma1 != std::string::npos && close != std::string::npos && comma1 < close) {
            auto comma2 = json.find(',', comma1 + 1);
            std::string p_str, s_str;
            
            if (comma2 != std::string::npos && comma2 < close) {
                // Three elements format: ["action", price, size]
                p_str = json.substr(comma1 + 1, comma2 - comma1 - 1);
                s_str = json.substr(comma2 + 1, close - comma2 - 1);
            } else {
                // Two elements format: [price, size]
                p_str = json.substr(open + 1, comma1 - open - 1);
                s_str = json.substr(comma1 + 1, close - comma1 - 1);
            }
            
            try {
                double price = std::stod(p_str);
                double size = std::stod(s_str);
                if (is_bid) {
                    book.update_bid(price, size);
                } else {
                    book.update_ask(price, size);
                }
            } catch (...) {
                // Ignore parse errors for individual levels
            }
        }
        current = close + 1;
    }
}

bool BookBuilder::initialize_from_snapshot(const std::string& exchange, const std::string& symbol, const std::string& timestamp) {
    // Construct curl command to fetch the snapshot from Tardis HTTP API
    // Using popen to execute curl. In a production system, use libcurl instead.
    std::string cmd = "curl -s -g -H 'Accept-Encoding: gzip' 'https://api.tardis.dev/v1/data-feeds/" + exchange + 
                      "?from=" + timestamp + "&filters=[{\"channel\":\"book\",\"symbols\":[\"" + symbol + "\"]}]' | gunzip | grep '\"type\":\"snapshot\"' | head -n 1";
    
    std::array<char, 1024> buffer;
    std::string result;
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) {
        std::cerr << "Error: popen() failed to execute curl." << std::endl;
        return false;
    }
    while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
        result += buffer.data();
    }
    pclose(pipe);
    
    if (result.empty()) {
        std::cerr << "Error: No snapshot data returned from Tardis for " << symbol << " at " << timestamp << std::endl;
        return false;
    }
    
    // The Tardis stream prepends a local timestamp before the JSON payload
    // Example: "2024-01-01T00:00:01.7171297Z {\"jsonrpc\":\"2.0\",..."
    auto json_start = result.find('{');
    if (json_start != std::string::npos) {
        result = result.substr(json_start);
    }
    
    // Process the snapshot
    auto md = process_incremental_message(result);
    return md.has_value();
}

std::optional<pricing::MarketData> BookBuilder::process_incremental_message(const std::string& json_line) {
    auto inst_opt = extract_string(json_line, "symbol");
    if (!inst_opt) inst_opt = extract_string(json_line, "instrument_name"); 
    if (!inst_opt) inst_opt = extract_string(json_line, "instrument");
    if (!inst_opt) inst_opt = extract_string(json_line, "instId"); // OKX raw format
    if (!inst_opt) return std::nullopt;
    
    std::string instrument = inst_opt.value();
    pricing::MarketData& md = latest_market_data_[instrument];
    bool should_emit = false;
    
    auto ts_opt = extract_double(json_line, "timestamp");
    if (!ts_opt) ts_opt = extract_double(json_line, "local_timestamp");
    if (ts_opt) {
        md.timestamp = ts_opt.value();
    }

    // Check if message contains greeks (e.g. from ticker channel)
    if (json_line.find("\"greeks\"") != std::string::npos || json_line.find("\"delta\"") != std::string::npos) {
        auto delta_opt = extract_double(json_line, "delta");
        if (delta_opt) md.delta = delta_opt.value();
        
        auto gamma_opt = extract_double(json_line, "gamma");
        if (gamma_opt) md.gamma = gamma_opt.value();
        
        auto vega_opt = extract_double(json_line, "vega");
        if (vega_opt) md.vega = vega_opt.value();
        
        auto theta_opt = extract_double(json_line, "theta");
        if (theta_opt) md.theta = theta_opt.value();
        
        auto rho_opt = extract_double(json_line, "rho");
        if (rho_opt) md.rho = rho_opt.value();
        
        auto underlying_opt = extract_double(json_line, "underlying_price");
        if (underlying_opt) md.underlying_price = underlying_opt.value();

        auto mark_opt = extract_double(json_line, "mark_price");
        if (mark_opt) md.mark_price = mark_opt.value();
        
        auto mark_iv_opt = extract_double(json_line, "mark_iv");
        if (mark_iv_opt) md.mark_iv = mark_iv_opt.value();
        
        should_emit = true;
    }
    
    // Check if message contains orderbook updates
    if (json_line.find("\"bids\"") != std::string::npos || json_line.find("\"asks\"") != std::string::npos) {
        auto type_opt = extract_string(json_line, "type");
        bool is_snapshot = (type_opt && type_opt.value() == "snapshot");
        
        OrderBook& book = books_[instrument];
        if (is_snapshot) {
            book.clear();
        }
        
        double old_bid = book.get_best_bid();
        double old_ask = book.get_best_ask();
        
        parse_and_apply_levels(json_line, "bids", book, true);
        parse_and_apply_levels(json_line, "asks", book, false);
        
        double new_bid = book.get_best_bid();
        double new_ask = book.get_best_ask();
        
        if (new_bid != old_bid || new_ask != old_ask || is_snapshot) {
            md.bid_price = new_bid;
            md.ask_price = new_ask;
            // Use mid as a proxy for mark_price ONLY if mark_price hasn't been set by a ticker
            if (md.mark_price == 0.0) {
                md.mark_price = book.get_mid();
            }
            should_emit = true;
        }
    }
    
    if (should_emit) {
        return md;
    }
    
    return std::nullopt;
}

std::optional<pricing::MarketData> BookBuilder::process_l2_update(
    const std::string& instrument,
    double timestamp,
    bool is_snapshot,
    bool is_bid,
    double price,
    double amount) 
{
    pricing::MarketData& md = latest_market_data_[instrument];
    md.timestamp = timestamp;
    
    OrderBook& book = books_[instrument];
    if (is_snapshot && price == 0.0 && amount == 0.0) {
        // Special case: we might use (0,0) to signify just clearing the book
        book.clear();
        return std::nullopt; // Wait for actual levels
    }
    
    double old_bid = book.get_best_bid();
    double old_ask = book.get_best_ask();
    
    if (is_bid) {
        book.update_bid(price, amount);
    } else {
        book.update_ask(price, amount);
    }
    
    double new_bid = book.get_best_bid();
    double new_ask = book.get_best_ask();
    
    // Only emit MarketData if the top-of-book changed
    if (new_bid != old_bid || new_ask != old_ask || is_snapshot) {
        md.bid_price = new_bid;
        md.ask_price = new_ask;
        // Use mid as a proxy for mark_price ONLY if mark_price hasn't been set by a ticker
        if (md.mark_price == 0.0) {
            md.mark_price = book.get_mid();
        }
        return md;
    }
    
    return std::nullopt;
}

std::optional<pricing::MarketData> BookBuilder::process_greeks_update(
    const std::string& instrument,
    double timestamp,
    double mark_price,
    double mark_iv,
    double underlying_price,
    double delta,
    double gamma,
    double vega,
    double theta,
    double rho)
{
    pricing::MarketData& md = latest_market_data_[instrument];
    md.timestamp = timestamp;
    
    if (mark_price != 0.0) md.mark_price = mark_price;
    if (mark_iv != 0.0) md.mark_iv = mark_iv;
    if (underlying_price != 0.0) md.underlying_price = underlying_price;
    
    md.delta = delta;
    md.gamma = gamma;
    md.vega = vega;
    md.theta = theta;
    md.rho = rho;

    // Emit market data event on Greeks update
    return md;
}

} // namespace market
