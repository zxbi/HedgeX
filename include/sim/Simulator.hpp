#ifndef SIMULATOR_HPP
#define SIMULATOR_HPP

#include "../market/UnderlyingSimulator.hpp"
#include "../market/BookBuilder.hpp"
#include "../pricing/OptionSpecification.hpp"
// #include "../pricing/BinomialTree.hpp"
// #include "../pricing/BlackScholes.hpp"
#include "../greeks/GreeksCalculator.hpp"
#include "../hedging/DeltaHedger.hpp"
#include "../execution/ExecutionEngine.hpp"
#include "../execution/MatchingEngine.hpp"
#include "../mm/MarketMaker.hpp"
#include "../util/CSVWriter.hpp"
#include "../portfolio/Portfolio.hpp"
#include "../events/EventListener.hpp"
#include "../events/Event.hpp"
#include "../ipc/SharedRiskState.hpp"
#include <string>
#include <memory>
using namespace std;

/*
 * Simulator orchestrates:
 *  - generating underlying path
 *  - at each step: price option, compute Greeks, decide hedges, execute trades
 *  - track inventory and P&L
 *
 * This is a simple, single-option scenario orchestrator for demonstration.
 */

namespace sim {
    struct SimConfig {
        double current_time; // Replaces 'steps' and 'T' with absolute time
        double end_time;     // Time at which simulation stops
        double dt;           // Time step duration
        double S0;
        double mu;
        double sigma;
        double r;
        double option_notional; // how many shares per option contract (1 by default)
        double hedger_threshold;
        double tx_fixed;
        double tx_pct;
        uint64_t seed;
        
        // Event-driven / Historical Data settings
        std::string exchange = "deribit";
        std::vector<std::string> symbols;
        std::string historical_data_file = ""; // Path to Tardis NDJSON
        std::string start_time_iso = ""; // ISO time for initial snapshot e.g., "2024-01-01T00:00:00.000Z"
        
        // IPC / Multi-process isolation
        std::string target_tenor = "";             // e.g., "26DEC25"
        std::string hedge_instrument = "BTC-PERP"; // e.g., "BTC-26DEC25-FUT"
        int shared_memory_index = -1;              // -1 means do not publish to IPC
    };

    class Simulator : public events::EventListener {
    public:
        Simulator(const SimConfig& cfg);    
        void run(const pricing::OptionSpecification& opt, const std::string& csv_file);
        
        // Event listener callback for trading logic
        void on_event(const events::Event* event) override;

    private:
        SimConfig cfg_;
        
        // Trading state
        std::unique_ptr<::execution::MatchingEngine> matching_engine_;
        std::unique_ptr<hedging::DeltaHedger> hedger_;
        std::unique_ptr<mm::MarketMaker> market_maker_;
        portfolio::Portfolio portfolio_;
        std::unique_ptr<::execution::ExecutionEngine> exec_;
        std::unique_ptr<util::CSVWriter> csv_;
        
        double underlying_pos_ = 0.0;
        double cash_ = 0.0;
        double pnl_ = 0.0;
        double option_notional_ = 1.0;

        // IPC
        ipc::SharedGlobalInventory* shared_inventory_ = nullptr;
        int shm_fd_ = -1;
        bool running_ = true;
    };
} 

#endif 