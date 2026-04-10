import subprocess
import time
import sys
import os
import signal

# Import the existing get_tenors logic from the other script
sys.path.append(os.path.dirname(os.path.abspath(__file__)))
from extract_tenors import get_tenors

MAX_TENORS = 10
CHECK_INTERVAL_SECONDS = 3600  # Check for new/expired tenors every hour

active_processes = {}  # tenor -> {"proc": subprocess, "shm_index": int}
available_shm_indices = list(range(MAX_TENORS))
global_monitor_proc = None

def spawn_tenor_process(tenor):
    if not available_shm_indices:
        print(f"[Supervisor] Warning: Cannot spawn process for {tenor}. Max limit ({MAX_TENORS}) reached.")
        return

    shm_index = available_shm_indices.pop(0)
    
    # Format the hedge instrument based on OKX futures naming convention
    # e.g., if tenor is "250627", the futures symbol is "BTC-USD-250627"
    hedge_inst = f"BTC-USD-{tenor}"
    
    cmd = [
        "./options-mm",
        "--role=maker",
        f"--tenor={tenor}",
        f"--hedge={hedge_inst}",
        f"--shm_index={shm_index}"
    ]
    
    print(f"[Supervisor] Spawning Tenor Process for {tenor} (Index: {shm_index})...")
    
    # We run from the build directory
    proc = subprocess.Popen(cmd, cwd=os.path.join(os.path.dirname(__file__), "../build"))
    active_processes[tenor] = {"proc": proc, "shm_index": shm_index}

def cleanup_dead_processes():
    dead_tenors = []
    for tenor, info in active_processes.items():
        proc = info["proc"]
        if proc.poll() is not None:  # Process has terminated
            print(f"[Supervisor] Tenor Process for {tenor} has terminated (Expiry or Crash). Reclaiming SHM Index {info['shm_index']}.")
            available_shm_indices.append(info["shm_index"])
            dead_tenors.append(tenor)
            
    for tenor in dead_tenors:
        del active_processes[tenor]

def shutdown(signum, frame):
    print("\n[Supervisor] Shutting down all child processes...")
    if global_monitor_proc:
        global_monitor_proc.terminate()
        
    for tenor, info in active_processes.items():
        info["proc"].terminate()
        
    sys.exit(0)

if __name__ == "__main__":
    signal.signal(signal.SIGINT, shutdown)
    signal.signal(signal.SIGTERM, shutdown)

    start_date = sys.argv[1] if len(sys.argv) > 1 else "2025-06-01T00:00:00.000Z"
    
    build_dir = os.path.join(os.path.dirname(__file__), "../build")
    
    print("[Supervisor] Starting Global Risk Monitor...")
    # Redirect global monitor output to a text file
    monitor_out = open(os.path.join(build_dir, "test_logs", "global_monitor.log"), "w")
    global_monitor_proc = subprocess.Popen(["./global_monitor"], cwd=build_dir, stdout=monitor_out, stderr=subprocess.STDOUT)
    time.sleep(1)

    while True:
        # 1. Clean up any processes that died (e.g. because their tenor expired)
        cleanup_dead_processes()
        
        # 2. Check the data feed for the current active tenors
        print(f"[Supervisor] Checking Tardis feed for active tenors starting around {start_date}...")
        current_tenors = get_tenors(start_date)
        
        if not current_tenors:
            print("[Supervisor] Could not fetch tenors. Will retry later.")
        else:
            # 3. Spawn processes for new tenors
            for tenor in current_tenors:
                if tenor not in active_processes:
                    spawn_tenor_process(tenor)
                    
        # Sleep for the interval before checking again
        # We wake up frequently to check for dead processes, but only query Tardis every CHECK_INTERVAL_SECONDS
        for _ in range(CHECK_INTERVAL_SECONDS):
            cleanup_dead_processes()
            time.sleep(1)
            
        # In a real streaming environment, start_date would be advanced to "now"
        # start_date = get_current_sim_time()
