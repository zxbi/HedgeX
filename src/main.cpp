#include <iostream>
#include "sim/Simulator.hpp"
#include "pricing/OptionSpecification.hpp"
#include "util/Logger.hpp"

/*
 * Main: constructs a simple simulation config and runs one simulation.
 *
 * This file shows how to hook up components. For production you'd parse JSON
 * configs and wire together many more options.
 */

using namespace std;
using namespace sim;
using namespace pricing;
using namespace util;

int main(int argc, char** argv) {
    log_info("Options Market Maker - Starter Simulation");

    SimConfig cfg;
    cfg.S0 = 100.0;
    cfg.mu = 0.0;
    cfg.sigma = 0.2;
    cfg.r = 0.01;
    cfg.current_time = 0.0;
    cfg.end_time = 0.5;
    cfg.dt = 0.5 / 100.0;
    cfg.option_notional = 100.0; // each option contract = 100 shares (if desired)
    cfg.hedger_threshold = 0.5; // hedge when difference > 0.5 shares
    cfg.tx_fixed = 0.0;
    cfg.tx_pct = 0.00025;
    cfg.seed = 12345;
    
    // Event-driven backtest settings
    cfg.exchange = "deribit";
    cfg.symbols = {}; // Empty means all symbols
    cfg.start_time_iso = "2025-06-01T00:00:00.000Z";
    cfg.historical_data_file = ""; // Use API stream directly if empty

    // Parse basic CLI args
    for (int i = 1; i < argc; ++i) {
        string arg = argv[i];
        if (arg.find("--tenor=") == 0) {
            cfg.target_tenor = arg.substr(8);
        } else if (arg.find("--hedge=") == 0) {
            cfg.hedge_instrument = arg.substr(8);
        } else if (arg.find("--shm_index=") == 0) {
            cfg.shared_memory_index = stoi(arg.substr(12));
        } else if (arg.find("--role=") == 0) {
            // Ignored by maker, handled in launch script
        }
    }

    if (!cfg.target_tenor.empty()) {
        log_info("Running isolated for tenor: " + cfg.target_tenor);
        log_info("Hedging with: " + cfg.hedge_instrument);
    }

    Simulator simulator(cfg);

    OptionSpecification opt(core::OptionType::Call, 100.0, 0.5, 0.2);

    simulator.run(opt, "results/simulation_output.csv");

    log_info("Done.");
}