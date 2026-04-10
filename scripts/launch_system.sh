#!/bin/bash

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"

START_DATE="2025-06-01T00:00:00.000Z"

echo "Root: $ROOT_DIR"
cd "$BUILD_DIR"

echo "Building project..."
cmake ..
make -j

echo "Starting Supervisor process..."
python3 "$ROOT_DIR/scripts/supervisor.py" "$START_DATE"
