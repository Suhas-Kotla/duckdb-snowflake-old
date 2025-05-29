# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

This is a DuckDB Snowflake extension that enables reading data from Snowflake databases. It provides connection management and table scanning functionality.

## Build Commands

```bash
# Prerequisites: DuckDB must be built first at /home/praveen/code/duckdb

# Don't clean, ask user first!

# Build the extension using make
make

```

## Architecture

### Extension Structure
- **Main entry point**: `src/snowflake_extension.cpp` - Contains the `Load()` function where all extension functions are registered
- **Function implementations**: `src/snowflake_functions.cpp` - Table functions and connection management
- **Headers**: `src/include/snowflake/*.hpp` - Extension interface definitions
- **Build configuration**: `extension_config.cmake` - Add new source files here

### Key Components
- **Connection Management**: `src/snowflake_connection.cpp` - Handles authentication and session management
- **Type Mapping**: `src/snowflake_type_mapper.cpp` - Maps between Snowflake and DuckDB types
- **Table Reading**: `src/snowflake_table_reader.cpp` - Reads data from Snowflake tables
- **Mock Data**: `src/snowflake_mock.cpp` - Provides test data for development

### Adding New Functions
1. Define the function logic in `src/snowflake_functions.cpp` or create new source files
2. Register in the `Load()` method in `snowflake_extension.cpp`
3. Add source files to `extension_config.cmake` if creating new files
4. Create tests in `test/sql/` directory

### Testing
- Tests use SQL format in `test/sql/*.test` files
- Format: SQL query followed by `----` and expected output
- Test NULL handling and edge cases

## Development Workflow

1. Modify source code
2. Run `make` to build
3. Test with: `./build/release/duckdb -c "LOAD 'build/release/extension/snowflake/snowflake.duckdb_extension'; SELECT your_function();"`
4. Add SQL tests for new functionality
5. Run `make test` to verify

## Current Features

- Create and manage Snowflake connections
- Scan Snowflake tables using `snowflake_scan()` function
- Basic data type mapping
- Mock data support for testing
- Connection pooling

See `SNOWFLAKE_EXTENSION_PLAN.md` for development roadmap.