import gzip
import csv
import sys

def merge_data(options_file, futures_file, output_file):
    print(f"Merging {options_file} and {futures_file} into {output_file}")
    
    with gzip.open(options_file, 'rt') as opt_f, \
         gzip.open(futures_file, 'rt') as fut_f, \
         gzip.open(output_file, 'wt', newline='') as out_f:
        
        opt_reader = csv.reader(opt_f)
        fut_reader = csv.reader(fut_f)
        
        # Read headers
        opt_header = next(opt_reader)
        fut_header = next(fut_reader)
        
        # The L2 file has: exchange,symbol,timestamp,local_timestamp,is_snapshot,side,price,amount
        # The ticker file has: exchange,symbol,timestamp,local_timestamp,ask_price,ask_amount,bid_price,bid_amount,...
        
        # We need to write the futures data in L2 format so the C++ code can parse it identically
        # Let's map futures ticker to L2 format
        # For futures we will generate two rows per ticker update: one for bid, one for ask (is_snapshot=true to replace the level)
        
        out_writer = csv.writer(out_f)
        out_writer.writerow(opt_header) # Use L2 header
        
        # Helper to convert a futures row into two L2 rows
        # index mapping for derivative_ticker:
        # 0: exchange, 1: symbol, 2: timestamp, 3: local_timestamp
        # 4: ask_price, 5: ask_amount, 6: bid_price, 7: bid_amount
        def futures_to_l2(row):
            if len(row) < 8: return []
            exchange = row[0]
            symbol = row[1]
            timestamp = row[2]
            local_timestamp = row[3]
            ask_price = row[4]
            ask_amount = row[5]
            bid_price = row[6]
            bid_amount = row[7]
            
            rows = []
            if bid_price and bid_amount:
                rows.append([exchange, symbol, timestamp, local_timestamp, "true", "bid", bid_price, bid_amount])
            if ask_price and ask_amount:
                rows.append([exchange, symbol, timestamp, local_timestamp, "true", "ask", ask_price, ask_amount])
            return rows

        # Merge sort based on timestamp (column 2)
        opt_row = next(opt_reader, None)
        fut_row = next(fut_reader, None)
        
        count = 0
        while opt_row is not None or fut_row is not None:
            if opt_row is not None and (fut_row is None or int(opt_row[2]) <= int(fut_row[2])):
                out_writer.writerow(opt_row)
                opt_row = next(opt_reader, None)
            else:
                l2_rows = futures_to_l2(fut_row)
                for r in l2_rows:
                    out_writer.writerow(r)
                fut_row = next(fut_reader, None)
                
            count += 1
            if count % 1000000 == 0:
                print(f"Processed {count} rows...")
                
    print(f"Merge complete! Wrote {count} rows.")

if __name__ == "__main__":
    base_dir = "/Users/alex/Desktop/OMM/HedgeX/data"
    options = f"{base_dir}/okex-options_incremental_book_L2_2025-06-01_BTC.csv.gz"
    futures = f"{base_dir}/okex-futures_derivative_ticker_2025-06-01_BTC.csv.gz"
    output = f"{base_dir}/merged_L2_2025-06-01_BTC.csv.gz"
    
    merge_data(options, futures, output)