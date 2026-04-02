#include "sim/Simulator.hpp"
#include <cmath>
#include <sstream>
#include <iomanip>
#include <fstream>
#include <memory>
#include <unordered_set>
#include "util/Logger.hpp"
#include "portfolio/Portfolio.hpp"
#include "pricing/MarketData.hpp"
#include "events/EventDispatcher.hpp"
#include "events/FeedAdapter.hpp"

using namespace std;
using namespace util;
using namespace pricing;
using namespace hedging;
using namespace mm;
using namespace market;
using namespace greeks;

namespace sim {

    Simulator::Simulator(const SimConfig& cfg) : cfg_(cfg) {}

    void Simulator::on_event(const events::Event* event) {
        if (event->type == events::EventType::MARKET_DATA) {
            auto md_event = static_cast<const events::MarketDataEvent*>(event);
            const auto& md = md_event->data;
            const auto& symbol = md_event->instrument;
            
            // For this example, we'll use underlying price as "spot"
            double mid_price = md.underlying_price; 
            double delta = portfolio_.net_delta(); // Sum of total delta exposure
            
            // Hedging decision
            if (hedger_) {
                // DeltaHedger is now event-driven, but Simulator manually ticks.
                // Simulator needs a refactor if we want to use the event-driven DeltaHedger.
                // For now, we bypass the old decide method.
                // A full integration would pass MarketDataEvents to the EventDispatcher instead.
            }

            // MTM calculation
            double options_mtm = 0.0;
            for (const auto& [name, pos] : portfolio_.positions()) {
                auto m_opt = portfolio_.get_market_data(name);
                if (m_opt) {
                    options_mtm += m_opt->mark_price * pos.quantity * option_notional_;
                }
            }
            double underlying_mtm = underlying_pos_ * mid_price;
            pnl_ = cash_ + options_mtm + underlying_mtm;

            csv_->write_row({
                to_string(md.timestamp),
                symbol,
                to_string(md.bid_price),
                to_string(md.ask_price),
                to_string(mid_price),
                to_string(delta),
                to_string(underlying_pos_),
                to_string(cash_),
                to_string(pnl_)
            });
        }
    }

    void Simulator::run(const OptionSpecification& /*opt*/, const string& csv_file) {
        log_info("Starting event-driven simulation...");

        // Initialize state
        // Since DeltaHedger requires a Portfolio and MatchingEngine now, 
        // the standalone simulator (which is deprecated by the event-driven system)
        // doesn't construct it easily here. We'll leave it null to avoid compilation errors.
        // hedger_ = std::make_unique<DeltaHedger>(...);
        exec_ = std::make_unique<::execution::ExecutionEngine>(cfg_.tx_fixed, cfg_.tx_pct);
        csv_ = std::make_unique<CSVWriter>(csv_file);
        csv_->open(csv_file);
        csv_->write_header({"timestamp", "symbol", "best_bid", "best_ask", "mid_price", "delta", "underlying_pos", "cash", "pnl"});
        
        underlying_pos_ = 0.0;
        cash_ = 0.0;
        pnl_ = 0.0;
        option_notional_ = cfg_.option_notional;

        // Setup Event System
        events::EventDispatcher dispatcher;
        
        // Subscribe Listeners
        dispatcher.subscribe(&portfolio_); // Portfolio updates its own cache
        dispatcher.subscribe(this);        // Simulator handles trading logic
        
        // Setup Producer
        events::FeedAdapter feed(dispatcher, cfg_);
        if (!feed.initialize()) {
            log_error("Failed to initialize feed adapter.");
            return;
        }

        // Event-driven loop
        int processed_events = 0;
        while (feed.process_next_message()) {
            if (dispatcher.has_events()) {
                dispatcher.dispatch_all();
                processed_events++;
            }
        }

        log_info("Simulation finished. Processed " + std::to_string(processed_events) + " events. Results written to " + csv_file);
    }
} // namespace sim