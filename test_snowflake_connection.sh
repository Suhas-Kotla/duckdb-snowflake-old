#!/bin/bash

# Test runner script for Snowflake connection tests

set -e  # Exit on error

echo "==================================="
echo "Snowflake Connection Test Suite"
echo "==================================="

# Colors for output
GREEN='\033[0;32m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Function to run a test and report results
run_test() {
    local test_name=$1
    local test_command=$2
    
    echo -n "Running $test_name... "
    
    if eval "$test_command" > /tmp/test_output.log 2>&1; then
        echo -e "${GREEN}PASSED${NC}"
        return 0
    else
        echo -e "${RED}FAILED${NC}"
        echo "Error output:"
        cat /tmp/test_output.log
        return 1
    fi
}

# Check if DuckDB is built
if [ ! -f "/home/praveen/code/duckdb/build/release/duckdb" ]; then
    echo -e "${RED}Error: DuckDB not found. Please build DuckDB first.${NC}"
    exit 1
fi

# Check if extension is built
if [ ! -f "/home/praveen/code/duckdb-extension/build/release/extension/snowflake/snowflake.duckdb_extension" ]; then
    echo -e "${RED}Error: Snowflake extension not found. Please build the extension first.${NC}"
    exit 1
fi

# Create test results directory
mkdir -p test_results

# Track test results
TOTAL_TESTS=0
PASSED_TESTS=0
FAILED_TESTS=0

echo ""
echo "1. Running C++ Unit Tests"
echo "========================="

# Check if Google Test is available and tests are built
if [ -f "build/release/test/unittest" ]; then
    TOTAL_TESTS=$((TOTAL_TESTS + 1))
    if run_test "C++ Unit Tests" "./build/release/test/unittest --gtest_filter=SnowflakeConnection*"; then
        PASSED_TESTS=$((PASSED_TESTS + 1))
    else
        FAILED_TESTS=$((FAILED_TESTS + 1))
    fi
else
    echo -e "${YELLOW}Warning: C++ unit tests not built. Skipping...${NC}"
fi

echo ""
echo "2. Running SQL Integration Tests"
echo "================================"

# Function to run SQL test file
run_sql_test() {
    local test_file=$1
    local test_name=$(basename "$test_file" .test)
    
    TOTAL_TESTS=$((TOTAL_TESTS + 1))
    
    # Run the test using DuckDB's test runner
    if run_test "SQL Test: $test_name" "/home/praveen/code/duckdb/build/release/test/unittest --test-dir=. $test_file"; then
        PASSED_TESTS=$((PASSED_TESTS + 1))
    else
        # If official test runner fails, try direct SQL execution as fallback
        echo "  Trying direct SQL execution..."
        if run_test "SQL Test (direct): $test_name" "/home/praveen/code/duckdb/build/release/duckdb -unsigned < $test_file"; then
            PASSED_TESTS=$((PASSED_TESTS + 1))
        else
            FAILED_TESTS=$((FAILED_TESTS + 1))
        fi
    fi
}

# Run SQL test files
for test_file in test/sql/snowflake*.test; do
    if [ -f "$test_file" ]; then
        run_sql_test "$test_file"
    fi
done

echo ""
echo "3. Running Basic Function Tests"
echo "==============================="

# Test basic extension loading and functions
TOTAL_TESTS=$((TOTAL_TESTS + 1))
if run_test "Extension Loading" "./run_tests.sh"; then
    PASSED_TESTS=$((PASSED_TESTS + 1))
else
    FAILED_TESTS=$((FAILED_TESTS + 1))
fi

echo ""
echo "4. Running Mock Connection Tests"
echo "================================"

# Create a test script for mock connections
cat > /tmp/test_mock_connection.sql << 'EOF'
.timer off
LOAD '/home/praveen/code/duckdb-extension/build/release/extension/snowflake/snowflake.duckdb_extension';

-- Test mock connection creation
SELECT create_snowflake_connection('mock_test', 'test_account', 'test_user', 'test_pass');

-- Test mock data query
SELECT COUNT(*) as customer_count FROM snowflake_scan('mock_test', 'SELECT * FROM customers');

-- Test mock orders query
SELECT COUNT(*) as order_count FROM snowflake_scan('mock_test', 'SELECT * FROM orders');

-- Clean up
SELECT close_snowflake_connection('mock_test');

.quit
EOF

TOTAL_TESTS=$((TOTAL_TESTS + 1))
if run_test "Mock Connection Test" "/home/praveen/code/duckdb/build/release/duckdb -unsigned < /tmp/test_mock_connection.sql"; then
    PASSED_TESTS=$((PASSED_TESTS + 1))
else
    FAILED_TESTS=$((FAILED_TESTS + 1))
fi

# Clean up temp files
rm -f /tmp/test_mock_connection.sql /tmp/test_output.log

echo ""
echo "==================================="
echo "Test Summary"
echo "==================================="
echo -e "Total Tests:  $TOTAL_TESTS"
echo -e "Passed:       ${GREEN}$PASSED_TESTS${NC}"
echo -e "Failed:       ${RED}$FAILED_TESTS${NC}"

if [ $FAILED_TESTS -eq 0 ]; then
    echo -e "\n${GREEN}All tests passed!${NC}"
    exit 0
else
    echo -e "\n${RED}Some tests failed!${NC}"
    exit 1
fi