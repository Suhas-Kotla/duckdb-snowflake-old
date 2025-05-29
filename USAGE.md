# DuckDB Snowflake Extension Usage Guide

## Overview

The DuckDB Snowflake Extension allows you to connect to Snowflake data warehouses and query data directly from DuckDB. This extension provides seamless integration between DuckDB's local analytical capabilities and Snowflake's cloud data warehouse.

## Table of Contents

1. [Installation](#installation)
2. [Loading the Extension](#loading-the-extension)
3. [Connection Management](#connection-management)
4. [Querying Snowflake Data](#querying-snowflake-data)
5. [Advanced Usage](#advanced-usage)
6. [API Reference](#api-reference)
7. [Examples](#examples)
8. [Troubleshooting](#troubleshooting)

## Installation

### Building from Source

```bash
# Clone the repository
git clone <repository-url>
cd duckdb-extension

# Build the extension
./build.sh

# The extension will be available at:
# build/release/extension/snowflake/snowflake.duckdb_extension
```

### Prerequisites

- DuckDB v0.10.0 or higher
- C++11 compatible compiler
- CMake 3.5+
- libcurl (for HTTP requests to Snowflake)

## Loading the Extension

### Method 1: Direct Load (Unsigned)

```sql
-- Start DuckDB with unsigned extension support
-- Command line: duckdb -unsigned

-- Load the extension
LOAD '/path/to/snowflake.duckdb_extension';
```

### Method 2: Install and Load

```sql
-- Install from local file
INSTALL '/path/to/snowflake.duckdb_extension';

-- Load the installed extension
LOAD snowflake;
```

## Connection Management

### Creating a Connection

The extension provides multiple ways to create a connection to Snowflake:

#### Basic Connection (Required Parameters Only)

```sql
SELECT create_snowflake_connection(
    'my_connection',           -- connection_name (unique identifier)
    'myaccount.us-east-1',    -- account (Snowflake account identifier)
    'myusername',             -- user
    'mypassword'              -- password
);
```

#### Full Connection (All Parameters)

```sql
SELECT create_snowflake_connection(
    'my_connection',          -- connection_name
    'myaccount.us-east-1',   -- account
    'myusername',            -- user
    'mypassword',            -- password
    'COMPUTE_WH',            -- warehouse (optional)
    'MYDB',                  -- database (optional)
    'PUBLIC',                -- schema (optional)
    'SYSADMIN'               -- role (optional)
);
```

### Listing Connections

```sql
-- View all active connections
SELECT * FROM list_snowflake_connections();
```

Output columns:
- `connection_name`: Unique identifier for the connection
- `account`: Snowflake account
- `user`: Username
- `warehouse`: Current warehouse
- `database`: Current database
- `schema`: Current schema
- `role`: Current role

### Closing Connections

```sql
-- Close a specific connection
SELECT close_snowflake_connection('my_connection');
```

## Querying Snowflake Data

### Using snowflake_scan

The `snowflake_scan` function allows you to execute queries on Snowflake and retrieve results in DuckDB:

```sql
-- Basic query
SELECT * FROM snowflake_scan('my_connection', 'schema_name', 'table_name');

-- With custom SQL
SELECT * FROM snowflake_scan('my_connection', 'SELECT * FROM customers WHERE state = ''CA''');
```

### Query Examples

#### Simple Table Scan
```sql
-- Query entire table
SELECT * 
FROM snowflake_scan('my_connection', 'PUBLIC', 'CUSTOMERS')
LIMIT 10;
```

#### Filtered Query
```sql
-- Apply filters on Snowflake side
SELECT customer_id, name, total_sales
FROM snowflake_scan('my_connection', 
    'SELECT customer_id, name, total_sales 
     FROM sales.customers 
     WHERE total_sales > 1000'
);
```

#### Aggregation
```sql
-- Aggregate Snowflake data
SELECT 
    COUNT(*) as customer_count,
    AVG(total_sales) as avg_sales
FROM snowflake_scan('my_connection', 'PUBLIC', 'CUSTOMERS');
```

## Advanced Usage

### Joining Snowflake and Local Data

One of the most powerful features is the ability to join Snowflake data with local DuckDB tables:

```sql
-- Create local table
CREATE TABLE local_customer_segments AS 
SELECT * FROM (VALUES 
    (1, 'Premium'),
    (2, 'Standard'),
    (3, 'Basic')
) AS t(customer_id, segment);

-- Join with Snowflake data
SELECT 
    sf.customer_id,
    sf.name,
    sf.email,
    ls.segment
FROM snowflake_scan('my_connection', 'PUBLIC', 'CUSTOMERS') sf
JOIN local_customer_segments ls 
    ON sf.customer_id = ls.customer_id;
```

### Using CTEs with Snowflake Data

```sql
WITH snowflake_customers AS (
    SELECT * 
    FROM snowflake_scan('my_connection', 'PUBLIC', 'CUSTOMERS')
    WHERE is_active = true
),
high_value_customers AS (
    SELECT customer_id
    FROM snowflake_scan('my_connection', 'PUBLIC', 'ORDERS')
    GROUP BY customer_id
    HAVING SUM(amount) > 10000
)
SELECT 
    sc.customer_id,
    sc.name,
    sc.email
FROM snowflake_customers sc
JOIN high_value_customers hvc 
    ON sc.customer_id = hvc.customer_id;
```

### Materialized Views from Snowflake Data

```sql
-- Create a materialized view from Snowflake data
CREATE TABLE customer_summary AS
SELECT 
    customer_id,
    name,
    COUNT(*) as order_count,
    SUM(amount) as total_amount
FROM snowflake_scan('my_connection', 
    'SELECT c.customer_id, c.name, o.amount 
     FROM customers c 
     JOIN orders o ON c.customer_id = o.customer_id'
)
GROUP BY customer_id, name;
```

## API Reference

### Functions

#### create_snowflake_connection
Creates a new connection to Snowflake.

**Syntax:**
```sql
create_snowflake_connection(
    connection_name VARCHAR,
    account VARCHAR,
    user VARCHAR,
    password VARCHAR,
    [warehouse VARCHAR],
    [database VARCHAR],
    [schema VARCHAR],
    [role VARCHAR]
) -> VARCHAR
```

**Returns:** Success message or error

#### close_snowflake_connection
Closes an existing Snowflake connection.

**Syntax:**
```sql
close_snowflake_connection(connection_name VARCHAR) -> VARCHAR
```

**Returns:** Success message

#### list_snowflake_connections
Lists all active Snowflake connections.

**Syntax:**
```sql
list_snowflake_connections() -> TABLE
```

**Returns:** Table with connection details

#### snowflake_scan
Executes a query on Snowflake and returns results.

**Syntax:**
```sql
snowflake_scan(
    connection_name VARCHAR,
    schema_name VARCHAR,
    table_name VARCHAR
) -> TABLE

-- OR

snowflake_scan(
    connection_name VARCHAR,
    query VARCHAR
) -> TABLE
```

**Returns:** Query results as a table

### Utility Functions (for testing)

#### hello_world
Simple test function to verify extension is loaded.

**Syntax:**
```sql
hello_world() -> VARCHAR
```

**Returns:** "Hello, DuckDB Extension!"

#### greet
Test function with parameter handling.

**Syntax:**
```sql
greet(name VARCHAR) -> VARCHAR
```

**Returns:** Greeting message

## Examples

### Example 1: Basic Analytics Workflow

```sql
-- 1. Create connection
SELECT create_snowflake_connection(
    'analytics_conn',
    'mycompany.us-east-1',
    'analyst',
    'secure_password',
    'ANALYTICS_WH',
    'SALES_DB'
);

-- 2. Query customer data
CREATE TEMPORARY TABLE active_customers AS
SELECT * 
FROM snowflake_scan('analytics_conn', 'PUBLIC', 'CUSTOMERS')
WHERE status = 'ACTIVE';

-- 3. Analyze order patterns
SELECT 
    c.region,
    COUNT(DISTINCT c.customer_id) as customer_count,
    COUNT(*) as order_count,
    AVG(o.amount) as avg_order_value
FROM active_customers c
JOIN snowflake_scan('analytics_conn', 'PUBLIC', 'ORDERS') o
    ON c.customer_id = o.customer_id
GROUP BY c.region
ORDER BY avg_order_value DESC;

-- 4. Clean up
SELECT close_snowflake_connection('analytics_conn');
```

### Example 2: Data Export Pipeline

```sql
-- 1. Connect to Snowflake
SELECT create_snowflake_connection('export_conn', 'account', 'user', 'pass');

-- 2. Extract and transform data
CREATE TABLE export_data AS
WITH enriched_orders AS (
    SELECT 
        o.*,
        c.customer_name,
        c.customer_email,
        p.product_name,
        p.category
    FROM snowflake_scan('export_conn', 
        'SELECT * FROM orders WHERE order_date >= CURRENT_DATE - 30') o
    JOIN snowflake_scan('export_conn', 'PUBLIC', 'CUSTOMERS') c
        ON o.customer_id = c.customer_id
    JOIN snowflake_scan('export_conn', 'PUBLIC', 'PRODUCTS') p
        ON o.product_id = p.product_id
)
SELECT * FROM enriched_orders;

-- 3. Export to Parquet
COPY export_data TO 'orders_export.parquet' (FORMAT PARQUET);

-- 4. Close connection
SELECT close_snowflake_connection('export_conn');
```

### Example 3: Mock Data Testing

The extension includes mock data for testing without a real Snowflake connection:

```sql
-- Load extension
LOAD 'snowflake.duckdb_extension';

-- Create mock connection
SELECT create_snowflake_connection('test', 'test_account', 'test_user', 'test_pass');

-- Query mock customers table
SELECT * FROM snowflake_scan('test', 'PUBLIC', 'customers');
-- Returns 5 sample customer records

-- Query mock orders table  
SELECT * FROM snowflake_scan('test', 'PUBLIC', 'orders');
-- Returns 5 sample order records

-- Test joins and aggregations
SELECT 
    c.name,
    COUNT(o.order_id) as order_count,
    SUM(o.amount) as total_spent
FROM snowflake_scan('test', 'PUBLIC', 'customers') c
LEFT JOIN snowflake_scan('test', 'PUBLIC', 'orders') o
    ON c.customer_id = o.customer_id
GROUP BY c.name;
```

## Troubleshooting

### Common Issues

#### Extension Not Loading
```
Error: Extension "snowflake.duckdb_extension" not found
```
**Solution:** Ensure you're running DuckDB with the `-unsigned` flag or install the extension first.

#### Connection Failed
```
Error: Failed to connect to Snowflake: <error details>
```
**Solutions:**
- Verify account identifier format (e.g., 'myaccount.us-east-1')
- Check username and password
- Ensure network connectivity to Snowflake
- Verify firewall rules allow HTTPS traffic

#### Invalid Query
```
Error: Catalog Error: Table with name <table> does not exist
```
**Solutions:**
- Verify table exists in Snowflake
- Check schema and database context
- Ensure proper permissions

### Performance Tips

1. **Push Filters to Snowflake**: Use SQL in snowflake_scan to filter data at source
   ```sql
   -- Good: Filter at Snowflake
   SELECT * FROM snowflake_scan('conn', 'SELECT * FROM large_table WHERE date > ''2024-01-01''');
   
   -- Less efficient: Filter in DuckDB
   SELECT * FROM snowflake_scan('conn', 'PUBLIC', 'large_table') WHERE date > '2024-01-01';
   ```

2. **Limit Data Transfer**: Use aggregations in Snowflake when possible
   ```sql
   -- Aggregate at source
   SELECT * FROM snowflake_scan('conn', 
       'SELECT region, COUNT(*) as cnt, SUM(amount) as total 
        FROM sales GROUP BY region');
   ```

3. **Connection Pooling**: Reuse connections for multiple queries
   ```sql
   -- Create once, use many times
   SELECT create_snowflake_connection('pool_conn', ...);
   -- Run multiple queries...
   -- Close when done
   SELECT close_snowflake_connection('pool_conn');
   ```

### Debug Mode

For troubleshooting, you can check connection status:

```sql
-- List all connections and their properties
SELECT * FROM list_snowflake_connections();

-- Test basic connectivity
SELECT create_snowflake_connection('debug_test', 'account', 'user', 'pass');
SELECT close_snowflake_connection('debug_test');
```

## Security Considerations

1. **Credentials**: Never hardcode passwords in scripts. Use environment variables or secure credential stores.

2. **Connection Management**: Always close connections when finished to prevent resource leaks.

3. **Query Validation**: Sanitize any user-provided input used in dynamic SQL queries.

4. **Network Security**: Ensure HTTPS connections to Snowflake are not intercepted.

## Limitations

- Currently supports password authentication only (no SSO/OAuth)
- Connection pooling is basic (no automatic connection recycling)
- Some Snowflake data types may require explicit casting
- Large result sets should be filtered at source for best performance

## Support

For issues, feature requests, or contributions:
- GitHub Issues: [Link to repository issues]
- Documentation: This file and inline code documentation
- Tests: See `/test` directory for usage examples

## Version History

- v0.0.1: Initial release with basic connection management and query capabilities