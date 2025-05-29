#include "include/snowflake_mock.hpp"
#include <sstream>
#include <algorithm>

namespace snowflake_mock {

void Connection::InitializeMockData() {
    // Create a sample customers table
    table_schemas_["customers"] = {
        {"customer_id", DataType::NUMBER, false},
        {"name", DataType::VARCHAR, false},
        {"email", DataType::VARCHAR, true},
        {"created_date", DataType::DATE, false},
        {"is_active", DataType::BOOLEAN, false}
    };
    
    table_data_["customers"] = {
        {"1", "Alice Smith", "alice@example.com", "2023-01-15", "true"},
        {"2", "Bob Johnson", "bob@example.com", "2023-02-20", "true"},
        {"3", "Charlie Brown", "", "2023-03-10", "false"},
        {"4", "Diana Prince", "diana@example.com", "2023-04-05", "true"},
        {"5", "Eve Wilson", "eve@example.com", "2023-05-12", "true"}
    };
    
    // Create a sample orders table
    table_schemas_["orders"] = {
        {"order_id", DataType::NUMBER, false},
        {"customer_id", DataType::NUMBER, false},
        {"order_date", DataType::TIMESTAMP, false},
        {"amount", DataType::NUMBER, false},
        {"status", DataType::VARCHAR, false}
    };
    
    table_data_["orders"] = {
        {"101", "1", "2023-06-01 10:30:00", "99.99", "completed"},
        {"102", "2", "2023-06-02 14:15:00", "149.50", "completed"},
        {"103", "1", "2023-06-03 09:00:00", "75.00", "pending"},
        {"104", "4", "2023-06-04 16:45:00", "200.00", "completed"},
        {"105", "5", "2023-06-05 11:20:00", "50.25", "cancelled"}
    };
}

std::unique_ptr<ResultSet> Connection::execute_query(const std::string& query) {
    // Simple mock query parser - just extract table name
    std::string query_lower = query;
    std::transform(query_lower.begin(), query_lower.end(), query_lower.begin(), ::tolower);
    
    // Find FROM clause
    size_t from_pos = query_lower.find("from");
    if (from_pos == std::string::npos) {
        return std::unique_ptr<ResultSet>(new ResultSet(std::vector<Column>(), std::vector<Row>()));
    }
    
    // Extract table name (simplified)
    size_t start = from_pos + 5; // "from "
    while (start < query.length() && std::isspace(query[start])) start++;
    size_t end = start;
    while (end < query.length() && !std::isspace(query[end]) && query[end] != ';') end++;
    
    std::string table_name = query.substr(start, end - start);
    
    // Return mock data for the table
    auto schema_it = table_schemas_.find(table_name);
    auto data_it = table_data_.find(table_name);
    
    if (schema_it != table_schemas_.end() && data_it != table_data_.end()) {
        return std::unique_ptr<ResultSet>(new ResultSet(schema_it->second, data_it->second));
    }
    
    // Empty result if table not found
    return std::unique_ptr<ResultSet>(new ResultSet(std::vector<Column>(), std::vector<Row>()));
}

std::vector<std::string> Connection::list_tables() const {
    std::vector<std::string> tables;
    for (const auto& pair : table_schemas_) {
        tables.push_back(pair.first);
    }
    return tables;
}

std::vector<Column> Connection::describe_table(const std::string& table_name) const {
    auto it = table_schemas_.find(table_name);
    if (it != table_schemas_.end()) {
        return it->second;
    }
    return std::vector<Column>();
}

} // namespace snowflake_mock