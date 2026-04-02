#include <gtest/gtest.h>
#include "market/BookBuilder.hpp"
#include "market/OrderBook.hpp"
#include <iostream>
#include <iomanip>

using namespace market;

void print_orderbook(const std::string& instrument, const OrderBook* book, size_t levels = 10) {
    if (!book) {
        std::cout << "Orderbook for " << instrument << " not found." << std::endl;
        return;
    }
    
    auto asks = book->get_top_asks(levels);
    auto bids = book->get_top_bids(levels);
    
    std::cout << "\n=========================================\n";
    std::cout << " Orderbook: " << instrument << "\n";
    std::cout << "=========================================\n";
    std::cout << std::setw(15) << "Ask Size" << " | " << std::setw(10) << "Price" << "\n";
    std::cout << "-----------------------------------------\n";
    
    // Print asks in reverse order (highest price first, down to best ask)
    for (auto it = asks.rbegin(); it != asks.rend(); ++it) {
        std::cout << std::setw(15) << std::fixed << std::setprecision(1) << it->size 
                  << " | " << std::setw(10) << std::fixed << std::setprecision(4) << it->price << "\n";
    }
    
    std::cout << "-----------------------------------------\n";
    std::cout << std::setw(15) << "Bid Size" << " | " << std::setw(10) << "Price" << "\n";
    std::cout << "-----------------------------------------\n";
    
    // Print bids (best bid first, down to lowest price)
    for (const auto& bid : bids) {
        std::cout << std::setw(15) << std::fixed << std::setprecision(1) << bid.size 
                  << " | " << std::setw(10) << std::fixed << std::setprecision(4) << bid.price << "\n";
    }
    std::cout << "=========================================\n\n";
}

TEST(BookBuilderTest, ReconstructsL2Book) {
    BookBuilder builder;
    
    // 1. Fetch Initial Snapshot from Tardis HTTP API
    std::string symbol = "BTC-29MAR24-50000-C"; // Use a historical symbol for free Tardis access
    std::string date = "2024-01-01";
    
    std::cout << "Fetching real Tardis snapshot for " << symbol << " at time " << date << "..." << std::endl;
    
    bool success = builder.initialize_from_snapshot("deribit", symbol, date);
    ASSERT_TRUE(success) << "Failed to fetch and process snapshot from Tardis";
    
    const OrderBook* book = builder.get_book(symbol);
    ASSERT_NE(book, nullptr);
    
    // Print the initial real orderbook state (showing full 10 levels)
    std::cout << "Initial Real Orderbook Snapshot:" << std::endl;
    print_orderbook(symbol, book, 10);
    
    // 2. Incremental Update - use Tardis/Deribit incremental format
    // Real Deribit updates are of the form ["change", price, size] or ["new", price, size] or ["delete", price, 0]
    std::vector<std::string> updates = {
        // Tighten spread by adding new best bid/ask
        R"({"type":"update","instrument_name":"BTC-29MAR24-50000-C","bids":[["new",0.0700,5.0]],"asks":[["new",0.0710,2.5]]})",
        
        // Remove a deep level
        R"({"type":"update","instrument_name":"BTC-29MAR24-50000-C","bids":[["delete",0.0685,0.0]],"asks":[]})",
        
        // Change size of an existing level
        R"({"type":"update","instrument_name":"BTC-29MAR24-50000-C","bids":[],"asks":[["change",0.0715,20.0]]})"
    };
    
    std::cout << "Applying incremental updates..." << std::endl;
    for (const auto& upd : updates) {
        builder.process_incremental_message(upd);
    }
    
    // Validate that the new top of book reflects the updates
    EXPECT_NEAR(book->get_best_bid(), 0.0700, 1e-9);
    EXPECT_NEAR(book->get_best_ask(), 0.0710, 1e-9);
    
    std::cout << "Orderbook after incremental updates:" << std::endl;
    print_orderbook(symbol, book, 10);
}

TEST(BookBuilderTest, ProcessesTickerUpdates) {
    market::BookBuilder builder;
    std::string symbol = "BTC-29MAR24-50000-C";

    // 1. Process a ticker update with greeks
    std::string ticker_msg = R"({
        "type": "update",
        "instrument_name": "BTC-29MAR24-50000-C",
        "timestamp": "1710000000000",
        "greeks": {
            "delta": 0.55,
            "gamma": 0.0012,
            "vega": 2.34,
            "theta": -1.45,
            "rho": 0.05
        },
        "underlying_price": 52000.5,
        "mark_price": 0.065,
        "mark_iv": 65.4
    })";

    auto md_opt = builder.process_incremental_message(ticker_msg);
    ASSERT_TRUE(md_opt.has_value());
    
    pricing::MarketData md = md_opt.value();
    EXPECT_NEAR(md.delta, 0.55, 1e-6);
    EXPECT_NEAR(md.gamma, 0.0012, 1e-6);
    EXPECT_NEAR(md.vega, 2.34, 1e-6);
    EXPECT_NEAR(md.theta, -1.45, 1e-6);
    EXPECT_NEAR(md.rho, 0.05, 1e-6);
    EXPECT_NEAR(md.underlying_price, 52000.5, 1e-6);
    EXPECT_NEAR(md.mark_price, 0.065, 1e-6);
    EXPECT_NEAR(md.mark_iv, 65.4, 1e-6);

    // 2. Process an orderbook update and verify greeks persist
    std::string book_msg = R"({"type":"update","instrument_name":"BTC-29MAR24-50000-C","bids":[["new",0.0640,5.0]],"asks":[["new",0.0660,2.5]]})";
    auto md_opt2 = builder.process_incremental_message(book_msg);
    ASSERT_TRUE(md_opt2.has_value());

    pricing::MarketData md2 = md_opt2.value();
    EXPECT_NEAR(md2.bid_price, 0.0640, 1e-6);
    EXPECT_NEAR(md2.ask_price, 0.0660, 1e-6);
    // Greeks should still be present
    EXPECT_NEAR(md2.delta, 0.55, 1e-6);
    EXPECT_NEAR(md2.underlying_price, 52000.5, 1e-6);
}
