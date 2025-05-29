#!/bin/bash

echo "==================================="
echo "Simple Snowflake Connection Tests"
echo "==================================="

# Test 1: Basic connection functions
echo -e "\n1. Testing connection creation and listing"
/home/praveen/code/duckdb/build/release/duckdb -unsigned <<EOF
LOAD '/home/praveen/code/duckdb-extension/build/release/extension/snowflake/snowflake.duckdb_extension';

-- Create test connection
SELECT create_snowflake_connection('test1', 'test', 'user1', 'pass1');

-- Create another connection
SELECT create_snowflake_connection('test2', 'test', 'user2', 'pass2', 'warehouse1', 'db1', 'schema1', 'role1');

-- List connections
SELECT * FROM list_snowflake_connections() ORDER BY connection_name;
EOF

echo -e "\n2. Testing snowflake_scan with mock data"
/home/praveen/code/duckdb/build/release/duckdb -unsigned <<EOF
LOAD '/home/praveen/code/duckdb-extension/build/release/extension/snowflake/snowflake.duckdb_extension';

-- Create connection
SELECT create_snowflake_connection('mock', 'test', 'test', 'test');

-- Query customers table
SELECT * FROM snowflake_scan('mock', 'PUBLIC', 'customers') LIMIT 3;

-- Query orders table  
SELECT * FROM snowflake_scan('mock', 'PUBLIC', 'orders') LIMIT 3;

-- Use query variant with simple select
SELECT * FROM snowflake_scan('mock', 'SELECT * FROM customers') LIMIT 3;
EOF

echo -e "\n3. Testing connection cleanup"
/home/praveen/code/duckdb/build/release/duckdb -unsigned <<EOF
LOAD '/home/praveen/code/duckdb-extension/build/release/extension/snowflake/snowflake.duckdb_extension';

-- Create and close connections
SELECT create_snowflake_connection('temp1', 'test', 'test', 'test');
SELECT create_snowflake_connection('temp2', 'test', 'test', 'test');

-- List before closing
SELECT COUNT(*) as connections_before FROM list_snowflake_connections();

-- Close connections
SELECT close_snowflake_connection('temp1');
SELECT close_snowflake_connection('temp2');

-- List after closing
SELECT COUNT(*) as connections_after FROM list_snowflake_connections();
EOF

echo -e "\n==================================="
echo "Tests completed!"