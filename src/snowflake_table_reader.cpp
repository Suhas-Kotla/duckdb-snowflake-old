#include "include/snowflake/snowflake_table_reader.hpp"
#include "duckdb/common/string_util.hpp"
#include "duckdb/common/types/date.hpp"
#include "duckdb/common/types/timestamp.hpp"
#include "duckdb/common/types/decimal.hpp"
#include "yyjson.hpp"
#include <sstream>
#include <cmath>
#include <iostream>

namespace duckdb {

using namespace duckdb_yyjson;

SnowflakeTableReader::SnowflakeTableReader(SnowflakeConnection &connection) 
    : connection(connection) {
}

std::vector<std::unique_ptr<DataChunk>> SnowflakeTableReader::ReadTable(
    const std::string &database,
    const std::string &schema,
    const std::string &table,
    idx_t limit) {
    
    // Clear previous column info
    column_info.clear();
    
    // Build the SELECT query
    std::stringstream query;
    query << "SELECT * FROM " << database << "." << schema << "." << table;
    if (limit > 0) {
        query << " LIMIT " << limit;
    }
    
    // Execute the query
    auto result_json = connection.ExecuteQuery(query.str());
    
    std::cout << "DEBUG: Received response from Snowflake (first 500 chars): " << result_json.substr(0, 500) << "..." << std::endl;
    
    // Parse JSON result from Snowflake
    std::vector<std::unique_ptr<DataChunk>> chunks;
    
    // Parse the JSON response
    yyjson_doc *doc = yyjson_read(result_json.c_str(), result_json.length(), 0);
    if (!doc) {
        throw IOException("Failed to parse Snowflake response as JSON");
    }
    
    yyjson_val *root = yyjson_doc_get_root(doc);
    if (!root) {
        yyjson_doc_free(doc);
        throw IOException("Invalid Snowflake response - no root element");
    }
    
    // Get the data array
    yyjson_val *data_array = yyjson_obj_get(root, "data");
    if (!data_array || !yyjson_is_arr(data_array)) {
        // Try alternative response format
        data_array = yyjson_obj_get(root, "rowset");
        if (!data_array || !yyjson_is_arr(data_array)) {
            yyjson_doc_free(doc);
            throw IOException("No data array found in Snowflake response");
        }
    }
    
    // Get column metadata
    yyjson_val *rowtype = yyjson_obj_get(root, "rowtype");
    if (!rowtype || !yyjson_is_arr(rowtype)) {
        yyjson_doc_free(doc);
        throw IOException("No column metadata found in Snowflake response");
    }
    
    // Parse column information
    std::vector<LogicalType> column_types;
    size_t col_idx = 0;
    size_t col_count = yyjson_arr_size(rowtype);
    yyjson_val *col;
    yyjson_arr_foreach(rowtype, col_idx, col_count, col) {
        yyjson_val *name_val = yyjson_obj_get(col, "name");
        yyjson_val *type_val = yyjson_obj_get(col, "type");
        
        if (!name_val || !type_val) {
            continue;
        }
        
        std::string col_name = yyjson_get_str(name_val);
        std::string col_type = yyjson_get_str(type_val);
        
        // Map Snowflake type to DuckDB type
        LogicalType duckdb_type = type_mapper.MapSnowflakeType(col_type);
        
        column_info.push_back({col_name, duckdb_type});
        column_types.push_back(duckdb_type);
    }
    
    if (column_types.empty()) {
        yyjson_doc_free(doc);
        throw IOException("No columns found in Snowflake response");
    }
    
    // Process data rows
    size_t total_rows = yyjson_arr_size(data_array);
    if (total_rows == 0) {
        yyjson_doc_free(doc);
        return chunks; // Empty result set
    }
    
    // Calculate number of chunks needed
    idx_t rows_per_chunk = STANDARD_VECTOR_SIZE;
    idx_t num_chunks = (total_rows + rows_per_chunk - 1) / rows_per_chunk;
    
    size_t row_idx = 0;
    yyjson_val *row;
    
    for (idx_t chunk_idx = 0; chunk_idx < num_chunks; chunk_idx++) {
        auto chunk = CreateDataChunk(column_types);
        
        idx_t chunk_size = 0;
        idx_t max_chunk_size = MinValue<idx_t>(rows_per_chunk, total_rows - chunk_idx * rows_per_chunk);
        
        // Fill the chunk with data
        while (chunk_size < max_chunk_size && row_idx < total_rows) {
            row = yyjson_arr_get(data_array, row_idx);
            if (!row || !yyjson_is_arr(row)) {
                row_idx++;
                continue;
            }
            
            // Process each column in the row
            for (idx_t col_idx = 0; col_idx < column_types.size(); col_idx++) {
                yyjson_val *val = yyjson_arr_get(row, col_idx);
                
                if (!val || yyjson_is_null(val)) {
                    FlatVector::SetNull(chunk->data[col_idx], chunk_size, true);
                } else {
                    // Convert based on JSON type and target type
                    ConvertJsonValue(val, column_types[col_idx], chunk->data[col_idx], chunk_size);
                }
            }
            
            chunk_size++;
            row_idx++;
        }
        
        chunk->SetCardinality(chunk_size);
        chunks.push_back(std::move(chunk));
    }
    
    yyjson_doc_free(doc);
    return chunks;
}

std::vector<std::pair<std::string, LogicalType>> SnowflakeTableReader::GetColumnInfo() const {
    return column_info;
}

std::unique_ptr<DataChunk> SnowflakeTableReader::CreateDataChunk(
    const std::vector<LogicalType> &types) {
    auto chunk = make_uniq<DataChunk>();
    // Convert std::vector to duckdb::vector
    duckdb::vector<LogicalType> duckdb_types;
    for (const auto &type : types) {
        duckdb_types.push_back(type);
    }
    chunk->Initialize(Allocator::DefaultAllocator(), duckdb_types);
    return chunk;
}

void SnowflakeTableReader::ConvertJsonValue(void *json_val_ptr,
                                           const LogicalType &target_type,
                                           Vector &output,
                                           idx_t row_idx) {
    yyjson_val *json_val = static_cast<yyjson_val *>(json_val_ptr);
    // Handle NULL values
    if (!json_val || yyjson_is_null(json_val)) {
        FlatVector::SetNull(output, row_idx, true);
        return;
    }
    
    // Convert based on the target type
    switch (target_type.id()) {
    case LogicalTypeId::BOOLEAN: {
        auto data = FlatVector::GetData<bool>(output);
        if (yyjson_is_bool(json_val)) {
            data[row_idx] = yyjson_get_bool(json_val);
        } else if (yyjson_is_str(json_val)) {
            std::string str_val = yyjson_get_str(json_val);
            data[row_idx] = (str_val == "true" || str_val == "TRUE" || str_val == "1");
        } else if (yyjson_is_num(json_val)) {
            data[row_idx] = yyjson_get_int(json_val) != 0;
        }
        break;
    }
    case LogicalTypeId::TINYINT: {
        auto data = FlatVector::GetData<int8_t>(output);
        if (yyjson_is_num(json_val)) {
            data[row_idx] = static_cast<int8_t>(yyjson_get_int(json_val));
        } else if (yyjson_is_str(json_val)) {
            data[row_idx] = static_cast<int8_t>(std::stoi(yyjson_get_str(json_val)));
        }
        break;
    }
    case LogicalTypeId::SMALLINT: {
        auto data = FlatVector::GetData<int16_t>(output);
        if (yyjson_is_num(json_val)) {
            data[row_idx] = static_cast<int16_t>(yyjson_get_int(json_val));
        } else if (yyjson_is_str(json_val)) {
            data[row_idx] = static_cast<int16_t>(std::stoi(yyjson_get_str(json_val)));
        }
        break;
    }
    case LogicalTypeId::INTEGER: {
        auto data = FlatVector::GetData<int32_t>(output);
        if (yyjson_is_num(json_val)) {
            data[row_idx] = static_cast<int32_t>(yyjson_get_int(json_val));
        } else if (yyjson_is_str(json_val)) {
            data[row_idx] = std::stoi(yyjson_get_str(json_val));
        }
        break;
    }
    case LogicalTypeId::BIGINT: {
        auto data = FlatVector::GetData<int64_t>(output);
        if (yyjson_is_num(json_val)) {
            data[row_idx] = yyjson_get_int(json_val);
        } else if (yyjson_is_str(json_val)) {
            data[row_idx] = std::stoll(yyjson_get_str(json_val));
        }
        break;
    }
    case LogicalTypeId::FLOAT: {
        auto data = FlatVector::GetData<float>(output);
        if (yyjson_is_real(json_val)) {
            data[row_idx] = static_cast<float>(yyjson_get_real(json_val));
        } else if (yyjson_is_int(json_val)) {
            data[row_idx] = static_cast<float>(yyjson_get_int(json_val));
        } else if (yyjson_is_str(json_val)) {
            data[row_idx] = std::stof(yyjson_get_str(json_val));
        }
        break;
    }
    case LogicalTypeId::DOUBLE: {
        auto data = FlatVector::GetData<double>(output);
        if (yyjson_is_real(json_val)) {
            data[row_idx] = yyjson_get_real(json_val);
        } else if (yyjson_is_int(json_val)) {
            data[row_idx] = static_cast<double>(yyjson_get_int(json_val));
        } else if (yyjson_is_str(json_val)) {
            data[row_idx] = std::stod(yyjson_get_str(json_val));
        }
        break;
    }
    case LogicalTypeId::VARCHAR: {
        if (yyjson_is_str(json_val)) {
            const char *str = yyjson_get_str(json_val);
            FlatVector::GetData<string_t>(output)[row_idx] = 
                StringVector::AddString(output, str);
        } else if (yyjson_is_num(json_val)) {
            // Convert number to string
            std::string str_val;
            if (yyjson_is_real(json_val)) {
                str_val = std::to_string(yyjson_get_real(json_val));
            } else {
                str_val = std::to_string(yyjson_get_int(json_val));
            }
            FlatVector::GetData<string_t>(output)[row_idx] = 
                StringVector::AddString(output, str_val);
        } else if (yyjson_is_bool(json_val)) {
            const char *str = yyjson_get_bool(json_val) ? "true" : "false";
            FlatVector::GetData<string_t>(output)[row_idx] = 
                StringVector::AddString(output, str);
        }
        break;
    }
    case LogicalTypeId::DATE: {
        auto data = FlatVector::GetData<date_t>(output);
        if (yyjson_is_str(json_val)) {
            // Assuming Snowflake returns dates in YYYY-MM-DD format
            data[row_idx] = Date::FromString(yyjson_get_str(json_val));
        } else if (yyjson_is_num(json_val)) {
            // Might be epoch days
            data[row_idx] = date_t(yyjson_get_int(json_val));
        }
        break;
    }
    case LogicalTypeId::TIMESTAMP: {
        auto data = FlatVector::GetData<timestamp_t>(output);
        if (yyjson_is_str(json_val)) {
            // Assuming Snowflake returns timestamps in standard format
            data[row_idx] = Timestamp::FromString(yyjson_get_str(json_val));
        } else if (yyjson_is_num(json_val)) {
            // Might be epoch microseconds
            data[row_idx] = timestamp_t(yyjson_get_int(json_val));
        }
        break;
    }
    case LogicalTypeId::DECIMAL: {
        // For DECIMAL types, we need to handle based on the specific width
        auto width = DecimalType::GetWidth(target_type);
        auto scale = DecimalType::GetScale(target_type);
        
        double value = 0;
        if (yyjson_is_real(json_val)) {
            value = yyjson_get_real(json_val);
        } else if (yyjson_is_int(json_val)) {
            value = static_cast<double>(yyjson_get_int(json_val));
        } else if (yyjson_is_str(json_val)) {
            value = std::stod(yyjson_get_str(json_val));
        }
        
        if (width <= Decimal::MAX_WIDTH_INT64) {
            auto data = FlatVector::GetData<int64_t>(output);
            data[row_idx] = static_cast<int64_t>(value * std::pow(10, scale));
        } else if (width <= Decimal::MAX_WIDTH_INT128) {
            auto data = FlatVector::GetData<hugeint_t>(output);
            data[row_idx] = Hugeint::Convert(static_cast<int64_t>(value * std::pow(10, scale)));
        } else {
            throw NotImplementedException("Decimal width %d not supported", width);
        }
        break;
    }
    case LogicalTypeId::BLOB: {
        // For BLOB/BINARY data, assume it's base64 encoded in Snowflake
        if (yyjson_is_str(json_val)) {
            const char *str = yyjson_get_str(json_val);
            FlatVector::GetData<string_t>(output)[row_idx] = 
                StringVector::AddString(output, str);
        }
        break;
    }
    default:
        throw NotImplementedException("Type conversion for %s not implemented", 
                                    target_type.ToString());
    }
}

void SnowflakeTableReader::ConvertValue(const std::string &snowflake_value,
                                       const LogicalType &target_type,
                                       Vector &output,
                                       idx_t row_idx) {
    // Handle NULL values
    if (snowflake_value.empty() || snowflake_value == "NULL") {
        FlatVector::SetNull(output, row_idx, true);
        return;
    }
    
    // Convert based on the target type
    switch (target_type.id()) {
    case LogicalTypeId::BOOLEAN: {
        auto data = FlatVector::GetData<bool>(output);
        data[row_idx] = (snowflake_value == "true" || snowflake_value == "TRUE" || 
                        snowflake_value == "1");
        break;
    }
    case LogicalTypeId::TINYINT: {
        auto data = FlatVector::GetData<int8_t>(output);
        data[row_idx] = std::stoi(snowflake_value);
        break;
    }
    case LogicalTypeId::SMALLINT: {
        auto data = FlatVector::GetData<int16_t>(output);
        data[row_idx] = std::stoi(snowflake_value);
        break;
    }
    case LogicalTypeId::INTEGER: {
        auto data = FlatVector::GetData<int32_t>(output);
        data[row_idx] = std::stoi(snowflake_value);
        break;
    }
    case LogicalTypeId::BIGINT: {
        auto data = FlatVector::GetData<int64_t>(output);
        data[row_idx] = std::stoll(snowflake_value);
        break;
    }
    case LogicalTypeId::FLOAT: {
        auto data = FlatVector::GetData<float>(output);
        data[row_idx] = std::stof(snowflake_value);
        break;
    }
    case LogicalTypeId::DOUBLE: {
        auto data = FlatVector::GetData<double>(output);
        data[row_idx] = std::stod(snowflake_value);
        break;
    }
    case LogicalTypeId::VARCHAR: {
        // For VARCHAR, we need to add the string to the string heap
        FlatVector::GetData<string_t>(output)[row_idx] = 
            StringVector::AddString(output, snowflake_value);
        break;
    }
    case LogicalTypeId::DATE: {
        // Assuming Snowflake returns dates in YYYY-MM-DD format
        auto data = FlatVector::GetData<date_t>(output);
        data[row_idx] = Date::FromString(snowflake_value);
        break;
    }
    case LogicalTypeId::TIMESTAMP: {
        // Assuming Snowflake returns timestamps in standard format
        auto data = FlatVector::GetData<timestamp_t>(output);
        data[row_idx] = Timestamp::FromString(snowflake_value);
        break;
    }
    case LogicalTypeId::DECIMAL: {
        // For DECIMAL types, we need to handle based on the specific width
        auto width = DecimalType::GetWidth(target_type);
        auto scale = DecimalType::GetScale(target_type);
        
        if (width <= Decimal::MAX_WIDTH_INT64) {
            auto data = FlatVector::GetData<int64_t>(output);
            // Parse decimal string and convert to internal representation
            double value = std::stod(snowflake_value);
            data[row_idx] = static_cast<int64_t>(value * std::pow(10, scale));
        } else if (width <= Decimal::MAX_WIDTH_INT128) {
            auto data = FlatVector::GetData<hugeint_t>(output);
            // Parse decimal string and convert to internal representation
            double value = std::stod(snowflake_value);
            data[row_idx] = Hugeint::Convert(static_cast<int64_t>(value * std::pow(10, scale)));
        } else {
            throw NotImplementedException("Decimal width %d not supported", width);
        }
        break;
    }
    case LogicalTypeId::BLOB: {
        // For BLOB/BINARY data, assume it's base64 encoded in Snowflake
        // For now, just store as string - proper implementation would decode base64
        FlatVector::GetData<string_t>(output)[row_idx] = 
            StringVector::AddString(output, snowflake_value);
        break;
    }
    default:
        throw NotImplementedException("Type conversion for %s not implemented", 
                                    target_type.ToString());
    }
}

} // namespace duckdb