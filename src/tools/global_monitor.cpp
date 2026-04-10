#include <iostream>
#include <iomanip>
#include <thread>
#include <chrono>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

#include "ipc/SharedRiskState.hpp"

using namespace std;
using namespace ipc;

int main() {
    cout << "Starting Global Risk Monitor...\n";

    // Open shared memory
    int shm_fd = shm_open(GLOBAL_INVENTORY_SHM_NAME, O_RDONLY, 0666);
    if (shm_fd == -1) {
        cerr << "Failed to open shared memory. Are the market makers running?\n";
        return 1;
    }

    void* ptr = mmap(0, sizeof(SharedGlobalInventory), PROT_READ, MAP_SHARED, shm_fd, 0);
    if (ptr == MAP_FAILED) {
        cerr << "Failed to mmap shared memory.\n";
        close(shm_fd);
        return 1;
    }

    SharedGlobalInventory* inventory = static_cast<SharedGlobalInventory*>(ptr);

    cout << "Successfully connected to shared memory. Monitoring...\n";
    cout << "=================================================================================\n";

    while (true) {
        double global_delta = 0.0;
        double global_gamma = 0.0;
        double global_vega = 0.0;
        double global_theta = 0.0;
        double global_realized_pnl = 0.0;
        double global_unrealized_pnl = 0.0;
        double global_longs = 0.0;
        double global_shorts = 0.0;
        double global_futures = 0.0;

        for (int i = 0; i < MAX_TENORS; ++i) {
            auto& t = inventory->tenors[i];
            uint64_t last_update = t.last_update_time.load(memory_order_relaxed);
            if (last_update > 0) {
                global_delta += t.net_delta.load(memory_order_relaxed);
                global_gamma += t.net_gamma.load(memory_order_relaxed);
                global_vega += t.net_vega.load(memory_order_relaxed);
                global_theta += t.net_theta.load(memory_order_relaxed);
                global_realized_pnl += t.realized_pnl.load(memory_order_relaxed);
                global_unrealized_pnl += t.unrealized_pnl.load(memory_order_relaxed);
                global_longs += t.total_options_long.load(memory_order_relaxed);
                global_shorts += t.total_options_short.load(memory_order_relaxed);
                global_futures += t.futures_hedge_qty.load(memory_order_relaxed);
            }
        }

        cout << "\033[2J\033[1;1H"; // Clear screen
        cout << "================ GLOBAL RISK INVENTORY ================\n";
        cout << fixed << setprecision(4);
        cout << "Total Delta:  " << global_delta << "\n";
        cout << "Total Gamma:  " << global_gamma << "\n";
        cout << "Total Vega:   " << global_vega << "\n";
        cout << "Total Theta:  " << global_theta << "\n";
        cout << "-------------------------------------------------------\n";
        cout << "Total PnL:    " << (global_realized_pnl + global_unrealized_pnl) << " (Realized: " << global_realized_pnl << " | Unrealized: " << global_unrealized_pnl << ")\n";
        cout << "-------------------------------------------------------\n";
        cout << "Options Long: " << global_longs << " contracts\n";
        cout << "Options Short:" << global_shorts << " contracts\n";
        cout << "Futures Qty:  " << global_futures << " contracts\n";
        cout << "=======================================================\n";
        
        cout << "Per-Tenor Breakdown:\n";
        for (int i = 0; i < MAX_TENORS; ++i) {
            auto& t = inventory->tenors[i];
            if (t.last_update_time.load(memory_order_relaxed) > 0) {
                cout << "  Tenor Index " << i << " | Delta: " << t.net_delta.load(memory_order_relaxed)
                     << " | Gamma: " << t.net_gamma.load(memory_order_relaxed)
                     << " | Futures: " << t.futures_hedge_qty.load(memory_order_relaxed) << "\n";
            }
        }

        this_thread::sleep_for(chrono::milliseconds(500));
    }

    munmap(ptr, sizeof(SharedGlobalInventory));
    close(shm_fd);
    return 0;
}
