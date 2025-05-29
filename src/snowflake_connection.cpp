#include "include/snowflake_connection.hpp"
#include "include/snowflake_jwt.hpp"
#include "duckdb/common/exception.hpp"
#include <curl/curl.h>
#include <sstream>
#include <iostream>
#include <iomanip>
#include <ctime>
#include <random>

namespace duckdb {

// Helper function for CURL callbacks
static size_t WriteCallback(void *contents, size_t size, size_t nmemb, std::string *userp) {
    userp->append((char*)contents, size * nmemb);
    return size * nmemb;
}

bool SnowflakeSession::is_valid() const {
    return (!session_token.empty() || !jwt_token.empty()) && 
           std::chrono::system_clock::now() < expiry_time;
}

SnowflakeConnection::SnowflakeConnection(const SnowflakeAuthParams &params) 
    : auth_params(params), connected(false) {
}

SnowflakeConnection::~SnowflakeConnection() {
    if (connected) {
        Disconnect();
    }
}

void SnowflakeConnection::Connect() {
    std::lock_guard<std::mutex> lock(connection_mutex);
    if (connected && current_session && current_session->is_valid()) {
        return;
    }

    try {
        if (auth_params.use_jwt_auth) {
            AuthenticateJWT();
        } else {
            AuthenticatePassword();
        }
        connected = true;
    } catch (const std::exception &e) {
        throw IOException("Failed to connect to Snowflake: %s", e.what());
    }
}

void SnowflakeConnection::Disconnect() {
    std::lock_guard<std::mutex> lock(connection_mutex);
    connected = false;
    current_session.reset();
}

bool SnowflakeConnection::IsConnected() const {
    std::lock_guard<std::mutex> lock(connection_mutex);
    return connected && current_session && current_session->is_valid();
}

void SnowflakeConnection::SetWarehouse(const std::string &warehouse) {
    auth_params.warehouse = warehouse;
    if (connected) {
        ExecuteQuery("USE WAREHOUSE " + warehouse);
    }
}

void SnowflakeConnection::SetDatabase(const std::string &database) {
    auth_params.database = database;
    if (connected) {
        ExecuteQuery("USE DATABASE " + database);
    }
}

void SnowflakeConnection::SetSchema(const std::string &schema) {
    auth_params.schema = schema;
    if (connected) {
        ExecuteQuery("USE SCHEMA " + schema);
    }
}

void SnowflakeConnection::SetRole(const std::string &role) {
    auth_params.role = role;
    if (connected) {
        ExecuteQuery("USE ROLE " + role);
    }
}

std::shared_ptr<SnowflakeSession> SnowflakeConnection::GetSession() {
    std::lock_guard<std::mutex> lock(connection_mutex);
    if (!current_session || !current_session->is_valid()) {
        RefreshSession();
    }
    return current_session;
}

void SnowflakeConnection::RefreshSession() {
    if (auth_params.use_jwt_auth) {
        AuthenticateJWT();
    } else {
        AuthenticatePassword();
    }
}

std::string GenerateRequestId() {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(100000, 999999);
    
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    
    std::stringstream ss;
    ss << std::put_time(std::localtime(&time_t), "%Y%m%d%H%M%S");
    ss << "-" << dis(gen);
    
    return ss.str();
}

void SnowflakeConnection::AuthenticatePassword() {
    std::cout << "DEBUG: Attempting to authenticate with account: " << auth_params.account << std::endl;
    
    // Build authentication request JSON
    std::stringstream auth_json;
    auth_json << "{"
              << "\"data\": {"
              << "\"CLIENT_APP_ID\": \"DuckDB\","
              << "\"CLIENT_APP_VERSION\": \"1.0.0\","
              << "\"ACCOUNT_NAME\": \"" << auth_params.account << "\","
              << "\"LOGIN_NAME\": \"" << auth_params.user << "\","
              << "\"PASSWORD\": \"" << auth_params.password << "\","
              << "\"SESSION_PARAMETERS\": {";
    
    if (!auth_params.warehouse.empty()) {
        auth_json << "\"WAREHOUSE\": \"" << auth_params.warehouse << "\"";
    }
    if (!auth_params.database.empty()) {
        auth_json << ",\"DATABASE\": \"" << auth_params.database << "\"";
    }
    if (!auth_params.schema.empty()) {
        auth_json << ",\"SCHEMA\": \"" << auth_params.schema << "\"";
    }
    if (!auth_params.role.empty()) {
        auth_json << ",\"ROLE\": \"" << auth_params.role << "\"";
    }
    
    auth_json << "}}}";

    std::string response = MakeHttpRequest("/session/v1/login-request", auth_json.str());
    
    // Debug: Print full response
    std::cout << "DEBUG: Response content: " << response << std::endl;
    
    // Parse response to extract session token
    // First try to find token at the root level
    size_t token_pos = response.find("\"token\"");
    if (token_pos != std::string::npos) {
        // Find the start of the token value after the colon
        size_t colon_pos = response.find(":", token_pos);
        if (colon_pos != std::string::npos) {
            // Skip whitespace and find the opening quote
            size_t value_start = response.find("\"", colon_pos);
            if (value_start != std::string::npos) {
                value_start++; // Skip the opening quote
                size_t value_end = response.find("\"", value_start);
                if (value_end != std::string::npos) {
                    current_session = std::make_shared<SnowflakeSession>();
                    current_session->session_token = response.substr(value_start, value_end - value_start);
                    std::cout << "DEBUG: Successfully extracted token from root level (length: " << current_session->session_token.length() << ")" << std::endl;
                    std::cout << "DEBUG: Token prefix: " << current_session->session_token.substr(0, 50) << "..." << std::endl;
                    // Set expiry time (default 4 hours)
                    current_session->expiry_time = std::chrono::system_clock::now() + std::chrono::hours(4);
                    return;
                }
            }
        }
    }
    
    // If not found at root, try within data object
    size_t data_pos = response.find("\"data\"");
    if (data_pos != std::string::npos) {
        // Look for masterToken within data object
        token_pos = response.find("\"masterToken\"", data_pos);
        if (token_pos != std::string::npos) {
            size_t colon_pos = response.find(":", token_pos);
            if (colon_pos != std::string::npos) {
                size_t value_start = response.find("\"", colon_pos);
                if (value_start != std::string::npos) {
                    value_start++; // Skip the opening quote
                    size_t value_end = response.find("\"", value_start);
                    if (value_end != std::string::npos) {
                        current_session = std::make_shared<SnowflakeSession>();
                        current_session->session_token = response.substr(value_start, value_end - value_start);
                        std::cout << "DEBUG: Successfully extracted masterToken from data object (length: " << current_session->session_token.length() << ")" << std::endl;
                        std::cout << "DEBUG: MasterToken prefix: " << current_session->session_token.substr(0, 50) << "..." << std::endl;
                        // Set expiry time (default 4 hours)
                        current_session->expiry_time = std::chrono::system_clock::now() + std::chrono::hours(4);
                        return;
                    }
                }
            }
        }
    }
    
    std::cout << "DEBUG: Failed to find and extract token from response" << std::endl;
    throw IOException("Failed to parse authentication response - no token found");
}

void SnowflakeConnection::AuthenticateJWT() {
    std::cout << "DEBUG: Attempting JWT authentication with account: " << auth_params.account << std::endl;
    
    if (auth_params.private_key_pem.empty()) {
        throw InvalidInputException("Private key is required for JWT authentication");
    }
    
    // Generate JWT token
    std::string jwt_token = SnowflakeJWT::GenerateToken(
        auth_params.account,
        auth_params.user,
        auth_params.private_key_pem,
        auth_params.private_key_pass,
        60  // 60 seconds validity
    );
    
    std::cout << "DEBUG: Generated JWT token (first 50 chars): " << jwt_token.substr(0, 50) << "..." << std::endl;
    
    // For JWT auth, we don't need to make a login request
    // The JWT token itself is used for authentication
    current_session = std::make_shared<SnowflakeSession>();
    current_session->jwt_token = jwt_token;
    
    // JWT tokens have their own expiry encoded in them
    // We'll set a slightly shorter expiry to ensure we refresh before it expires
    current_session->expiry_time = std::chrono::system_clock::now() + std::chrono::seconds(50);
    
    std::cout << "DEBUG: JWT authentication prepared successfully" << std::endl;
}

std::string SnowflakeConnection::MakeHttpRequest(const std::string &endpoint, 
                                                const std::string &body, 
                                                const std::string &method) {
    CURL *curl = curl_easy_init();
    if (!curl) {
        throw IOException("Failed to initialize CURL");
    }

    // Handle different account formats
    std::string account_url = auth_params.account;
    if (account_url.find(".snowflakecomputing.com") == std::string::npos) {
        // If the account doesn't already include the full domain
        if (account_url.find(".") != std::string::npos) {
            // Already has a dot, probably includes region (e.g., YZ55889.us-east-1)
            account_url += ".snowflakecomputing.com";
        } else {
            // Just the account locator without region - this won't work for SQL API v2
            // User should provide full account identifier with region
            throw InvalidInputException(
                "Account identifier '%s' appears to be missing region information. "
                "Please provide the full account identifier (e.g., 'YZ55889.us-east-1' or 'orgname-accountname')",
                account_url.c_str()
            );
        }
    }
    
    std::string url = "https://" + account_url + endpoint;
    std::cout << "DEBUG: Making HTTP Request to: " << url << std::endl;
    std::string response_string;

    struct curl_slist *headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Accept: application/json");
    headers = curl_slist_append(headers, "User-Agent: DuckDB-Snowflake/1.0.0");
    
    if (current_session && current_session->is_valid()) {
        if (!current_session->jwt_token.empty()) {
            // Use JWT token for SQL API v2
            std::string auth_header = "Authorization: Bearer " + current_session->jwt_token;
            headers = curl_slist_append(headers, auth_header.c_str());
            headers = curl_slist_append(headers, "X-Snowflake-Authorization-Token-Type: KEYPAIR_JWT");
            std::cout << "DEBUG: Using JWT Authorization: Bearer " << current_session->jwt_token.substr(0, 30) << "..." << std::endl;
        } else {
            // Use Snowflake session token format
            std::string auth_header = "Authorization: Snowflake Token=\"" + current_session->session_token + "\"";
            headers = curl_slist_append(headers, auth_header.c_str());
            std::cout << "DEBUG: Using Authorization header: Snowflake Token=\"" << current_session->session_token.substr(0, 30) << "...\"" << std::endl;
            
            // Add token type header
            headers = curl_slist_append(headers, "X-Snowflake-Authorization-Token-Type: MASTER_TOKEN");
        }
    }
    
    std::string request_id = "X-Snowflake-Request-ID: " + GenerateRequestId();
    headers = curl_slist_append(headers, request_id.c_str());

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    
    if (method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    }
    
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response_string);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);

    CURLcode res = curl_easy_perform(curl);
    
    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        throw IOException("HTTP request failed: %s", curl_easy_strerror(res));
    }
    
    if (http_code != 200) {
        std::cout << "DEBUG: HTTP Response Code: " << http_code << std::endl;
        std::cout << "DEBUG: Response Body: " << response_string << std::endl;
        throw IOException("HTTP request failed with status code: %ld", http_code);
    }

    std::cout << "DEBUG: HTTP Success. Response: " << response_string.substr(0, 200) << "..." << std::endl;
    return response_string;
}

std::string SnowflakeConnection::ExecuteQuery(const std::string &query) {
    if (!connected || !current_session || !current_session->is_valid()) {
        throw IOException("Not connected to Snowflake");
    }

    // Build query request JSON for internal queries API
    std::stringstream query_json;
    query_json << "{"
               << "\"sqlText\": \"" << query << "\","
               << "\"sequenceId\": 0,"
               << "\"bindings\": null";
    
    // Add session parameters
    query_json << ",\"parameters\": {";
    bool first_param = true;
    
    if (!auth_params.database.empty()) {
        query_json << "\"database\": \"" << auth_params.database << "\"";
        first_param = false;
    }
    if (!auth_params.schema.empty()) {
        if (!first_param) query_json << ",";
        query_json << "\"schema\": \"" << auth_params.schema << "\"";
        first_param = false;
    }
    if (!auth_params.warehouse.empty()) {
        if (!first_param) query_json << ",";
        query_json << "\"warehouse\": \"" << auth_params.warehouse << "\"";
        first_param = false;
    }
    if (!auth_params.role.empty()) {
        if (!first_param) query_json << ",";
        query_json << "\"role\": \"" << auth_params.role << "\"";
    }
    
    query_json << "}"
               << "}";

    std::cout << "DEBUG: Query JSON: " << query_json.str() << std::endl;

    // Use SQL API v2 for JWT auth, internal API for session tokens
    if (current_session && !current_session->jwt_token.empty()) {
        // JWT auth uses SQL API v2 with different format
        std::stringstream v2_json;
        v2_json << "{"
                << "\"statement\": \"" << query << "\","
                << "\"timeout\": 60";
        
        if (!auth_params.database.empty()) {
            v2_json << ",\"database\": \"" << auth_params.database << "\"";
        }
        if (!auth_params.schema.empty()) {
            v2_json << ",\"schema\": \"" << auth_params.schema << "\"";
        }
        if (!auth_params.warehouse.empty()) {
            v2_json << ",\"warehouse\": \"" << auth_params.warehouse << "\"";
        }
        if (!auth_params.role.empty()) {
            v2_json << ",\"role\": \"" << auth_params.role << "\"";
        }
        
        v2_json << ",\"bindings\": {}"
                << "}";
        
        std::cout << "DEBUG: SQL API v2 JSON: " << v2_json.str() << std::endl;
        return MakeHttpRequest("/api/v2/statements", v2_json.str());
    } else {
        // Use the internal queries API endpoint that works with session tokens
        return MakeHttpRequest("/queries/v1/query-request", query_json.str());
    }
}

// Connection Pool Implementation
SnowflakeConnectionPool& SnowflakeConnectionPool::GetInstance() {
    static SnowflakeConnectionPool instance;
    return instance;
}

std::shared_ptr<SnowflakeConnection> SnowflakeConnectionPool::GetConnection(const std::string &connection_id) {
    std::lock_guard<std::mutex> lock(pool_mutex);
    
    auto it = connection_pools.find(connection_id);
    if (it == connection_pools.end()) {
        throw InvalidInputException("Connection '%s' not found", connection_id.c_str());
    }

    auto &pool_entry = it->second;
    
    // Try to get an available connection
    if (!pool_entry.available_connections.empty()) {
        auto conn = pool_entry.available_connections.front();
        pool_entry.available_connections.pop();
        
        // Ensure connection is still valid
        if (!conn->IsConnected()) {
            conn->Connect();
        }
        
        return conn;
    }

    // Create new connection if under limit
    if (pool_entry.all_connections.size() < pool_entry.max_connections) {
        auto new_conn = std::make_shared<SnowflakeConnection>(pool_entry.params);
        new_conn->Connect();
        pool_entry.all_connections[new_conn] = true;
        return new_conn;
    }

    throw IOException("Connection pool exhausted for '%s'", connection_id.c_str());
}

std::shared_ptr<SnowflakeConnection> SnowflakeConnectionPool::CreateConnection(
    const std::string &connection_id, const SnowflakeAuthParams &params) {
    
    std::lock_guard<std::mutex> lock(pool_mutex);
    
    auto &pool_entry = connection_pools[connection_id];
    pool_entry.params = params;
    
    auto conn = std::make_shared<SnowflakeConnection>(params);
    conn->Connect();
    
    pool_entry.all_connections[conn] = true;
    
    return conn;
}

void SnowflakeConnectionPool::ReturnConnection(const std::string &connection_id, 
                                              std::shared_ptr<SnowflakeConnection> connection) {
    std::lock_guard<std::mutex> lock(pool_mutex);
    
    auto it = connection_pools.find(connection_id);
    if (it != connection_pools.end()) {
        auto &pool_entry = it->second;
        if (pool_entry.all_connections.find(connection) != pool_entry.all_connections.end()) {
            pool_entry.available_connections.push(connection);
        }
    }
}

void SnowflakeConnectionPool::RemoveConnection(const std::string &connection_id) {
    std::lock_guard<std::mutex> lock(pool_mutex);
    
    auto it = connection_pools.find(connection_id);
    if (it != connection_pools.end()) {
        // Disconnect all connections
        for (auto &conn_pair : it->second.all_connections) {
            conn_pair.first->Disconnect();
        }
        connection_pools.erase(it);
    }
}

std::vector<std::string> SnowflakeConnectionPool::ListConnectionNames() const {
    std::lock_guard<std::mutex> lock(pool_mutex);
    std::vector<std::string> names;
    
    for (const auto &pair : connection_pools) {
        names.push_back(pair.first);
    }
    
    return names;
}

SnowflakeAuthParams SnowflakeConnectionPool::GetConnectionParams(const std::string &connection_id) const {
    std::lock_guard<std::mutex> lock(pool_mutex);
    
    auto it = connection_pools.find(connection_id);
    if (it != connection_pools.end()) {
        return it->second.params;
    }
    
    throw InvalidInputException("Connection '%s' not found", connection_id.c_str());
}

// Connection Manager Implementation
void SnowflakeConnectionManager::RegisterConnection(ClientContext &context, 
                                                   const std::string &name, 
                                                   const SnowflakeAuthParams &params) {
    auto &pool = SnowflakeConnectionPool::GetInstance();
    pool.CreateConnection(name, params);
}

std::shared_ptr<SnowflakeConnection> SnowflakeConnectionManager::GetConnection(ClientContext &context, 
                                                                             const std::string &name) {
    auto &pool = SnowflakeConnectionPool::GetInstance();
    return pool.GetConnection(name);
}

void SnowflakeConnectionManager::CloseConnection(ClientContext &context, const std::string &name) {
    auto &pool = SnowflakeConnectionPool::GetInstance();
    pool.RemoveConnection(name);
}

std::vector<std::string> SnowflakeConnectionManager::ListConnections(ClientContext &context) {
    auto &pool = SnowflakeConnectionPool::GetInstance();
    return pool.ListConnectionNames();
}

} // namespace duckdb