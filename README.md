# DuckDB Snowflake Extension

A DuckDB extension that provides connectivity to Snowflake data warehouses, enabling seamless integration between DuckDB's local analytical capabilities and Snowflake's cloud data platform.

## Features

- **Direct Snowflake Connectivity**: Query Snowflake tables directly from DuckDB
- **Connection Management**: Create, manage, and reuse multiple Snowflake connections
- **Hybrid Analytics**: Join Snowflake data with local DuckDB tables
- **SQL Pushdown**: Execute queries on Snowflake for optimal performance
- **Mock Data Support**: Built-in test data for development without Snowflake access

## Documentation

- **[Quick Start Guide](QUICK_START.md)** - Get up and running in 5 minutes
- **[Usage Guide](USAGE.md)** - Comprehensive documentation with examples
- **[API Reference](USAGE.md#api-reference)** - Detailed function documentation

## Functions

### Connection Management
- `create_snowflake_connection()` - Create a new Snowflake connection
- `list_snowflake_connections()` - List all active connections
- `close_snowflake_connection()` - Close a connection

### Data Access
- `snowflake_scan()` - Query Snowflake tables and execute SQL

### Utility Functions (for testing)
- `hello_world()` - Returns "Hello, DuckDB Extension!"
- `greet(name)` - Returns a personalized greeting

## Quick Example

```sql
-- Load the extension
LOAD 'snowflake.duckdb_extension';

-- Create a connection
SELECT create_snowflake_connection('myconn', 'account.region', 'user', 'pass');

-- Query Snowflake data
SELECT * FROM snowflake_scan('myconn', 'PUBLIC', 'customers');

-- Join with local data
SELECT * FROM snowflake_scan('myconn', 'PUBLIC', 'orders') o
JOIN local_customers c ON o.customer_id = c.id;
```

## Building

### Prerequisites

- DuckDB source code
- C++11 compatible compiler  
- CMake 3.5+
- libcurl development libraries

### Build Steps

```bash
# Clone DuckDB submodule if needed
git submodule init
git submodule update

# Build the extension
./build.sh

# Or use make
make
```

The extension will be built at: `build/release/extension/snowflake/snowflake.duckdb_extension`

## Testing

```bash
# Run basic function tests
./run_tests.sh

# Run all tests including connection tests
./test_snowflake_connection.sh

# Run specific SQL tests
make test
```

## Usage Examples

### Basic Connection

```sql
-- Start DuckDB with unsigned extension support
-- $ duckdb -unsigned

-- Load the extension
LOAD 'build/release/extension/snowflake/snowflake.duckdb_extension';

-- Create connection
SELECT create_snowflake_connection(
    'prod',
    'mycompany.us-east-1',
    'analyst',
    'password'
);

-- Query data
SELECT COUNT(*) FROM snowflake_scan('prod', 'PUBLIC', 'sales');
```

### Advanced Analytics

```sql
-- Combine Snowflake and local data
CREATE TABLE local_targets (region VARCHAR, target DECIMAL);
INSERT INTO local_targets VALUES ('EAST', 1000000), ('WEST', 800000);

SELECT 
    s.region,
    SUM(s.amount) as actual_sales,
    t.target,
    (SUM(s.amount) / t.target * 100) as achievement_pct
FROM snowflake_scan('prod', 'SELECT region, amount FROM sales') s
JOIN local_targets t ON s.region = t.region
GROUP BY s.region, t.target;
```

## Development

For development details and contribution guidelines, see:
- [Development Setup](DEVELOPMENT_SETUP.md)
- [Extension Plan](SNOWFLAKE_EXTENSION_PLAN.md)
- [Claude.md](CLAUDE.md) - AI assistant guidelines

## License

This extension is distributed under the MIT License. See LICENSE file for details.