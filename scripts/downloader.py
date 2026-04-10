from datetime import datetime
import calendar
import gzip
import os
import shutil

# Use download_datasets from tardis_dev (newer API)
from tardis_dev.download_datasets import download_datasets
from tardis_dev import get_exchange_details
import logging
import re 

API_KEY = "TD.Fo2R2SYE48fUPs-j.QFTklkDhdkhHLMp.uRGaCeYC0tKYzzl.mfmW2V2Y6A5dOig.jhcq1TBhjLHh6eG.VNT3"
logging.basicConfig(level=logging.DEBUG)

options_exchange = "okex-options"
futures_exchange = "okex-futures"

options_data_types = ["incremental_book_L2", "options_chain"]  # L2 orderbook and Greeks
# Use derivative_ticker for futures to get periodic snapshots instead of high-frequency incremental updates
futures_data_types = ["derivative_ticker"] 

from_date = "2025-06-01"
to_date = "2025-06-02"
download_dir = "/Users/alex/Desktop/OMM/HedgeX/data"

try:
    print(f"Downloading {options_exchange} {options_data_types} from {from_date} to {to_date}")
    download_datasets(
        exchange=options_exchange,
        data_types=options_data_types,
        from_date=from_date,
        to_date=to_date,
        symbols=["OPTIONS"],  # OKX groups all options under 'OPTIONS'
        api_key=API_KEY,
        download_dir=download_dir,
    )
    
    print(f"\nDownloading {futures_exchange} {futures_data_types} from {from_date} to {to_date}")
    download_datasets(
        exchange=futures_exchange,
        data_types=futures_data_types,
        from_date=from_date,
        to_date=to_date,
        symbols=["FUTURES"],  # Assuming OKX groups futures under 'FUTURES'
        api_key=API_KEY,
        download_dir=download_dir,
    )
    
    # Post-processing: Filter only BTC options to save space and loading time
    for dt in options_data_types:
        expected_prefix = f"{options_exchange}_{dt}_{from_date}"
        downloaded_files = [f for f in os.listdir(download_dir) if f.startswith(expected_prefix) and f.endswith(".csv.gz")]
        
        for file_name in downloaded_files:
            raw_file = os.path.join(download_dir, file_name)
            filtered_file = os.path.join(download_dir, f"{options_exchange}_{dt}_{from_date}_BTC.csv.gz")
            
            print(f"Filtering {raw_file} for BTC options only...")
            with gzip.open(raw_file, 'rt') as f_in, gzip.open(filtered_file, 'wt') as f_out:
                header = f_in.readline()
                f_out.write(header)
                
                btc_count = 0
                total_count = 0
                for line in f_in:
                    total_count += 1
                    # OKX options format is BTC-USD-240126-40000-C, so we look for "BTC-"
                    if "BTC-" in line:
                        f_out.write(line)
                        btc_count += 1
                        
            print(f"Filtering complete for {dt}. Kept {btc_count} BTC updates out of {total_count} total updates.")
            print(f"Filtered file saved to: {filtered_file}")

    # Post-processing: Filter only BTC futures
    for dt in futures_data_types:
        expected_prefix = f"{futures_exchange}_{dt}_{from_date}"
        downloaded_files = [f for f in os.listdir(download_dir) if f.startswith(expected_prefix) and f.endswith(".csv.gz")]
        
        for file_name in downloaded_files:
            raw_file = os.path.join(download_dir, file_name)
            filtered_file = os.path.join(download_dir, f"{futures_exchange}_{dt}_{from_date}_BTC.csv.gz")
            
            print(f"Filtering {raw_file} for BTC futures only...")
            with gzip.open(raw_file, 'rt') as f_in, gzip.open(filtered_file, 'wt') as f_out:
                header = f_in.readline()
                f_out.write(header)
                
                btc_count = 0
                total_count = 0
                for line in f_in:
                    total_count += 1
                    if "BTC-" in line:
                        f_out.write(line)
                        btc_count += 1
                        
            print(f"Filtering complete for futures {dt}. Kept {btc_count} BTC updates out of {total_count} total updates.")
            print(f"Filtered file saved to: {filtered_file}")
            
except Exception as e:
    logging.error(f"Failed to download/process data: {e}")
