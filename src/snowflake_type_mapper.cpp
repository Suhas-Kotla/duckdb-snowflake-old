#include "include/snowflake/snowflake_type_mapper.hpp"
#include "duckdb/common/string_util.hpp"
#include "duckdb/common/exception.hpp"
#include <algorithm>
#include <cctype>

namespace duckdb {

void SnowflakeTypeMapper::ParseTypeWithParameters(const string &type_str, string &base_type, 
                                                   vector<string> &parameters) {
    // Find opening parenthesis
    auto paren_pos = type_str.find('(');
    
    if (paren_pos == string::npos) {
        // No parameters
        base_type = type_str;
        StringUtil::Trim(base_type);
        base_type = StringUtil::Upper(base_type);
        parameters.clear();
        return;
    }
    
    // Extract base type
    base_type = type_str.substr(0, paren_pos);
    StringUtil::Trim(base_type);
    base_type = StringUtil::Upper(base_type);
    
    // Find closing parenthesis
    auto close_paren = type_str.find(')', paren_pos);
    if (close_paren == string::npos) {
        throw InvalidInputException("Invalid type specification: missing closing parenthesis in '%s'", type_str);
    }
    
    // Extract parameters string
    string params_str = type_str.substr(paren_pos + 1, close_paren - paren_pos - 1);
    
    // Split by comma
    parameters = StringUtil::Split(params_str, ',');
    
    // Trim each parameter
    for (auto &param : parameters) {
        StringUtil::Trim(param);
    }
}

bool SnowflakeTypeMapper::ExtractNumericParameters(const vector<string> &params, 
                                                    uint8_t &precision, uint8_t &scale) {
    if (params.empty()) {
        return false;
    }
    
    try {
        precision = std::stoi(params[0]);
        scale = 0;
        
        if (params.size() > 1) {
            scale = std::stoi(params[1]);
        }
        
        return true;
    } catch (...) {
        return false;
    }
}

LogicalType SnowflakeTypeMapper::MapSnowflakeType(const string &snowflake_type) {
    string base_type;
    vector<string> parameters;
    
    ParseTypeWithParameters(snowflake_type, base_type, parameters);
    
    // Handle NUMBER/DECIMAL types
    if (base_type == "NUMBER" || base_type == "DECIMAL" || base_type == "NUMERIC") {
        uint8_t precision = 38; // Snowflake default
        uint8_t scale = 0;
        
        if (ExtractNumericParameters(parameters, precision, scale)) {
            // DuckDB DECIMAL has max precision of 38
            if (precision > 38) {
                precision = 38;
            }
            if (scale > precision) {
                scale = precision;
            }
            return LogicalType::DECIMAL(precision, scale);
        }
        
        // Default NUMBER without parameters
        return LogicalType::DECIMAL(38, 0);
    }
    
    // Integer types
    if (base_type == "INT" || base_type == "INTEGER") {
        return LogicalType::INTEGER;
    }
    
    if (base_type == "BIGINT") {
        return LogicalType::BIGINT;
    }
    
    if (base_type == "SMALLINT" || base_type == "TINYINT") {
        return LogicalType::SMALLINT;
    }
    
    // Floating point types
    if (base_type == "FLOAT" || base_type == "FLOAT4" || base_type == "FLOAT8" || 
        base_type == "DOUBLE" || base_type == "DOUBLE PRECISION" || base_type == "REAL") {
        return LogicalType::DOUBLE;
    }
    
    // String types
    if (base_type == "VARCHAR" || base_type == "STRING" || base_type == "TEXT" || 
        base_type == "CHAR" || base_type == "CHARACTER") {
        // DuckDB doesn't enforce VARCHAR length limits, so we just return VARCHAR
        return LogicalType::VARCHAR;
    }
    
    // Boolean type
    if (base_type == "BOOLEAN" || base_type == "BOOL") {
        return LogicalType::BOOLEAN;
    }
    
    // Date type
    if (base_type == "DATE") {
        return LogicalType::DATE;
    }
    
    // Time type
    if (base_type == "TIME") {
        return LogicalType::TIME;
    }
    
    // Timestamp types
    if (base_type == "TIMESTAMP" || base_type == "TIMESTAMP_NTZ" || base_type == "DATETIME") {
        return LogicalType::TIMESTAMP;
    }
    
    if (base_type == "TIMESTAMP_TZ" || base_type == "TIMESTAMP_LTZ" || 
        base_type == "TIMESTAMPTZ" || base_type == "TIMESTAMP WITH TIME ZONE") {
        return LogicalType::TIMESTAMP_TZ;
    }
    
    // Binary type
    if (base_type == "BINARY" || base_type == "VARBINARY") {
        return LogicalType::BLOB;
    }
    
    // VARIANT/OBJECT/ARRAY types - map to VARCHAR (JSON stored as string)
    if (base_type == "VARIANT" || base_type == "OBJECT" || base_type == "ARRAY") {
        return LogicalType::VARCHAR;
    }
    
    // Default: throw exception for unknown types
    throw NotImplementedException("Unsupported Snowflake type: %s", snowflake_type);
}

string SnowflakeTypeMapper::GetSnowflakeTypeName(const LogicalType &duckdb_type) {
    switch (duckdb_type.id()) {
    case LogicalTypeId::BOOLEAN:
        return "BOOLEAN";
        
    case LogicalTypeId::TINYINT:
    case LogicalTypeId::SMALLINT:
        return "SMALLINT";
        
    case LogicalTypeId::INTEGER:
        return "INTEGER";
        
    case LogicalTypeId::BIGINT:
        return "BIGINT";
        
    case LogicalTypeId::UTINYINT:
    case LogicalTypeId::USMALLINT:
    case LogicalTypeId::UINTEGER:
    case LogicalTypeId::UBIGINT:
        // Snowflake doesn't have unsigned types, map to next larger signed type
        return "NUMBER";
        
    case LogicalTypeId::FLOAT:
    case LogicalTypeId::DOUBLE:
        return "DOUBLE";
        
    case LogicalTypeId::DECIMAL: {
        uint8_t width, scale;
        duckdb_type.GetDecimalProperties(width, scale);
        return StringUtil::Format("DECIMAL(%d,%d)", width, scale);
    }
    
    case LogicalTypeId::VARCHAR:
    case LogicalTypeId::CHAR:
        return "VARCHAR";
        
    case LogicalTypeId::BLOB:
        return "BINARY";
        
    case LogicalTypeId::DATE:
        return "DATE";
        
    case LogicalTypeId::TIME:
        return "TIME";
        
    case LogicalTypeId::TIMESTAMP:
    case LogicalTypeId::TIMESTAMP_MS:
    case LogicalTypeId::TIMESTAMP_NS:
    case LogicalTypeId::TIMESTAMP_SEC:
        return "TIMESTAMP_NTZ";
        
    case LogicalTypeId::TIMESTAMP_TZ:
        return "TIMESTAMP_TZ";
        
    // JSON is stored as VARCHAR in DuckDB
    // case LogicalTypeId::JSON:
    //     return "VARIANT";
        
    case LogicalTypeId::UUID:
        return "VARCHAR";
        
    case LogicalTypeId::INTERVAL:
        // Snowflake doesn't have INTERVAL type, use VARCHAR
        return "VARCHAR";
        
    case LogicalTypeId::LIST:
    case LogicalTypeId::ARRAY:
        return "ARRAY";
        
    case LogicalTypeId::STRUCT:
    case LogicalTypeId::MAP:
        return "OBJECT";
        
    default:
        throw NotImplementedException("No Snowflake equivalent for DuckDB type: %s", 
                                      duckdb_type.ToString());
    }
}

} // namespace duckdb