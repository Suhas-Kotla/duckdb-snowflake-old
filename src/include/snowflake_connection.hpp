#pragma once

#include "duckdb.hpp"
#include <memory>
#include <string>
#include <mutex>
#include <queue>
#include <unordered_map>
#include <chrono>

namespace duckdb {

struct SnowflakeAuthParams {
    std::string account;
    std::string user;
    std::string password;
    std::string warehouse;
    std::string database;
    std::string schema;
    std::string role;
    
    // JWT/Key-pair authentication
    std::string private_key_pem;     // RSA private key in PEM format
    std::string private_key_pass;    // Password for encrypted private key (optional)
    bool use_jwt_auth = false;       // Use JWT instead of password auth
};

struct SnowflakeSession {
    std::string session_token;
    std::string master_token;
    std::string jwt_token;  // For JWT authentication
    std::chrono::system_clock::time_point expiry_time;
    bool is_valid() const;
};

class SnowflakeConnection {
public:
    SnowflakeConnection(const SnowflakeAuthParams &params);
    ~SnowflakeConnection();

    void Connect();
    void Disconnect();
    bool IsConnected() const;
    
    void SetWarehouse(const std::string &warehouse);
    void SetDatabase(const std::string &database);
    void SetSchema(const std::string &schema);
    void SetRole(const std::string &role);

    std::string GetAccount() const { return auth_params.account; }
    std::string GetUser() const { return auth_params.user; }
    std::string GetWarehouse() const { return auth_params.warehouse; }
    std::string GetDatabase() const { return auth_params.database; }
    std::string GetSchema() const { return auth_params.schema; }

    std::shared_ptr<SnowflakeSession> GetSession();
    void RefreshSession();
    
    // Execute a query and return results as JSON string
    std::string ExecuteQuery(const std::string &query);

private:
    SnowflakeAuthParams auth_params;
    std::shared_ptr<SnowflakeSession> current_session;
    mutable std::mutex connection_mutex;
    bool connected;

    void AuthenticatePassword();
    void AuthenticateJWT();
    std::string MakeHttpRequest(const std::string &endpoint, const std::string &body, 
                               const std::string &method = "POST");
};

class SnowflakeConnectionPool {
public:
    static SnowflakeConnectionPool& GetInstance();

    std::shared_ptr<SnowflakeConnection> GetConnection(const std::string &connection_id);
    std::shared_ptr<SnowflakeConnection> CreateConnection(const std::string &connection_id, 
                                                          const SnowflakeAuthParams &params);
    void ReturnConnection(const std::string &connection_id, 
                         std::shared_ptr<SnowflakeConnection> connection);
    void RemoveConnection(const std::string &connection_id);
    std::vector<std::string> ListConnectionNames() const;
    SnowflakeAuthParams GetConnectionParams(const std::string &connection_id) const;

private:
    SnowflakeConnectionPool() = default;
    ~SnowflakeConnectionPool() = default;
    
    SnowflakeConnectionPool(const SnowflakeConnectionPool&) = delete;
    SnowflakeConnectionPool& operator=(const SnowflakeConnectionPool&) = delete;

    struct ConnectionPoolEntry {
        std::queue<std::shared_ptr<SnowflakeConnection>> available_connections;
        std::unordered_map<std::shared_ptr<SnowflakeConnection>, bool> all_connections;
        SnowflakeAuthParams params;
        size_t max_connections = 10;
    };

    std::unordered_map<std::string, ConnectionPoolEntry> connection_pools;
    mutable std::mutex pool_mutex;
};

class SnowflakeConnectionManager {
public:
    static void RegisterConnection(ClientContext &context, const std::string &name, 
                                 const SnowflakeAuthParams &params);
    static std::shared_ptr<SnowflakeConnection> GetConnection(ClientContext &context, 
                                                             const std::string &name);
    static void CloseConnection(ClientContext &context, const std::string &name);
    static std::vector<std::string> ListConnections(ClientContext &context);
};

} // namespace duckdb