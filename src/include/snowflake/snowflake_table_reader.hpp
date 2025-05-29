#pragma once

#include "duckdb.hpp"
#include "duckdb/common/exception.hpp"
#include "duckdb/common/vector_operations/vector_operations.hpp"
#include "duckdb/function/table_function.hpp"
#include "snowflake_connection.hpp"
#include "snowflake_type_mapper.hpp"
#include <memory>
#include <vector>

namespace duckdb {

class SnowflakeTableReader {
public:
    // Constructor takes a reference to an existing connection
    explicit SnowflakeTableReader(SnowflakeConnection &connection);
    
    // Read table data from Snowflake
    // Parameters:
    //   - database: Snowflake database name
    //   - schema: Snowflake schema name
    //   - table: Snowflake table name
    //   - limit: Maximum number of rows to read (default 1000)
    // Returns: A vector of DataChunks containing the table data
    std::vector<std::unique_ptr<DataChunk>> ReadTable(const std::string &database,
                                                      const std::string &schema,
                                                      const std::string &table,
                                                      idx_t limit = 1000);
    
    // Get column information from the last read operation
    // Returns: Vector of column names and their corresponding DuckDB types
    std::vector<std::pair<std::string, LogicalType>> GetColumnInfo() const;

private:
    // Reference to the Snowflake connection
    SnowflakeConnection &connection;
    
    // Type mapper for converting Snowflake types to DuckDB types
    SnowflakeTypeMapper type_mapper;
    
    // Column information from the last read operation
    std::vector<std::pair<std::string, LogicalType>> column_info;
    
    // Helper method to convert a single Snowflake value to DuckDB format
    void ConvertValue(const std::string &snowflake_value, 
                     const LogicalType &target_type,
                     Vector &output,
                     idx_t row_idx);
    
    // Helper method to convert JSON value to DuckDB format
    void ConvertJsonValue(void *json_val,
                         const LogicalType &target_type,
                         Vector &output,
                         idx_t row_idx);
    
    // Helper method to create a DataChunk with the appropriate types
    std::unique_ptr<DataChunk> CreateDataChunk(const std::vector<LogicalType> &types);
};

} // namespace duckdb