#include <gtest/gtest.h>
#include "include/snowflake_connection.hpp"
#include "include/snowflake_mock.hpp"
#include <thread>
#include <chrono>

using namespace duckdb;
using namespace std::chrono_literals;

class SnowflakeConnectionTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Initialize test parameters
        test_params.account = "test_account";
        test_params.user = "test_user";
        test_params.password = "test_password";
        test_params.warehouse = "test_warehouse";
        test_params.database = "test_database";
        test_params.schema = "test_schema";
        test_params.role = "test_role";
    }

    void TearDown() override {
        // Clean up any connections from the pool
        auto& pool = SnowflakeConnectionPool::GetInstance();
        pool.RemoveConnection("test_connection");
    }

    SnowflakeAuthParams test_params;
};

// Test SnowflakeConnection constructor and basic properties
TEST_F(SnowflakeConnectionTest, ConstructorAndProperties) {
    SnowflakeConnection conn(test_params);
    
    // Test getter methods
    EXPECT_EQ(conn.GetAccount(), "test_account");
    EXPECT_EQ(conn.GetUser(), "test_user");
    EXPECT_EQ(conn.GetWarehouse(), "test_warehouse");
    EXPECT_EQ(conn.GetDatabase(), "test_database");
    EXPECT_EQ(conn.GetSchema(), "test_schema");
    
    // Connection should not be connected initially
    EXPECT_FALSE(conn.IsConnected());
}

// Test connection lifecycle
TEST_F(SnowflakeConnectionTest, ConnectionLifecycle) {
    SnowflakeConnection conn(test_params);
    
    // Initially not connected
    EXPECT_FALSE(conn.IsConnected());
    
    // Connect (this will fail with real Snowflake, but we're testing the flow)
    EXPECT_THROW(conn.Connect(), IOException);
    
    // Disconnect should work even if not connected
    EXPECT_NO_THROW(conn.Disconnect());
    EXPECT_FALSE(conn.IsConnected());
}

// Test setter methods
TEST_F(SnowflakeConnectionTest, SetterMethods) {
    SnowflakeConnection conn(test_params);
    
    // Test setting warehouse
    conn.SetWarehouse("new_warehouse");
    EXPECT_EQ(conn.GetWarehouse(), "new_warehouse");
    
    // Test setting database
    conn.SetDatabase("new_database");
    EXPECT_EQ(conn.GetDatabase(), "new_database");
    
    // Test setting schema
    conn.SetSchema("new_schema");
    EXPECT_EQ(conn.GetSchema(), "new_schema");
    
    // Test setting role
    conn.SetRole("new_role");
    // Note: GetRole() is not implemented in the interface
}

// Test SnowflakeSession validity
TEST_F(SnowflakeConnectionTest, SessionValidity) {
    SnowflakeSession session;
    
    // Empty session should be invalid
    EXPECT_FALSE(session.is_valid());
    
    // Session with token but expired should be invalid
    session.session_token = "test_token";
    session.expiry_time = std::chrono::system_clock::now() - 1h;
    EXPECT_FALSE(session.is_valid());
    
    // Session with token and future expiry should be valid
    session.expiry_time = std::chrono::system_clock::now() + 1h;
    EXPECT_TRUE(session.is_valid());
}

// Test connection pool basic functionality
TEST_F(SnowflakeConnectionTest, ConnectionPoolBasic) {
    auto& pool = SnowflakeConnectionPool::GetInstance();
    
    // Create a connection in the pool
    EXPECT_THROW(pool.CreateConnection("test_conn", test_params), IOException);
    
    // Try to get a non-existent connection
    EXPECT_THROW(pool.GetConnection("non_existent"), InvalidInputException);
    
    // Remove connection
    EXPECT_NO_THROW(pool.RemoveConnection("test_conn"));
}

// Test connection pool with multiple connections
TEST_F(SnowflakeConnectionTest, ConnectionPoolMultiple) {
    auto& pool = SnowflakeConnectionPool::GetInstance();
    
    // Create multiple connections with different IDs
    SnowflakeAuthParams params1 = test_params;
    params1.database = "db1";
    
    SnowflakeAuthParams params2 = test_params;
    params2.database = "db2";
    
    // These will fail to connect but we're testing the pool management
    EXPECT_THROW(pool.CreateConnection("conn1", params1), IOException);
    EXPECT_THROW(pool.CreateConnection("conn2", params2), IOException);
    
    // Clean up
    pool.RemoveConnection("conn1");
    pool.RemoveConnection("conn2");
}

// Test connection manager
TEST_F(SnowflakeConnectionTest, ConnectionManager) {
    // Create a mock client context
    DuckDB db;
    Connection duckdb_conn(db);
    auto& context = *duckdb_conn.context;
    
    // Register a connection
    EXPECT_THROW(
        SnowflakeConnectionManager::RegisterConnection(context, "test_conn", test_params),
        IOException
    );
    
    // Try to get the connection
    EXPECT_THROW(
        SnowflakeConnectionManager::GetConnection(context, "test_conn"),
        InvalidInputException
    );
    
    // Close the connection
    EXPECT_NO_THROW(
        SnowflakeConnectionManager::CloseConnection(context, "test_conn")
    );
}

// Test mock connection functionality
TEST_F(SnowflakeConnectionTest, MockConnection) {
    snowflake_mock::Connection mock_conn("test_account", "test_user", "test_password");
    
    // Test connection
    EXPECT_TRUE(mock_conn.connect());
    EXPECT_TRUE(mock_conn.is_connected());
    
    // Test query execution
    auto result = mock_conn.execute_query("SELECT * FROM customers");
    EXPECT_NE(result, nullptr);
    EXPECT_EQ(result->column_count(), 5);
    EXPECT_EQ(result->row_count(), 5);
    
    // Test listing tables
    auto tables = mock_conn.list_tables();
    EXPECT_EQ(tables.size(), 2);
    EXPECT_TRUE(std::find(tables.begin(), tables.end(), "customers") != tables.end());
    EXPECT_TRUE(std::find(tables.begin(), tables.end(), "orders") != tables.end());
    
    // Test describe table
    auto columns = mock_conn.describe_table("customers");
    EXPECT_EQ(columns.size(), 5);
    EXPECT_EQ(columns[0].name, "customer_id");
    EXPECT_EQ(columns[0].type, snowflake_mock::DataType::NUMBER);
    
    // Test disconnect
    mock_conn.disconnect();
    EXPECT_FALSE(mock_conn.is_connected());
}

// Test concurrent access to connection pool
TEST_F(SnowflakeConnectionTest, ConcurrentPoolAccess) {
    auto& pool = SnowflakeConnectionPool::GetInstance();
    
    // Create a shared connection ID
    const std::string conn_id = "concurrent_test";
    
    // Multiple threads trying to access the pool
    std::vector<std::thread> threads;
    std::atomic<int> error_count{0};
    
    for (int i = 0; i < 5; ++i) {
        threads.emplace_back([&pool, &conn_id, &error_count, this]() {
            try {
                if (i == 0) {
                    pool.CreateConnection(conn_id, test_params);
                } else {
                    pool.GetConnection(conn_id);
                }
            } catch (...) {
                error_count++;
            }
        });
    }
    
    // Wait for all threads
    for (auto& t : threads) {
        t.join();
    }
    
    // Clean up
    pool.RemoveConnection(conn_id);
}

// Test ExecuteQuery without connection
TEST_F(SnowflakeConnectionTest, ExecuteQueryWithoutConnection) {
    SnowflakeConnection conn(test_params);
    
    // Should throw when not connected
    EXPECT_THROW(conn.ExecuteQuery("SELECT 1"), IOException);
}

// Helper function to run all tests
int RunAllTests(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}