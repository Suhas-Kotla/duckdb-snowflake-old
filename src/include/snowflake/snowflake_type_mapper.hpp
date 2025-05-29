#pragma once

#include "duckdb/common/types.hpp"
#include <string>

namespace duckdb {

class SnowflakeTypeMapper {
public:
    // Map Snowflake type string to DuckDB LogicalType
    static LogicalType MapSnowflakeType(const string &snowflake_type);
    
    // Get Snowflake type name from DuckDB LogicalType
    static string GetSnowflakeTypeName(const LogicalType &duckdb_type);

private:
    // Helper method to parse type with parameters (e.g., VARCHAR(255), DECIMAL(10,2))
    static void ParseTypeWithParameters(const string &type_str, string &base_type, 
                                        vector<string> &parameters);
    
    // Helper method to extract numeric parameters
    static bool ExtractNumericParameters(const vector<string> &params, 
                                         uint8_t &precision, uint8_t &scale);
};

} // namespace duckdb