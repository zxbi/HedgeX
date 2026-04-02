#!/bin/bash

# Exit on any error
set -e

PROJECT_DIR="/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX"
cd "$PROJECT_DIR"

echo "=========================================================="
echo "Step 1: Compiling the 8-Hour Backtest"
echo "=========================================================="
# Build the project
mkdir -p build
cd build
make -j4

echo "=========================================================="
echo "Step 2: Running the 8-Hour Backtest"
echo "=========================================================="
# Run specifically the 8-hour test
./tests/unit_tests --gtest_filter=SystemTest.RunEightHourCSVBacktest

echo "=========================================================="
echo "Step 3: Generating Plots"
echo "=========================================================="
# Plot the results
python3 ../scripts/plot_results.py --dir test_logs

echo "=========================================================="
echo "Done! Backtest logs and plots are in build/test_logs"
echo "=========================================================="
