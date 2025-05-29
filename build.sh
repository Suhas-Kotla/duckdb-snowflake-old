#!/bin/bash
set -e

echo "Building Snowflake DuckDB Extension..."

# Check if DuckDB is built
DUCKDB_DIR="/home/praveen/code/duckdb"
if [ ! -f "$DUCKDB_DIR/build/release/src/libduckdb.so" ] && [ ! -f "$DUCKDB_DIR/build/release/src/libduckdb.a" ]; then
    echo "Error: DuckDB not built. Please build DuckDB first:"
    echo "  cd $DUCKDB_DIR"
    echo "  make"
    exit 1
fi

# Clean previous build
rm -rf build

# Create build directory
mkdir -p build
cd build

# Configure
echo "Configuring..."
cmake .. -DDUCKDB_ROOT=$DUCKDB_DIR

# Build
echo "Building..."
make -j$(nproc)

echo "Build complete!"
echo ""
echo "To test the extension:"
echo "  $DUCKDB_DIR/build/release/duckdb"
echo "  LOAD 'build/snowflake_extension.duckdb_extension';"
echo "  SELECT hello_world();"