# DuckDB Snowflake Extension - Quick Start Guide

## 1. Build and Load

```bash
# Build the extension
./build.sh

# Start DuckDB with unsigned extensions enabled
duckdb -unsigned
```

```sql
-- Load the extension
LOAD '/home/praveen/code/duckdb-snowflake/build/release/extension/snowflake/snowflake.duckdb_extension';
```

## 2. Connect to Snowflake

-- Example with AWS account (replace with your actual account details)
SELECT create_snowflake_connection(
    'snow',          
    'urlchlg-yz55889',  -- account.region format
    'praveen',   
    'MahimaDevatha120('
);

-- Or with full URL format
SELECT create_snowflake_connection(
    'snow',      
    'YZ55889.us-east-1.snowflakecomputing.com',
    'praveen',   
    'your_password'
);

```sql
-- Create a connection with minimal parameters
SELECT create_snowflake_connection(
    'myconn',                  -- connection name
    'account.region',          -- Snowflake account
    'username',                -- username
    'password'                 -- password
);

-- Or with all parameters
SELECT create_snowflake_connection(
    'myconn',                  -- connection name
    'account.region',          -- Snowflake account  
    'username',                -- username
    'password',                -- password
    'COMPUTE_WH',             -- warehouse
    'MYDB',                   -- database
    'PUBLIC',                 -- schema
    'ACCOUNTADMIN'            -- role
);
```

## 3. Query Snowflake Data

```sql
-- Query a table
SELECT * FROM snowflake_scan('snow', 'SNOWFLAKE_LEARNING_DB',  'PRAVEEN_LOAD_SAMPLE_DATA_FROM_S3', 'MENU');

SELECT * FROM snowflake_scan('myconn', 'schema', 'table_name');

-- Run custom SQL
SELECT * FROM snowflake_scan('myconn', 'SELECT * FROM customers WHERE state = ''CA''');
```

## 4. Common Operations

### List Connections
```sql
SELECT * FROM list_snowflake_connections();
```

### Join with Local Data
```sql
-- Create local table
CREATE TABLE local_data (id INT, value VARCHAR);
INSERT INTO local_data VALUES (1, 'A'), (2, 'B');

-- Join with Snowflake
SELECT s.*, l.value
FROM snowflake_scan('myconn', 'PUBLIC', 'remote_table') s
JOIN local_data l ON s.id = l.id;
```

### Export Snowflake Data
```sql
-- Export to Parquet
COPY (SELECT * FROM snowflake_scan('myconn', 'PUBLIC', 'customers')) 
TO 'customers.parquet' (FORMAT PARQUET);

-- Export to CSV
COPY (SELECT * FROM snowflake_scan('myconn', 'PUBLIC', 'orders'))
TO 'orders.csv' (HEADER, DELIMITER ',');
```

### Close Connection
```sql
SELECT close_snowflake_connection('myconn');
```

## 5. Testing with Mock Data

The extension includes mock data for testing:

```sql
-- Create test connection (no real Snowflake needed)
SELECT create_snowflake_connection('test', 'test', 'test', 'test');

-- Query mock tables
SELECT * FROM snowflake_scan('test', 'PUBLIC', 'customers');  -- 5 sample customers
SELECT * FROM snowflake_scan('test', 'PUBLIC', 'orders');     -- 5 sample orders
```

## Common Patterns

### Pattern 1: ETL Pipeline
```sql
-- Extract from Snowflake, transform, and load locally
CREATE TABLE processed_data AS
SELECT 
    customer_id,
    UPPER(name) as name,
    COUNT(*) as order_count,
    SUM(amount) as total_amount
FROM snowflake_scan('myconn', 
    'SELECT c.*, o.amount 
     FROM customers c 
     JOIN orders o ON c.id = o.customer_id')
GROUP BY customer_id, name;
```

### Pattern 2: Analytical Query
```sql
-- Combine multiple Snowflake tables
WITH customers AS (
    SELECT * FROM snowflake_scan('myconn', 'PUBLIC', 'customers')
),
orders AS (
    SELECT * FROM snowflake_scan('myconn', 'PUBLIC', 'orders') 
    WHERE order_date >= '2024-01-01'
)
SELECT 
    c.region,
    COUNT(DISTINCT c.customer_id) as customers,
    COUNT(o.order_id) as orders,
    SUM(o.amount) as revenue
FROM customers c
LEFT JOIN orders o ON c.customer_id = o.customer_id
GROUP BY c.region;
```

### Pattern 3: Data Validation
```sql
-- Compare local and remote data
SELECT 
    'local' as source, COUNT(*) as count 
FROM local_customers
UNION ALL
SELECT 
    'snowflake' as source, COUNT(*) as count 
FROM snowflake_scan('myconn', 'PUBLIC', 'customers');
```

## Tips

1. **Performance**: Filter data in Snowflake queries rather than after scanning
2. **Security**: Don't hardcode passwords; use environment variables
3. **Resources**: Close connections when done to free resources
4. **Testing**: Use mock data for development and testing

## Troubleshooting

| Issue | Solution |
|-------|----------|
| Extension not found | Run DuckDB with `-unsigned` flag |
| Connection failed | Check account format: `account.region` |
| Table not found | Verify schema/database context |
| Slow queries | Push filters and aggregations to Snowflake |

## Next Steps

- Read the full [USAGE.md](USAGE.md) for detailed documentation
- Check [examples/](test/examples/) for more code samples
- See [test/sql/](test/sql/) for test cases and patterns