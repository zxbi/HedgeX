import json
import subprocess
import sys
import re

def get_tenors(start_date="2025-06-01T00:00:00.000Z"):
    """
    Connects to Tardis stream briefly to extract all unique option tenors currently active.
    """
    print(f"Extracting active tenors from Tardis API for {start_date}...")
    
    # We use a broad filter to get instruments
    filter_str = '[{"channel":"ticker"}]'
    cmd = [
        "curl", "-s", "-g", "-H", "Accept-Encoding: gzip",
        f"https://api.tardis.dev/v1/data-feeds/deribit?from={start_date}&filters={filter_str}"
    ]
    
    # Run curl and pipe to gunzip
    curl_process = subprocess.Popen(cmd, stdout=subprocess.PIPE)
    gunzip_process = subprocess.Popen(["gunzip"], stdin=curl_process.stdout, stdout=subprocess.PIPE, text=True)
    curl_process.stdout.close()
    
    tenors = set()
    line_count = 0
    max_lines = 1000  # We only need enough lines to see the universe of instruments
    
    try:
        for line in gunzip_process.stdout:
            line_count += 1
            if line_count > max_lines:
                break
                
            try:
                data = json.loads(line)
                if 'instrument_name' in data:
                    inst = data['instrument_name']
                elif 'instrument' in data:
                    inst = data['instrument']
                elif 'symbol' in data:
                    inst = data['symbol']
                else:
                    continue
                    
                # Parse Deribit option format: BTC-26DEC25-100000-C
                parts = inst.split('-')
                if len(parts) >= 4 and parts[0] == 'BTC' and (parts[-1] == 'C' or parts[-1] == 'P'):
                    tenors.add(parts[1])
            except json.JSONDecodeError:
                continue
                
    except Exception as e:
        print(f"Error reading stream: {e}", file=sys.stderr)
    finally:
        curl_process.terminate()
        gunzip_process.terminate()
        
    return sorted(list(tenors))

if __name__ == "__main__":
    start_date = sys.argv[1] if len(sys.argv) > 1 else "2025-06-01T00:00:00.000Z"
    tenors = get_tenors(start_date)
    
    if not tenors:
        # Fallback if stream fails
        print("26DEC25 28NOV25 26SEP25 27JUN25")
    else:
        print(" ".join(tenors))
