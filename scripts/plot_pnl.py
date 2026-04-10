import pandas as pd
import matplotlib.pyplot as plt
import os
import glob

# Find the most recent portfolio log file
log_file = "/Users/alex/Desktop/OMM/HedgeX/build/test_logs/pnl.csv"
print(f"Reading {log_file}...")

try:
    df = pd.read_csv(log_file)
    
    # Ensure columns exist
    if 'Timestamp' not in df.columns or 'TotalPnL' not in df.columns:
        print(f"Columns missing in {log_file}")
        print("Available columns:", df.columns)
        exit(1)
        
    # Convert timestamps (assuming they are microseconds from your output)
    # The timestamps look like 1748736000032000.000000 which is microseconds
    df['datetime'] = pd.to_datetime(df['Timestamp'], unit='us')
    
    # Plot
    plt.figure(figsize=(12, 6))
    plt.plot(df['datetime'], df['TotalPnL'], label='Total PnL', color='blue')
    
    # Add Delta if available
    if 'NetDelta' in df.columns:
        ax2 = plt.twinx()
        ax2.plot(df['datetime'], df['NetDelta'], label='Net Delta', color='red', alpha=0.3, linestyle='--')
        ax2.set_ylabel('Net Delta', color='red')
        ax2.tick_params(axis='y', labelcolor='red')

    plt.title('1-Hour Backtest PnL (Tenor: 250627)')
    plt.xlabel('Time')
    plt.ylabel('PnL (USD)')
    
    # Combine legends
    lines, labels = plt.gca().get_legend_handles_labels()
    if 'NetDelta' in df.columns:
        lines2, labels2 = ax2.get_legend_handles_labels()
        lines += lines2
        labels += labels2
    plt.legend(lines, labels, loc='upper left')
    
    plt.grid(True, alpha=0.3)
    plt.tight_layout()
    
    output_path = "/Users/alex/Desktop/OMM/HedgeX/build/test_logs/pnl_plot.png"
    plt.savefig(output_path)
    print(f"Plot saved successfully to {output_path}")
    
except Exception as e:
    print(f"Error plotting: {e}")