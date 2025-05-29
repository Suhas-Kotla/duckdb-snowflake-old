#!/bin/bash

echo "Testing DuckDB Snowflake Extension..."

# Test loading the extension and running functions
/home/praveen/code/duckdb/build/release/duckdb -unsigned <<EOF
.timer on
LOAD '/home/praveen/code/duckdb-extension/build/release/extension/snowflake/snowflake.duckdb_extension';

-- Test hello_world function
SELECT 'Testing hello_world():' as test;
SELECT hello_world();

-- Test greet function with various inputs
SELECT 'Testing greet(''Alice''):' as test;
SELECT greet('Alice');

SELECT 'Testing greet(''Bob''):' as test;
SELECT greet('Bob');

SELECT 'Testing greet(''''):' as test;
SELECT greet('');

SELECT 'Testing greet(NULL):' as test;
SELECT greet(NULL);

.quit
EOF

echo "Tests completed!"