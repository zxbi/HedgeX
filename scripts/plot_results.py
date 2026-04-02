import pandas as pd
import matplotlib
matplotlib.use('Agg')  # Headless mode
import matplotlib.pyplot as plt
import argparse
import os

def plot_results(output_dir):
    # 1. PnL Curve
    pnl_file = os.path.join(output_dir, "pnl.csv")
    if os.path.exists(pnl_file):
        df_pnl = pd.read_csv(pnl_file)
        # Convert timestamp from microseconds to hours for easier reading
        df_pnl['TimeHours'] = df_pnl['Timestamp'] / 3600000000.0
        
        plt.figure(figsize=(10, 6))
        plt.plot(df_pnl['TimeHours'], df_pnl['TotalPnL'], label='Total PnL', color='blue')
        plt.plot(df_pnl['TimeHours'], df_pnl['RealizedPnL'], label='Realized PnL', color='green', linestyle='--')
        plt.plot(df_pnl['TimeHours'], df_pnl['UnrealizedPnL'], label='Unrealized PnL', color='red', linestyle='--')
        plt.title('PnL Curve')
        plt.xlabel('Time (Hours)')
        plt.ylabel('PnL')
        plt.legend()
        plt.grid(True)
        plt.savefig(os.path.join(output_dir, "pnl_curve.png"))
        print(f"Saved pnl_curve.png to {output_dir}")

    # 2. Inventory Greeks (Big plot with subplots)
    greeks_file = os.path.join(output_dir, "greeks.csv")
    if os.path.exists(greeks_file):
        df_greeks = pd.read_csv(greeks_file)
        df_greeks['TimeHours'] = df_greeks['Timestamp'] / 3600000000.0
        
        fig, axes = plt.subplots(5, 1, figsize=(12, 18), sharex=True)
        greeks = ['NetDelta', 'NetGamma', 'NetVega', 'NetTheta', 'NetRho']
        colors = ['blue', 'green', 'red', 'purple', 'orange']
        
        for i, greek in enumerate(greeks):
            axes[i].plot(df_greeks['TimeHours'], df_greeks[greek], color=colors[i])
            axes[i].set_ylabel(greek)
            axes[i].grid(True)
        
        axes[-1].set_xlabel('Time (Hours)')
        fig.suptitle('Inventory Greeks Over Time', fontsize=16)
        plt.tight_layout(rect=[0, 0.03, 1, 0.95])
        plt.savefig(os.path.join(output_dir, "greeks_evolution.png"))
        print(f"Saved greeks_evolution.png to {output_dir}")

    # 3. Position by Tenor (Notional concentration)
    pos_file = os.path.join(output_dir, "positions.csv")
    if os.path.exists(pos_file):
        df_pos = pd.read_csv(pos_file)
        df_pos['TimeHours'] = df_pos['Timestamp'] / 3600000000.0
        
        # Calculate Notional in Base Currency
        # For HEDGE (inverse swap): Notional = Quantity * 100 / MarkPrice
        # For Options: Notional = Quantity (since they are priced/sized in BTC)
        def calc_notional(row):
            if pd.isna(row['MarkPrice']) or row['MarkPrice'] == 0:
                return 0.0
            if row['Tenor'] == 'HEDGE':
                return row['NetPosition'] * 100.0 / row['MarkPrice']
            else:
                return row['NetPosition']
                
        df_pos['MarkPrice'] = df_pos['MarkPrice'].replace(0, pd.NA)
        df_pos['Notional'] = df_pos.apply(calc_notional, axis=1)
        
        tenors = df_pos['Tenor'].unique()
        n_tenors = len(tenors)
        if n_tenors > 0:
            fig, axes = plt.subplots(n_tenors, 1, figsize=(12, 4 * n_tenors), sharex=True)
            if n_tenors == 1:
                axes = [axes]
                
            for i, tenor in enumerate(tenors):
                df_tenor = df_pos[df_pos['Tenor'] == tenor]
                axes[i].plot(df_tenor['TimeHours'], df_tenor['Notional'], color='brown')
                axes[i].set_ylabel(f'Notional: {tenor}')
                axes[i].grid(True)
            
            axes[-1].set_xlabel('Time (Hours)')
            fig.suptitle('Notional Concentration by Tenor Over Time (Base Currency)', fontsize=16)
            plt.tight_layout(rect=[0, 0.03, 1, 0.95])
            plt.savefig(os.path.join(output_dir, "positions_by_tenor.png"))
            print(f"Saved positions_by_tenor.png to {output_dir}")

    # 4. Delta Hedging Effectiveness
    if os.path.exists(greeks_file) and os.path.exists(pos_file):
        # We already have df_greeks and df_pos
        # Extract HEDGE position
        df_hedge = df_pos[df_pos['Tenor'] == 'HEDGE'].copy()
        
        # Merge greeks and hedge positions on Timestamp
        df_delta = pd.merge(df_greeks[['Timestamp', 'TimeHours', 'NetDelta']], 
                            df_hedge[['Timestamp', 'NetPosition', 'MarkPrice']], 
                            on='Timestamp', how='inner')
        
        # Assuming inverse perp multiplier = 100 USD
        MULTIPLIER = 100.0 
        # Hedge Delta = Position * Multiplier / MarkPrice
        df_delta['MarkPrice'] = df_delta['MarkPrice'].replace(0, pd.NA)
        df_delta['HedgeDelta'] = df_delta['NetPosition'] * MULTIPLIER / df_delta['MarkPrice']
        
        plt.figure(figsize=(10, 6))
        plt.plot(df_delta['TimeHours'], df_delta['NetDelta'], label='Options Delta (To Hedge)', color='blue')
        plt.plot(df_delta['TimeHours'], df_delta['HedgeDelta'], label='Hedge Delta (Inverse Perp)', color='orange', alpha=0.8)
        
        # Total unhedged delta
        df_delta['TotalDelta'] = df_delta['NetDelta'] + df_delta['HedgeDelta']
        plt.plot(df_delta['TimeHours'], df_delta['TotalDelta'], label='Total Portfolio Delta', color='red', linestyle='--')
        
        plt.title('Delta Hedging Effectiveness (Inverse Contracts)')
        plt.xlabel('Time (Hours)')
        plt.ylabel('Delta (Base Currency)')
        plt.legend()
        plt.grid(True)
        plt.savefig(os.path.join(output_dir, "delta_hedging.png"))
        print(f"Saved delta_hedging.png to {output_dir}")

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--dir", required=True, help="Directory containing CSV files")
    args = parser.parse_args()
    plot_results(args.dir)
