#include "duckdb.hpp"
#include "duckdb/function/table_function.hpp"
#include "duckdb/function/scalar_function.hpp"
#include "duckdb/common/vector_operations/unary_executor.hpp"
#include "duckdb/common/vector_operations/vector_operations.hpp"
#include "duckdb/parser/parsed_data/create_table_function_info.hpp"
#include "duckdb/main/extension_util.hpp"
#include "duckdb/planner/operator/logical_get.hpp"
#include "duckdb/common/types/string_type.hpp"
#include "snowflake_connection.hpp"
#include "snowflake_mock.hpp"
#include "snowflake/snowflake_table_reader.hpp"
#include <fstream>
#include <sstream>

namespace duckdb {

//===--------------------------------------------------------------------===//
// Mock Data for Testing
//===--------------------------------------------------------------------===//

struct MockColumn {
    string name;
    LogicalType type;
};

struct MockTable {
    vector<MockColumn> columns;
    idx_t row_count;
};

class SnowflakeMockData {
public:
    static MockTable GetMockTable(const string &schema_name, const string &table_name) {
        MockTable table;
        
        if (table_name == "customers") {
            table.columns = {
                {"customer_id", LogicalType::INTEGER},
                {"name", LogicalType::VARCHAR},
                {"email", LogicalType::VARCHAR},
                {"is_active", LogicalType::BOOLEAN}
            };
            table.row_count = 100;
        } else if (table_name == "orders") {
            table.columns = {
                {"order_id", LogicalType::BIGINT},
                {"customer_id", LogicalType::INTEGER},
                {"amount", LogicalType::DOUBLE},
                {"status", LogicalType::VARCHAR}
            };
            table.row_count = 500;
        } else {
            // Default table
            table.columns = {
                {"id", LogicalType::INTEGER},
                {"value", LogicalType::VARCHAR}
            };
            table.row_count = 10;
        }
        
        return table;
    }
    
    static idx_t GetMockRowCount(const string &table_name) {
        if (table_name == "customers") return 100;
        if (table_name == "orders") return 500;
        return 10;
    }
};

//===--------------------------------------------------------------------===//
// Snowflake Scan Table Function
//===--------------------------------------------------------------------===//

struct SnowflakeScanBindData : public TableFunctionData {
    // Connection parameters
    string connection_name;
    string query;
    bool is_table_scan;
    
    // Column information
    vector<string> column_names;
    vector<LogicalType> column_types;
    
    // Mock data flag
    bool use_mock_data;
    
    // Cached table data for real connections
    vector<unique_ptr<DataChunk>> cached_chunks;
    
    SnowflakeScanBindData(string connection, string query_or_table, bool is_table) 
        : connection_name(std::move(connection)), 
          query(std::move(query_or_table)),
          is_table_scan(is_table),
          use_mock_data(false) {
    }
};

struct SnowflakeScanGlobalState : public GlobalTableFunctionState {
    mutex lock;
    idx_t rows_returned = 0;
    idx_t current_chunk_idx = 0;
    bool finished = false;
    
    idx_t MaxThreads() const override {
        return 1; // Single threaded for now
    }
};

struct SnowflakeScanLocalState : public LocalTableFunctionState {
    idx_t current_row = 0;
};

static unique_ptr<FunctionData> SnowflakeScanBind(ClientContext &context, TableFunctionBindInput &input,
                                                  vector<LogicalType> &return_types, vector<string> &names) {
    auto &inputs = input.inputs;
    
    // Validate input parameters
    if (inputs.size() < 2) {
        throw BinderException("snowflake_scan requires at least 2 parameters: connection_name, query OR connection_name, database, schema, table");
    }
    
    // Extract parameters
    auto connection_name = inputs[0].GetValue<string>();
    auto second_param = inputs[1].GetValue<string>();
    
    // Check if it's a table scan (4 parameters) or query (2 parameters)
    bool is_table_scan = inputs.size() >= 4;
    string query;
    string database_name, schema_name, table_name;
    
    if (is_table_scan) {
        // 4 parameters: connection, database, schema, table
        database_name = second_param;
        schema_name = inputs[2].GetValue<string>();
        table_name = inputs[3].GetValue<string>();
        query = "SELECT * FROM " + database_name + "." + schema_name + "." + table_name;
    } else {
        // 2 parameters: connection, query
        query = second_param;
    }
    
    // Create bind data
    auto bind_data = make_uniq<SnowflakeScanBindData>(connection_name, query, is_table_scan);
    
    // Check if this is a mock connection (for testing)
    if (connection_name == "test" || connection_name == "mock" || connection_name.find("test") != string::npos) {
        bind_data->use_mock_data = true;
        
        // For mock data, use predefined schema
        string table_name = is_table_scan ? inputs[3].GetValue<string>() : "customers";
        auto mock_table = SnowflakeMockData::GetMockTable("PUBLIC", table_name);
        
        for (const auto &column : mock_table.columns) {
            names.push_back(column.name);
            return_types.push_back(column.type);
            bind_data->column_names.push_back(column.name);
            bind_data->column_types.push_back(column.type);
        }
    } else {
        // For real connections, use the table reader
        try {
            // Get the connection from the pool
            auto connection = SnowflakeConnectionManager::GetConnection(context, connection_name);
            
            // Create table reader
            SnowflakeTableReader reader(*connection);
            
            // For table scans, use database, schema, and table names
            if (is_table_scan) {
                // Read the table data and cache it
                auto chunks = reader.ReadTable(database_name, schema_name, table_name);
                
                // Get column info after reading the table
                auto column_info = reader.GetColumnInfo();
                
                // Set up return types and names
                for (const auto &col : column_info) {
                    names.push_back(col.first);
                    return_types.push_back(col.second);
                    bind_data->column_names.push_back(col.first);
                    bind_data->column_types.push_back(col.second);
                }
                
                // Convert std::vector to duckdb::vector
                bind_data->cached_chunks.reserve(chunks.size());
                for (auto &chunk : chunks) {
                    bind_data->cached_chunks.push_back(duckdb::unique_ptr<DataChunk>(chunk.release()));
                }
            } else {
                // For custom queries, we need to execute and get metadata
                throw NotImplementedException("Custom queries not yet implemented. Use table scan format.");
            }
            
            // Connection is automatically returned to the pool when shared_ptr goes out of scope
            
        } catch (const std::exception &e) {
            throw IOException("Failed to scan Snowflake table: %s", e.what());
        }
    }
    
    return std::move(bind_data);
}

static unique_ptr<GlobalTableFunctionState> SnowflakeScanInitGlobal(ClientContext &context,
                                                                    TableFunctionInitInput &input) {
    return make_uniq<SnowflakeScanGlobalState>();
}

static unique_ptr<LocalTableFunctionState> SnowflakeScanInitLocal(ExecutionContext &context,
                                                                 TableFunctionInitInput &input,
                                                                 GlobalTableFunctionState *global_state) {
    return make_uniq<SnowflakeScanLocalState>();
}

static void SnowflakeScanFunc(ClientContext &context, TableFunctionInput &data_p, DataChunk &output) {
    auto &bind_data = data_p.bind_data->Cast<SnowflakeScanBindData>();
    auto &global_state = data_p.global_state->Cast<SnowflakeScanGlobalState>();
    auto &local_state = data_p.local_state->Cast<SnowflakeScanLocalState>();
    
    lock_guard<mutex> lock(global_state.lock);
    
    if (global_state.finished) {
        return;
    }
    
    if (bind_data.use_mock_data) {
        // Use mock data for testing
        string table_name = "customers"; // default
        if (bind_data.is_table_scan && bind_data.query.find("orders") != string::npos) {
            table_name = "orders";
        }
        idx_t total_rows = SnowflakeMockData::GetMockRowCount(table_name);
        
        // Check if we've returned all the mock data
        if (global_state.rows_returned >= total_rows) {
            global_state.finished = true;
            return;
        }
        
        // Calculate how many rows to return in this batch
        idx_t rows_to_return = MinValue<idx_t>(STANDARD_VECTOR_SIZE, total_rows - global_state.rows_returned);
        
        // Fill the output chunk with mock data
        for (idx_t col_idx = 0; col_idx < bind_data.column_types.size(); col_idx++) {
            auto &vec = output.data[col_idx];
            auto &type = bind_data.column_types[col_idx];
            auto &col_name = bind_data.column_names[col_idx];
            
            // Fill vector based on type with mock data
            switch (type.id()) {
                case LogicalTypeId::INTEGER: {
                    auto data = FlatVector::GetData<int32_t>(vec);
                    for (idx_t i = 0; i < rows_to_return; i++) {
                        // Generate mock data based on column name
                        if (col_name == "customer_id") {
                            data[i] = global_state.rows_returned + i + 1;
                        } else {
                            data[i] = (global_state.rows_returned + i) * 10;
                        }
                    }
                    break;
                }
                case LogicalTypeId::BIGINT: {
                    auto data = FlatVector::GetData<int64_t>(vec);
                    for (idx_t i = 0; i < rows_to_return; i++) {
                        // Generate mock order IDs
                        data[i] = 1000 + global_state.rows_returned + i;
                    }
                    break;
                }
                case LogicalTypeId::DOUBLE: {
                    auto data = FlatVector::GetData<double>(vec);
                    for (idx_t i = 0; i < rows_to_return; i++) {
                        // Generate mock amounts
                        data[i] = 10.50 + (global_state.rows_returned + i) * 1.25;
                    }
                    break;
                }
                case LogicalTypeId::BOOLEAN: {
                    auto data = FlatVector::GetData<bool>(vec);
                    for (idx_t i = 0; i < rows_to_return; i++) {
                        // Alternate true/false
                        data[i] = (global_state.rows_returned + i) % 2 == 0;
                    }
                break;
            }
            case LogicalTypeId::VARCHAR: {
                for (idx_t i = 0; i < rows_to_return; i++) {
                    string str_val;
                    if (col_name == "name") {
                        str_val = "Customer_" + to_string(global_state.rows_returned + i);
                    } else if (col_name == "email") {
                        str_val = "user" + to_string(global_state.rows_returned + i) + "@example.com";
                    } else if (col_name == "status") {
                        str_val = ((global_state.rows_returned + i) % 3 == 0) ? "completed" : "pending";
                    } else {
                        str_val = "Value_" + to_string(global_state.rows_returned + i);
                    }
                    FlatVector::GetData<string_t>(vec)[i] = StringVector::AddString(vec, str_val);
                }
                break;
            }
            default:
                throw NotImplementedException("Type %s not implemented in mock snowflake_scan", type.ToString());
        }
    }
    
    output.SetCardinality(rows_to_return);
    global_state.rows_returned += rows_to_return;
    } else {
        // Use real data from cached chunks
        if (global_state.current_chunk_idx >= bind_data.cached_chunks.size()) {
            global_state.finished = true;
            return;
        }
        
        // Copy data from cached chunk to output
        auto &cached_chunk = *bind_data.cached_chunks[global_state.current_chunk_idx];
        output.Reference(cached_chunk);
        
        global_state.rows_returned += cached_chunk.size();
        global_state.current_chunk_idx++;
    }
}

// Get bind info for EXPLAIN
static BindInfo SnowflakeScanGetBindInfo(const optional_ptr<FunctionData> bind_data) {
    auto result = BindInfo(ScanType::EXTERNAL);
    if (bind_data) {
        auto &snowflake_bind = bind_data->Cast<SnowflakeScanBindData>();
        result.InsertOption("connection", Value(snowflake_bind.connection_name));
        result.InsertOption("query", Value(snowflake_bind.query));
        result.InsertOption("mock_data", Value(snowflake_bind.use_mock_data));
    }
    return result;
}

// Cardinality estimation
static unique_ptr<NodeStatistics> SnowflakeScanCardinality(ClientContext &context, const FunctionData *bind_data_p) {
    // For now, return a fixed estimate
    // In real implementation, this would query Snowflake statistics
    return make_uniq<NodeStatistics>(1000000);
}

// Progress reporting
static double SnowflakeScanProgress(ClientContext &context, const FunctionData *bind_data_p,
                                   const GlobalTableFunctionState *global_state_p) {
    if (!global_state_p || !bind_data_p) {
        return 0;
    }
    auto &global_state = global_state_p->Cast<SnowflakeScanGlobalState>();
    if (global_state.finished) {
        return 1.0;
    }
    // Simple progress based on mock data
    auto &bind_data = bind_data_p->Cast<SnowflakeScanBindData>();
    string table_name = "customers";
    if (bind_data.query.find("orders") != string::npos) {
        table_name = "orders";
    }
    idx_t total_rows = SnowflakeMockData::GetMockRowCount(table_name);
    return double(global_state.rows_returned) / double(total_rows);
}

void RegisterSnowflakeScanFunction(DatabaseInstance &db) {
    // Register 4-parameter version (connection, database, schema, table)
    TableFunction snowflake_scan_table("snowflake_scan", {LogicalType::VARCHAR, LogicalType::VARCHAR, LogicalType::VARCHAR, LogicalType::VARCHAR},
                                      SnowflakeScanFunc, SnowflakeScanBind, SnowflakeScanInitGlobal, SnowflakeScanInitLocal);
    
    // Set additional properties
    snowflake_scan_table.get_bind_info = SnowflakeScanGetBindInfo;
    snowflake_scan_table.cardinality = SnowflakeScanCardinality;
    snowflake_scan_table.table_scan_progress = SnowflakeScanProgress;
    snowflake_scan_table.projection_pushdown = true;
    snowflake_scan_table.filter_pushdown = true;
    
    ExtensionUtil::RegisterFunction(db, snowflake_scan_table);
    
    // Register 2-parameter version (connection, query)
    TableFunction snowflake_scan_query("snowflake_scan", {LogicalType::VARCHAR, LogicalType::VARCHAR},
                                      SnowflakeScanFunc, SnowflakeScanBind, SnowflakeScanInitGlobal, SnowflakeScanInitLocal);
    
    // Set additional properties
    snowflake_scan_query.get_bind_info = SnowflakeScanGetBindInfo;
    snowflake_scan_query.cardinality = SnowflakeScanCardinality;
    snowflake_scan_query.table_scan_progress = SnowflakeScanProgress;
    snowflake_scan_query.projection_pushdown = true;
    snowflake_scan_query.filter_pushdown = true;
    
    ExtensionUtil::RegisterFunction(db, snowflake_scan_query);
}

//===--------------------------------------------------------------------===//
// Connection Management Functions
//===--------------------------------------------------------------------===//

static void CreateSnowflakeConnectionFunction(DataChunk &args, ExpressionState &state, Vector &result) {
    // Extract parameters
    auto connection_name_str = args.data[0].GetValue(0).ToString();
    auto account_str = args.data[1].GetValue(0).ToString();
    auto user_str = args.data[2].GetValue(0).ToString();
    auto auth_credential_str = args.data[3].GetValue(0).ToString();
    
    // Validate required parameters
    if (connection_name_str.empty()) {
        throw InvalidInputException("Connection name cannot be empty");
    }
    if (account_str.empty()) {
        throw InvalidInputException("Account cannot be empty");
    }
    if (user_str.empty()) {
        throw InvalidInputException("User cannot be empty");
    }
    if (auth_credential_str.empty()) {
        throw InvalidInputException("Password or private key PEM cannot be empty");
    }
    
    // Create auth parameters
    SnowflakeAuthParams params;
    params.account = account_str;
    params.user = user_str;
    
    // Check if this is JWT auth (credential contains PEM data or path)
    if (auth_credential_str.find("-----BEGIN") != string::npos || auth_credential_str.find(".pem") != string::npos) {
        // This is JWT authentication
        params.use_jwt_auth = true;
        
        // Check if it's a file path or inline PEM
        if (auth_credential_str.find("-----BEGIN") != string::npos) {
            // Inline PEM key
            params.private_key_pem = auth_credential_str;
        } else {
            // File path - read the PEM file
            std::ifstream pem_file(auth_credential_str);
            if (!pem_file.is_open()) {
                throw IOException("Failed to open private key file: %s", auth_credential_str.c_str());
            }
            std::stringstream buffer;
            buffer << pem_file.rdbuf();
            params.private_key_pem = buffer.str();
            pem_file.close();
        }
    } else {
        // Regular password auth
        params.password = auth_credential_str;
        params.use_jwt_auth = false;
    }
    
    // Optional parameters
    if (args.ColumnCount() > 4 && !args.data[4].GetValue(0).IsNull()) {
        params.warehouse = args.data[4].GetValue(0).ToString();
    }
    if (args.ColumnCount() > 5 && !args.data[5].GetValue(0).IsNull()) {
        params.database = args.data[5].GetValue(0).ToString();
    }
    if (args.ColumnCount() > 6 && !args.data[6].GetValue(0).IsNull()) {
        params.schema = args.data[6].GetValue(0).ToString();
    }
    if (args.ColumnCount() > 7 && !args.data[7].GetValue(0).IsNull()) {
        params.role = args.data[7].GetValue(0).ToString();
    }
    
    try {
        // Get the client context from the expression state
        auto &context = state.GetContext();
        
        // Register the connection using the connection manager
        SnowflakeConnectionManager::RegisterConnection(context, connection_name_str, params);
        
        result.SetValue(0, Value("Connection '" + connection_name_str + "' created successfully"));
    } catch (const std::exception &e) {
        throw IOException("Failed to create connection: %s", e.what());
    }
}

static void CreateSnowflakeJWTConnectionFunction(DataChunk &args, ExpressionState &state, Vector &result) {
    // Extract parameters
    auto connection_name_str = args.data[0].GetValue(0).ToString();
    auto account_str = args.data[1].GetValue(0).ToString();
    auto user_str = args.data[2].GetValue(0).ToString();
    auto private_key_str = args.data[3].GetValue(0).ToString();
    auto private_key_password = args.data[4].GetValue(0).ToString();
    
    // Validate required parameters
    if (connection_name_str.empty()) {
        throw InvalidInputException("Connection name cannot be empty");
    }
    if (account_str.empty()) {
        throw InvalidInputException("Account cannot be empty");
    }
    if (user_str.empty()) {
        throw InvalidInputException("User cannot be empty");
    }
    if (private_key_str.empty()) {
        throw InvalidInputException("Private key or path cannot be empty");
    }
    
    // Create auth parameters
    SnowflakeAuthParams params;
    params.account = account_str;
    params.user = user_str;
    params.use_jwt_auth = true;
    params.private_key_pass = private_key_password;
    
    // Check if it's a file path or inline PEM
    if (private_key_str.find("-----BEGIN") != string::npos) {
        // Inline PEM key
        params.private_key_pem = private_key_str;
    } else {
        // File path - read the PEM file
        std::ifstream pem_file(private_key_str);
        if (!pem_file.is_open()) {
            throw IOException("Failed to open private key file: %s", private_key_str.c_str());
        }
        std::stringstream buffer;
        buffer << pem_file.rdbuf();
        params.private_key_pem = buffer.str();
        pem_file.close();
    }
    
    try {
        // Get the client context from the expression state
        auto &context = state.GetContext();
        
        // Register the connection using the connection manager
        SnowflakeConnectionManager::RegisterConnection(context, connection_name_str, params);
        
        result.SetValue(0, Value("JWT connection '" + connection_name_str + "' created successfully"));
    } catch (const std::exception &e) {
        throw IOException("Failed to create JWT connection: %s", e.what());
    }
}

static void CloseSnowflakeConnectionFunction(DataChunk &args, ExpressionState &state, Vector &result) {
    // Extract connection name
    auto connection_name_str = args.data[0].GetValue(0).ToString();
    
    if (connection_name_str.empty()) {
        throw InvalidInputException("Connection name cannot be empty");
    }
    
    try {
        // Get the client context from the expression state
        auto &context = state.GetContext();
        
        // Close the connection using the connection manager
        SnowflakeConnectionManager::CloseConnection(context, connection_name_str);
        
        result.SetValue(0, Value("Connection '" + connection_name_str + "' closed successfully"));
    } catch (const std::exception &e) {
        // It's ok if connection doesn't exist when closing
        result.SetValue(0, Value("Connection '" + connection_name_str + "' closed"));
    }
}

struct ListConnectionsBindData : public TableFunctionData {
    std::vector<std::string> connection_names;
    idx_t current_idx = 0;
};

static void ListSnowflakeConnectionsFunction(ClientContext &context, TableFunctionInput &data_p, DataChunk &output) {
    auto &bind_data = data_p.bind_data->CastNoConst<ListConnectionsBindData>();
    
    idx_t count = 0;
    auto &pool = SnowflakeConnectionPool::GetInstance();
    
    while (bind_data.current_idx < bind_data.connection_names.size() && count < STANDARD_VECTOR_SIZE) {
        const auto &conn_name = bind_data.connection_names[bind_data.current_idx];
        
        try {
            // Get connection parameters
            auto params = pool.GetConnectionParams(conn_name);
            
            // Set values for each column
            output.SetValue(0, count, Value(conn_name));                    // connection_name
            output.SetValue(1, count, Value(params.account));              // account
            output.SetValue(2, count, Value(params.user));                 // user
            output.SetValue(3, count, Value(params.warehouse));            // warehouse
            output.SetValue(4, count, Value(params.database));             // database
            output.SetValue(5, count, Value(params.schema));               // schema
            output.SetValue(6, count, Value(params.role));                 // role
            
            count++;
        } catch (...) {
            // Skip connections that can't be accessed
        }
        
        bind_data.current_idx++;
    }
    
    output.SetCardinality(count);
}

static unique_ptr<FunctionData> ListSnowflakeConnectionsBind(ClientContext &context, TableFunctionBindInput &input,
                                                            vector<LogicalType> &return_types, vector<string> &names) {
    names.push_back("connection_name");
    return_types.push_back(LogicalType::VARCHAR);
    
    names.push_back("account");
    return_types.push_back(LogicalType::VARCHAR);
    
    names.push_back("user");
    return_types.push_back(LogicalType::VARCHAR);
    
    names.push_back("warehouse");
    return_types.push_back(LogicalType::VARCHAR);
    
    names.push_back("database");
    return_types.push_back(LogicalType::VARCHAR);
    
    names.push_back("schema");
    return_types.push_back(LogicalType::VARCHAR);
    
    names.push_back("role");
    return_types.push_back(LogicalType::VARCHAR);
    
    // Create bind data with the list of connections
    auto bind_data = make_uniq<ListConnectionsBindData>();
    auto &pool = SnowflakeConnectionPool::GetInstance();
    bind_data->connection_names = pool.ListConnectionNames();
    
    return std::move(bind_data);
}

void RegisterSnowflakeConnectionFunctions(DatabaseInstance &db) {
    // Create connection function with mandatory parameters
    vector<LogicalType> create_conn_types = {
        LogicalType::VARCHAR,  // connection_name
        LogicalType::VARCHAR,  // account
        LogicalType::VARCHAR,  // user
        LogicalType::VARCHAR   // auth_credential (password or private_key_pem)
    };
    
    auto create_conn_fun = ScalarFunction("create_snowflake_connection", create_conn_types, 
                                         LogicalType::VARCHAR, CreateSnowflakeConnectionFunction);
    ExtensionUtil::RegisterFunction(db, create_conn_fun);
    
    // Register overload with all parameters
    vector<LogicalType> create_conn_all_types = {
        LogicalType::VARCHAR,  // connection_name
        LogicalType::VARCHAR,  // account
        LogicalType::VARCHAR,  // user
        LogicalType::VARCHAR,  // auth_credential (password or private_key_pem)
        LogicalType::VARCHAR,  // warehouse
        LogicalType::VARCHAR,  // database
        LogicalType::VARCHAR,  // schema
        LogicalType::VARCHAR   // role
    };
    auto create_conn_all_fun = ScalarFunction("create_snowflake_connection", create_conn_all_types,
                                             LogicalType::VARCHAR, CreateSnowflakeConnectionFunction);
    ExtensionUtil::RegisterFunction(db, create_conn_all_fun);
    
    // Register JWT authentication function with private key password
    vector<LogicalType> create_jwt_conn_types = {
        LogicalType::VARCHAR,  // connection_name
        LogicalType::VARCHAR,  // account
        LogicalType::VARCHAR,  // user
        LogicalType::VARCHAR,  // private_key_pem_or_path
        LogicalType::VARCHAR   // private_key_password
    };
    auto create_jwt_conn_fun = ScalarFunction("create_snowflake_jwt_connection", create_jwt_conn_types,
                                             LogicalType::VARCHAR, CreateSnowflakeJWTConnectionFunction);
    ExtensionUtil::RegisterFunction(db, create_jwt_conn_fun);
    
    // Close connection function
    auto close_conn_fun = ScalarFunction("close_snowflake_connection", {LogicalType::VARCHAR}, 
                                        LogicalType::VARCHAR, CloseSnowflakeConnectionFunction);
    ExtensionUtil::RegisterFunction(db, close_conn_fun);
    
    // List connections table function
    TableFunction list_conn_fun("list_snowflake_connections", {}, 
                               ListSnowflakeConnectionsFunction, ListSnowflakeConnectionsBind);
    ExtensionUtil::RegisterFunction(db, list_conn_fun);
}

} // namespace duckdb