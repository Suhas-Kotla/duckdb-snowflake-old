-- Example: Testing Snowflake Connection Functionality
-- This script demonstrates how to test the Snowflake connection features

-- Load the Snowflake extension
LOAD '/home/praveen/code/duckdb-extension/build/release/extension/snowflake/snowflake.duckdb_extension';

-- 1. Create a connection with minimal parameters
SELECT create_snowflake_connection(
    'my_connection',
    'myaccount.us-east-1',
    'myuser',
    'mypassword'
);

-- 2. Create a connection with all parameters
SELECT create_snowflake_connection(
    'full_connection',
    'myaccount.us-east-1',
    'myuser', 
    'mypassword',
    'COMPUTE_WH',      -- warehouse
    'MYDB',            -- database
    'PUBLIC',          -- schema
    'SYSADMIN'         -- role
);

-- 3. List all connections
SELECT * FROM list_snowflake_connections();

-- 4. Query data using snowflake_scan (using mock data for testing)
-- This would normally execute the query on Snowflake
SELECT * FROM snowflake_scan('my_connection', 'SELECT * FROM customers LIMIT 5');

-- 5. Join Snowflake data with local DuckDB data
CREATE TABLE local_sales AS 
SELECT 1 as customer_id, 250.00 as total_sales UNION ALL
SELECT 2, 175.50 UNION ALL
SELECT 3, 300.00;

-- Join remote Snowflake data with local data
SELECT 
    sf.customer_id,
    sf.name,
    sf.email,
    ls.total_sales
FROM snowflake_scan('my_connection', 'SELECT customer_id, name, email FROM customers') sf
JOIN local_sales ls ON sf.customer_id = ls.customer_id;

-- 6. Aggregate Snowflake data
SELECT 
    COUNT(*) as total_customers,
    SUM(CASE WHEN is_active THEN 1 ELSE 0 END) as active_customers
FROM snowflake_scan('my_connection', 'SELECT * FROM customers');

-- 7. Close connections
SELECT close_snowflake_connection('my_connection');
SELECT close_snowflake_connection('full_connection');

-- Verify connections are closed
SELECT COUNT(*) as remaining_connections FROM list_snowflake_connections();

-- Clean up
DROP TABLE local_sales;