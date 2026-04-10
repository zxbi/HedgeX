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
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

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
            
            // Filter by tenor if specified
            if (!cfg_.target_tenor.empty() && symbol.find(cfg_.target_tenor) == std::string::npos) {
                // If it's the hedge instrument, we should let it through to the DeltaHedger
                // Compare against the constructed hedge instrument, not just cfg_.hedge_instrument
                std::string hedge_inst = cfg_.hedge_instrument;
                if (hedge_inst.empty()) {
                    hedge_inst = "BTC-USD-" + cfg_.target_tenor;
                }
                if (symbol != hedge_inst) {
                    return; 
                }
            }

            // For this example, we'll use underlying price as "spot"
            double mid_price = md.underlying_price; 
            double delta = portfolio_.net_delta(); // Sum of total delta exposure
            
            // Hedging decision
            if (hedger_) {
                // DeltaHedger listens to events on its own via EventDispatcher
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

            // Update IPC
            if (shared_inventory_ && cfg_.shared_memory_index >= 0 && cfg_.shared_memory_index < ipc::MAX_TENORS) {
                auto& state = shared_inventory_->tenors[cfg_.shared_memory_index];
                state.net_delta.store(portfolio_.net_delta(), std::memory_order_relaxed);
                state.net_gamma.store(portfolio_.net_gamma(), std::memory_order_relaxed);
                state.net_vega.store(portfolio_.net_vega(), std::memory_order_relaxed);
                state.net_theta.store(portfolio_.net_theta(), std::memory_order_relaxed);
                state.realized_pnl.store(portfolio_.get_realized_pnl(), std::memory_order_relaxed);
                state.unrealized_pnl.store(portfolio_.get_unrealized_pnl(), std::memory_order_relaxed);

                double longs = 0.0, shorts = 0.0;
                for (const auto& [name, pos] : portfolio_.positions()) {
                    if (pos.quantity > 0) longs += pos.quantity;
                    else if (pos.quantity < 0) shorts += pos.quantity;
                }
                state.total_options_long.store(longs, std::memory_order_relaxed);
                state.total_options_short.store(shorts, std::memory_order_relaxed);
                
                if (hedger_) {
                    state.futures_hedge_qty.store(hedger_->get_underlying_position(), std::memory_order_relaxed);
                }
                state.last_update_time.store(static_cast<uint64_t>(md.timestamp), std::memory_order_relaxed);
            }
        } else if (event->type == events::EventType::INSTRUMENT_EXPIRED) {
            auto exp_event = static_cast<const events::InstrumentExpiredEvent*>(event);
            
            // Check if the expired instrument belongs to our tenor
            if (!cfg_.target_tenor.empty() && exp_event->instrument.find(cfg_.target_tenor) != std::string::npos) {
                // If our portfolio is now empty of this tenor's positions, we should terminate
                if (portfolio_.positions().empty()) {
                    util::log_info("All positions for tenor " + cfg_.target_tenor + " have expired and settled. Terminating process.");
                    
                    // Zero out IPC to avoid zombie stats on the monitor
                    if (shared_inventory_ && cfg_.shared_memory_index >= 0 && cfg_.shared_memory_index < ipc::MAX_TENORS) {
                        auto& state = shared_inventory_->tenors[cfg_.shared_memory_index];
                        state.net_delta.store(0.0, std::memory_order_relaxed);
                        state.net_gamma.store(0.0, std::memory_order_relaxed);
                        state.net_vega.store(0.0, std::memory_order_relaxed);
                        state.net_theta.store(0.0, std::memory_order_relaxed);
                        state.realized_pnl.store(0.0, std::memory_order_relaxed);
                        state.unrealized_pnl.store(0.0, std::memory_order_relaxed);
                        state.total_options_long.store(0.0, std::memory_order_relaxed);
                        state.total_options_short.store(0.0, std::memory_order_relaxed);
                        state.futures_hedge_qty.store(0.0, std::memory_order_relaxed);
                        // We leave last_update_time alone so the monitor knows we are alive but zeroed
                    }
                    running_ = false;
                }
            }
        }
    }

    void Simulator::run(const OptionSpecification& /*opt*/, const string& csv_file) {
        log_info("Starting event-driven simulation...");

        // Setup Event System
        events::EventDispatcher dispatcher;
        
        // Initialize state
        exec_ = std::make_unique<::execution::ExecutionEngine>(cfg_.tx_fixed, cfg_.tx_pct);
        matching_engine_ = std::make_unique<::execution::MatchingEngine>(dispatcher);
        
        // Initialize Delta Hedger with specific hedge instrument
        std::string hedge_inst = cfg_.hedge_instrument;
        if (hedge_inst.empty() && !cfg_.target_tenor.empty()) {
            // Auto-construct the OKX futures symbol for this tenor
            // e.g., if tenor is "250627", the futures symbol is "BTC-USD-250627"
            hedge_inst = "BTC-USD-" + cfg_.target_tenor;
        } else if (hedge_inst.empty()) {
            hedge_inst = "BTC-USD-SWAP"; // Default to perpetual swap
        }
        
        hedger_ = std::make_unique<hedging::DeltaHedger>(portfolio_, *matching_engine_, hedge_inst, cfg_.hedger_threshold);
        
        // Initialize Market Maker
        mm::MarketMakerConfig mm_cfg;
        mm_cfg.base_spread_edge = 0.0;
        mm_cfg.volatility_penalty = 1.0;
        mm_cfg.inventory_skew_factor = 0.001;
        mm_cfg.vega_skew_factor = 0.001;
        mm_cfg.min_allowed_distance_bps = 5.0;
        mm_cfg.tick_size = 0.0005;
        mm_cfg.stale_threshold_seconds = 3.0;
        
        market_maker_ = std::make_unique<mm::MarketMaker>(portfolio_, *matching_engine_, mm_cfg);

        // Setup IPC
        if (cfg_.shared_memory_index >= 0) {
            shm_fd_ = shm_open(ipc::GLOBAL_INVENTORY_SHM_NAME, O_CREAT | O_RDWR, 0666);
            if (shm_fd_ != -1) {
                ftruncate(shm_fd_, sizeof(ipc::SharedGlobalInventory));
                void* ptr = mmap(0, sizeof(ipc::SharedGlobalInventory), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd_, 0);
                if (ptr != MAP_FAILED) {
                    shared_inventory_ = static_cast<ipc::SharedGlobalInventory*>(ptr);
                    log_info("Successfully connected to Shared Memory at index " + to_string(cfg_.shared_memory_index));
                }
            }
        }

        csv_ = std::make_unique<CSVWriter>(csv_file);
        csv_->open(csv_file);
        csv_->write_header({"timestamp", "symbol", "best_bid", "best_ask", "mid_price", "delta", "underlying_pos", "cash", "pnl"});
        
        underlying_pos_ = 0.0;
        cash_ = 0.0;
        pnl_ = 0.0;
        option_notional_ = cfg_.option_notional;

        // Subscribe Listeners
        dispatcher.subscribe(&portfolio_); // Portfolio updates its own cache
        dispatcher.subscribe(this);        // Simulator handles trading logic
        dispatcher.subscribe(hedger_.get());
        dispatcher.subscribe(market_maker_.get());
        dispatcher.subscribe(matching_engine_.get());
        
        // Setup Producer
        events::FeedAdapter feed(dispatcher, cfg_);
        if (!feed.initialize()) {
            log_error("Failed to initialize feed adapter.");
            return;
        }

        // Event-driven loop
        int processed_events = 0;
        while (running_ && feed.process_next_message()) {
            if (dispatcher.has_events()) {
                dispatcher.dispatch_all();
                processed_events++;
            }
        }

        log_info("Simulation finished. Processed " + std::to_string(processed_events) + " events. Results written to " + csv_file);
        
        if (shared_inventory_) {
            munmap(shared_inventory_, sizeof(ipc::SharedGlobalInventory));
            shared_inventory_ = nullptr;
        }
        if (shm_fd_ != -1) {
            close(shm_fd_);
            shm_fd_ = -1;
        }
    }
} // namespace sim