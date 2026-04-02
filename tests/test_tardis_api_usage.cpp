#include <gtest/gtest.h>
#include <cstdlib>
#include <string>
#include <fstream>
#include <sstream>
#include <optional>
#include <vector>
#include <iostream>
#include <cctype>

struct QuoteEvent {
    std::string timestamp;
    std::string instrument;
    std::string side;
    double price;
    double size;
};

static std::optional<QuoteEvent> parse_ndjson_line(const std::string& s) {
    auto find_str = [&](const std::string& key) -> std::optional<std::string> {
        auto pos = s.find("\"" + key + "\"");
        if (pos == std::string::npos) return std::nullopt;
        auto colon = s.find(':', pos);
        if (colon == std::string::npos) return std::nullopt;
        auto q1 = s.find('"', colon + 1);
        if (q1 == std::string::npos) return std::nullopt;
        auto q2 = s.find('"', q1 + 1);
        if (q2 == std::string::npos || q2 <= q1 + 1) return std::nullopt;
        return s.substr(q1 + 1, q2 - q1 - 1);
    };
    auto find_num = [&](const std::string& key) -> std::optional<double> {
        auto pos = s.find("\"" + key + "\"");
        if (pos == std::string::npos) return std::nullopt;
        auto colon = s.find(':', pos);
        if (colon == std::string::npos) return std::nullopt;
        auto start = colon + 1;
        while (start < s.size() && (s[start] == ' ')) ++start;
        auto end = start;
        while (end < s.size() && (isdigit(s[end]) || s[end] == '.' || s[end] == '-' || s[end] == '+')) ++end;
        if (end == start) return std::nullopt;
        return std::stod(s.substr(start, end - start));
    };
    auto ts = find_str("timestamp");
    auto inst = find_str("instrument");
    auto side = find_str("side");
    auto price = find_num("price");
    auto size = find_num("size");
    if (!ts || !inst || !side || !price || !size) return std::nullopt;
    return QuoteEvent{*ts, *inst, *side, *price, *size};
}

TEST(TardisApiUsageTest, BuildsAuthHeaderAndUrl) {
    std::string key = "";
    std::string header = "Authorization: Bearer " + key;
    ASSERT_TRUE(header.rfind("Authorization: Bearer ", 0) == 0);
    std::string exchange = "deribit";
    std::string dataset = "quotes";
    std::string from_date = "2025-03-18";
    std::string to_date = "2025-03-19";
    std::string url = "https://api.tardis.dev/v3/" + exchange + "/" + dataset + "?from=" + from_date + "&to=" + to_date + "&symbol=BTC-PERPETUAL";
    ASSERT_NE(url.find(exchange), std::string::npos);
    ASSERT_NE(url.find(dataset), std::string::npos);
    ASSERT_NE(url.find("from=" + from_date), std::string::npos);
    ASSERT_NE(url.find("to=" + to_date), std::string::npos);
}

TEST(TardisApiUsageTest, ParsesNdjsonStream) {
    std::string ndjson =
        "{\"timestamp\":\"2025-03-18T00:00:00Z\",\"instrument\":\"BTC-PERPETUAL\",\"side\":\"BUY\",\"price\":50000.0,\"size\":0.10}\n"
        "{\"timestamp\":\"2025-03-18T00:00:01Z\",\"instrument\":\"BTC-PERPETUAL\",\"side\":\"SELL\",\"price\":50000.5,\"size\":0.15}\n";
    std::istringstream ss(ndjson);
    std::string line;
    std::vector<QuoteEvent> events;
    while (std::getline(ss, line)) {
        auto ev = parse_ndjson_line(line);
        ASSERT_TRUE(ev.has_value());
        events.push_back(*ev);
    }
    ASSERT_EQ(events.size(), 2u);
    ASSERT_EQ(events[0].instrument, "BTC-PERPETUAL");
    ASSERT_EQ(events[1].side, "SELL");
    ASSERT_NEAR(events[0].price, 50000.0, 1e-9);
    ASSERT_NEAR(events[1].size, 0.15, 1e-9);
}

struct OptionOrderBookEvent {
    std::string timestamp;
    std::string instrument;
    double bid_price;
    double ask_price;
    double mark_price;
    double bid_iv;
    double ask_iv;
    double mark_iv;
    double delta;
    double gamma;
    double vega;
    double theta;
    double rho;
};

static std::optional<OptionOrderBookEvent> parse_option_ndjson_line(const std::string& s) {
    auto find_str = [&](const std::string& key) -> std::optional<std::string> {
        auto pos = s.find("\"" + key + "\"");
        if (pos == std::string::npos) return std::nullopt;
        auto colon = s.find(':', pos);
        if (colon == std::string::npos) return std::nullopt;
        auto q1 = s.find('"', colon + 1);
        if (q1 == std::string::npos) return std::nullopt;
        auto q2 = s.find('"', q1 + 1);
        if (q2 == std::string::npos || q2 <= q1 + 1) return std::nullopt;
        return s.substr(q1 + 1, q2 - q1 - 1);
    };
    auto find_num = [&](const std::string& key) -> std::optional<double> {
        auto pos = s.find("\"" + key + "\"");
        if (pos == std::string::npos) return std::nullopt;
        auto colon = s.find(':', pos);
        if (colon == std::string::npos) return std::nullopt;
        auto start = colon + 1;
        while (start < s.size() && (s[start] == ' ')) ++start;
        auto end = start;
        while (end < s.size() && (isdigit(s[end]) || s[end] == '.' || s[end] == '-' || s[end] == '+')) ++end;
        if (end == start) return std::nullopt;
        return std::stod(s.substr(start, end - start));
    };
    auto ts = find_str("timestamp");
    auto inst = find_str("instrument");
    auto bid_p = find_num("bid_price");
    auto ask_p = find_num("ask_price");
    auto mark_p = find_num("mark_price");
    auto bid_iv = find_num("bid_iv");
    auto ask_iv = find_num("ask_iv");
    auto mark_iv = find_num("mark_iv");
    auto delta = find_num("delta");
    auto gamma = find_num("gamma");
    auto vega = find_num("vega");
    auto theta = find_num("theta");
    auto rho = find_num("rho");
    if (!ts || !inst || !bid_p || !ask_p || !mark_p || !bid_iv || !ask_iv || !mark_iv || !delta || !gamma || !vega || !theta || !rho) return std::nullopt;
    return OptionOrderBookEvent{*ts, *inst, *bid_p, *ask_p, *mark_p, *bid_iv, *ask_iv, *mark_iv, *delta, *gamma, *vega, *theta, *rho};
}

TEST(TardisApiUsageTest, BuildsOptionsChainUrl) {
    std::string exchange = "deribit";
    std::string dataset = "options_chain";
    std::string symbol = "OPTIONS";
    std::string from_date = "2025-03-18";
    std::string to_date = "2025-03-19";
    std::string url = "https://api.tardis.dev/v3/" + exchange + "/" + dataset + "?from=" + from_date + "&to=" + to_date + "&symbol=" + symbol;
    ASSERT_NE(url.find(exchange), std::string::npos);
    ASSERT_NE(url.find(dataset), std::string::npos);
    ASSERT_NE(url.find("symbol=" + symbol), std::string::npos);
}

TEST(TardisApiUsageTest, ParsesOptionsOrderBookNdjsonStream) {
    std::string ndjson =
        "{\"timestamp\":\"2025-03-18T00:00:00Z\",\"instrument\":\"BTC-29MAR26-50000-C\",\"bid_price\":12.3,\"ask_price\":12.8,\"mark_price\":12.55,\"bid_iv\":0.45,\"ask_iv\":0.47,\"mark_iv\":0.46,\"delta\":0.25,\"gamma\":0.01,\"vega\":0.12,\"theta\":-0.05,\"rho\":0.02}\n"
        "{\"timestamp\":\"2025-03-18T00:00:01Z\",\"instrument\":\"BTC-29MAR26-50000-P\",\"bid_price\":10.1,\"ask_price\":10.6,\"mark_price\":10.35,\"bid_iv\":0.50,\"ask_iv\":0.52,\"mark_iv\":0.51,\"delta\":-0.30,\"gamma\":0.02,\"vega\":0.15,\"theta\":-0.04,\"rho\":-0.01}\n";
    std::istringstream ss(ndjson);
    std::string line;
    std::vector<OptionOrderBookEvent> events;
    while (std::getline(ss, line)) {
        auto ev = parse_option_ndjson_line(line);
        ASSERT_TRUE(ev.has_value());
        events.push_back(*ev);
    }
    for (const auto& e : events) {
        std::cout << e.timestamp << " " << e.instrument << " "
                  << e.bid_price << " " << e.ask_price << " " << e.mark_price << " "
                  << e.bid_iv << " " << e.ask_iv << " " << e.mark_iv << " "
                  << e.delta << " " << e.gamma << " " << e.vega << " " << e.theta << " " << e.rho
                  << std::endl;
    }
    ASSERT_EQ(events.size(), 2u);
    ASSERT_EQ(events[0].instrument, "BTC-29MAR26-50000-C");
    ASSERT_NEAR(events[0].mark_price, 12.55, 1e-9);
    ASSERT_NEAR(events[0].bid_iv, 0.45, 1e-12);
    ASSERT_EQ(events[1].instrument, "BTC-29MAR26-50000-P");
    ASSERT_NEAR(events[1].ask_price, 10.6, 1e-9);
    ASSERT_NEAR(events[1].delta, -0.30, 1e-12);
}

struct OrderBookLevel {
    double price;
    double size;
};

struct OptionOrderBookL2Event {
    std::string timestamp;
    std::string instrument;
    std::vector<OrderBookLevel> bids;
    std::vector<OrderBookLevel> asks;
};

static std::optional<std::vector<OrderBookLevel>> parse_levels(const std::string& s, const std::string& key) {
    auto pos = s.find("\"" + key + "\"");
    if (pos == std::string::npos) return std::nullopt;
    auto lb = s.find('[', pos);
    if (lb == std::string::npos) return std::nullopt;
    auto rb = s.find(']', lb + 1);
    if (rb == std::string::npos) return std::nullopt;
    std::vector<OrderBookLevel> out;
    std::size_t i = lb + 1;
    while (i < rb) {
        auto obj_start = s.find('{', i);
        if (obj_start == std::string::npos || obj_start >= rb) break;
        auto obj_end = s.find('}', obj_start + 1);
        if (obj_end == std::string::npos || obj_end > rb) break;
        auto find_num_in = [&](const std::string& k) -> std::optional<double> {
            auto pk = s.find("\"" + k + "\"", obj_start);
            if (pk == std::string::npos || pk > obj_end) return std::nullopt;
            auto colon = s.find(':', pk);
            if (colon == std::string::npos || colon > obj_end) return std::nullopt;
            std::size_t start = colon + 1;
            while (start < obj_end && s[start] == ' ') ++start;
            std::size_t end = start;
            while (end < obj_end && (std::isdigit(static_cast<unsigned char>(s[end])) || s[end] == '.' || s[end] == '-' || s[end] == '+')) ++end;
            if (end == start) return std::nullopt;
            return std::stod(s.substr(start, end - start));
        };
        auto p = find_num_in("price");
        auto sz = find_num_in("size");
        if (p && sz) out.push_back(OrderBookLevel{*p, *sz});
        i = obj_end + 1;
    }
    return out;
}

static std::optional<OptionOrderBookL2Event> parse_option_l2_ndjson_line(const std::string& s) {
    auto find_str = [&](const std::string& key) -> std::optional<std::string> {
        auto pos = s.find("\"" + key + "\"");
        if (pos == std::string::npos) return std::nullopt;
        auto colon = s.find(':', pos);
        if (colon == std::string::npos) return std::nullopt;
        auto q1 = s.find('"', colon + 1);
        if (q1 == std::string::npos) return std::nullopt;
        auto q2 = s.find('"', q1 + 1);
        if (q2 == std::string::npos || q2 <= q1 + 1) return std::nullopt;
        return s.substr(q1 + 1, q2 - q1 - 1);
    };
    auto ts = find_str("timestamp");
    auto inst = find_str("instrument");
    auto bids = parse_levels(s, "bids");
    auto asks = parse_levels(s, "asks");
    if (!ts || !inst || !bids || !asks) return std::nullopt;
    return OptionOrderBookL2Event{*ts, *inst, *bids, *asks};
}

TEST(TardisApiUsageTest, BuildsOptionsIncrementalBookUrl) {
    std::string exchange = "deribit";
    std::string dataset = "incremental_book_L2";
    std::string symbol = "BTC-29MAR26-50000-C";
    std::string from_date = "2025-03-18";
    std::string to_date = "2025-03-19";
    std::string url = "https://api.tardis.dev/v3/" + exchange + "/" + dataset + "?from=" + from_date + "&to=" + to_date + "&symbol=" + symbol;
    ASSERT_NE(url.find(exchange), std::string::npos);
    ASSERT_NE(url.find(dataset), std::string::npos);
    ASSERT_NE(url.find("symbol=" + symbol), std::string::npos);
}

TEST(TardisApiUsageTest, ParsesOptionsL2OrderBookNdjsonStream) {
    std::string ndjson =
        "{\"timestamp\":\"2025-03-18T00:00:00Z\",\"instrument\":\"BTC-29MAR26-50000-C\",\"bids\":[{\"price\":12.3,\"size\":5.0},{\"price\":12.2,\"size\":3.0},{\"price\":12.1,\"size\":2.0}],\"asks\":[{\"price\":12.8,\"size\":4.0},{\"price\":12.9,\"size\":2.0},{\"price\":13.0,\"size\":1.0}]}\n"
        "{\"timestamp\":\"2025-03-18T00:00:01Z\",\"instrument\":\"BTC-29MAR26-50000-P\",\"bids\":[{\"price\":10.1,\"size\":6.0}],\"asks\":[{\"price\":10.6,\"size\":5.0},{\"price\":10.7,\"size\":2.5}]}\n";
    std::istringstream ss(ndjson);
    std::string line;
    std::vector<OptionOrderBookL2Event> events;
    while (std::getline(ss, line)) {
        auto ev = parse_option_l2_ndjson_line(line);
        ASSERT_TRUE(ev.has_value());
        events.push_back(*ev);
    }
    for (const auto& e : events) {
        if (!e.bids.empty()) {
            std::cout << e.instrument << " bid0 " << e.bids[0].price << " " << e.bids[0].size << std::endl;
        }
        if (!e.asks.empty()) {
            std::cout << e.instrument << " ask0 " << e.asks[0].price << " " << e.asks[0].size << std::endl;
        }
    }
    ASSERT_EQ(events.size(), 2u);
    ASSERT_EQ(events[0].instrument, "BTC-29MAR26-50000-C");
    ASSERT_EQ(events[0].bids.size(), 3u);
    ASSERT_EQ(events[0].asks.size(), 3u);
    ASSERT_NEAR(events[0].bids[0].price, 12.3, 1e-9);
    ASSERT_NEAR(events[0].asks[0].price, 12.8, 1e-9);
    ASSERT_EQ(events[1].instrument, "BTC-29MAR26-50000-P");
    ASSERT_EQ(events[1].bids.size(), 1u);
    ASSERT_EQ(events[1].asks.size(), 2u);
}
