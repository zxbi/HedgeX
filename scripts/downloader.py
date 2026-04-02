from datetime import datetime
import calendar
import nest_asyncio
import gzip
import os
import shutil
nest_asyncio.apply()

# Use download_datasets from tardis_dev (newer API)
from tardis_dev.download_datasets import download_datasets
from tardis_dev import get_exchange_details
import logging
import re 

API_KEY = "TD.Fo2R2SYE48fUPs-j.QFTklkDhdkhHLMp.uRGaCeYC0tKYzzl.mfmW2V2Y6A5dOig.jhcq1TBhjLHh6eG.VNT3"
logging.basicConfig(level=logging.DEBUG)

exchange = "okex-options"
data_types = ["incremental_book_L2", "options_chain"]  # L2 orderbook and Greeks
from_date = "2025-06-01"
to_date = "2025-06-02"
download_dir = "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/data"

print(f"Downloading {exchange} {data_types} from {from_date} to {to_date}")

try:
    download_datasets(
        exchange=exchange,
        data_types=data_types,
        from_date=from_date,
        to_date=to_date,
        symbols=["OPTIONS"],  # OKX groups all options under 'OPTIONS'
        api_key=API_KEY,
        download_dir=download_dir,
    )
    
    # Post-processing: Filter only BTC options to save space and loading time
    for dt in data_types:
        raw_file = os.path.join(download_dir, f"{exchange}_{dt}_{from_date}_OPTIONS.csv.gz")
        filtered_file = os.path.join(download_dir, f"{exchange}_{dt}_{from_date}_BTC.csv.gz")
        
        if os.path.exists(raw_file):
            print(f"Filtering {raw_file} for BTC options only...")
            with gzip.open(raw_file, 'rt') as f_in, gzip.open(filtered_file, 'wt') as f_out:
                header = f_in.readline()
                f_out.write(header)
                
                btc_count = 0
                total_count = 0
                for line in f_in:
                    total_count += 1
                    if ",BTC-" in line:
                        f_out.write(line)
                        btc_count += 1
                        
            print(f"Filtering complete for {dt}. Kept {btc_count} BTC updates out of {total_count} total updates.")
            print(f"Filtered file saved to: {filtered_file}")
            
except Exception as e:
    logging.error(f"Failed to download/process data: {e}")
