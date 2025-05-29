# Build Instructions

Since this is an out-of-tree DuckDB extension, you have two options:

## Option 1: Build with DuckDB Build System (Recommended)

```bash
# Set DuckDB path
export DUCKDB_DIR=/home/praveen/code/duckdb

# Build using DuckDB's Makefile
make DUCKDB_DIR=$DUCKDB_DIR
```

## Option 2: Standalone Build

First, ensure DuckDB is built:
```bash
cd /home/praveen/code/duckdb
make
```

Then build the extension:
```bash
cd /home/praveen/code/duckdb-snowflake
mkdir -p build
cd build
cmake .. -DDUCKDB_ROOT=/home/praveen/code/duckdb
make
```

## Current Status

The build system needs adjustment for out-of-tree extensions. The CMakeLists.txt needs to properly include DuckDB's extension building macros.

For now, you can:
1. Build DuckDB first at /home/praveen/code/duckdb
2. Copy this extension to /home/praveen/code/duckdb/extension/snowflake
3. Build from there

Or wait for the build system to be fixed for out-of-tree builds.