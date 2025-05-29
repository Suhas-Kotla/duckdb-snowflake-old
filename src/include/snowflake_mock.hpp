#pragma once

#include <string>
#include <vector>
#include <memory>
#include <unordered_map>

namespace snowflake_mock {

// Mock data types matching Snowflake types
enum class DataType {
    VARCHAR,
    NUMBER,
    BOOLEAN,
    DATE,
    TIMESTAMP,
    VARIANT
};

// Mock column definition
struct Column {
    std::string name;
    DataType type;
    bool nullable;
};

// Mock row data
using Row = std::vector<std::string>;

// Mock result set
class ResultSet {
public:
    ResultSet(std::vector<Column> columns, std::vector<Row> rows)
        : columns_(std::move(columns)), rows_(std::move(rows)), current_row_(0) {}
    
    bool next() {
        if (current_row_ < rows_.size()) {
            current_row_++;
            return true;
        }
        return false;
    }
    
    const Row& current() const {
        return rows_[current_row_ - 1];
    }
    
    const std::vector<Column>& columns() const {
        return columns_;
    }
    
    size_t row_count() const {
        return rows_.size();
    }

private:
    std::vector<Column> columns_;
    std::vector<Row> rows_;
    size_t current_row_;
};

// Mock Snowflake connection
class Connection {
public:
    Connection(const std::string& account, const std::string& user, 
               const std::string& password, const std::string& database,
               const std::string& schema)
        : account_(account), user_(user), database_(database), schema_(schema) {
        // In mock mode, we always succeed
        connected_ = true;
        
        // Add some mock tables
        InitializeMockData();
    }
    
    bool is_connected() const { return connected_; }
    
    std::unique_ptr<ResultSet> execute_query(const std::string& query);
    
    std::vector<std::string> list_tables() const;
    std::vector<Column> describe_table(const std::string& table_name) const;

private:
    void InitializeMockData();
    
    std::string account_;
    std::string user_;
    std::string database_;
    std::string schema_;
    bool connected_;
    
    // Mock data storage
    std::unordered_map<std::string, std::vector<Column>> table_schemas_;
    std::unordered_map<std::string, std::vector<Row>> table_data_;
};

} // namespace snowflake_mock