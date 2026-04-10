#ifndef IPC_SHARED_RISK_STATE_HPP
#define IPC_SHARED_RISK_STATE_HPP

#include <atomic>
#include <cstdint>

namespace ipc {

constexpr int MAX_TENORS = 10;
constexpr const char* GLOBAL_INVENTORY_SHM_NAME = "/hedgex_global_inventory";

// Represents the total risk profile for a single tenor
struct TenorRiskState {
    std::atomic<double> net_delta{0.0};
    std::atomic<double> net_gamma{0.0};
    std::atomic<double> net_vega{0.0};
    std::atomic<double> net_theta{0.0};
    
    // PnL
    std::atomic<double> realized_pnl{0.0};
    std::atomic<double> unrealized_pnl{0.0};
    
    // Open Interest / Inventory
    std::atomic<double> total_options_long{0.0};  // Total qty of long contracts
    std::atomic<double> total_options_short{0.0}; // Total qty of short contracts
    std::atomic<double> futures_hedge_qty{0.0};   // Current position in the fixed-term future
    
    std::atomic<uint64_t> last_update_time{0};
};

// The global shared memory block
struct SharedGlobalInventory {
    // Array of risk states, one for each tenor process
    TenorRiskState tenors[MAX_TENORS];
};

} // namespace ipc

#endif // IPC_SHARED_RISK_STATE_HPP
