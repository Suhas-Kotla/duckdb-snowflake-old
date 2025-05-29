#define DUCKDB_EXTENSION_MAIN

#include "snowflake_extension.hpp"
#include "snowflake_functions.hpp"
#include "duckdb.hpp"
#include "duckdb/main/extension_util.hpp"

namespace duckdb {

void SnowflakeExtension::Load(DuckDB &db) {
    // Register your functions here
    auto &db_instance = *db.instance;
    
    // Register the snowflake_scan table function
    RegisterSnowflakeScanFunction(db_instance);
    
    // Register connection management functions
    RegisterSnowflakeConnectionFunctions(db_instance);
    
    // Register the hello_world function (keeping for backwards compatibility)
    auto hello_world_fun = ScalarFunction("hello_world", {}, LogicalType::VARCHAR,
        [](DataChunk &args, ExpressionState &state, Vector &result) {
            result.SetValue(0, Value("Hello, DuckDB Extension!"));
        });
    ExtensionUtil::RegisterFunction(db_instance, hello_world_fun);
    
    // Register the greet function that takes a name parameter
    auto greet_fun = ScalarFunction("greet", {LogicalType::VARCHAR}, LogicalType::VARCHAR,
        [](DataChunk &args, ExpressionState &state, Vector &result) {
            auto &name_vector = args.data[0];
            UnaryExecutor::Execute<string_t, string_t>(
                name_vector, result, args.size(),
                [&](string_t name) {
                    auto greet_str = "Hello, " + name.GetString() + "!";
                    return StringVector::AddString(result, greet_str);
                });
        });
    ExtensionUtil::RegisterFunction(db_instance, greet_fun);
}

std::string SnowflakeExtension::Name() {
    return "snowflake";
}

std::string SnowflakeExtension::Version() const {
#ifdef EXT_VERSION_SNOWFLAKE
    return EXT_VERSION_SNOWFLAKE;
#else
    return "v0.0.1";
#endif
}

} // namespace duckdb

extern "C" {

DUCKDB_EXTENSION_API void snowflake_init(duckdb::DatabaseInstance &db) {
    duckdb::DuckDB db_wrapper(db);
    db_wrapper.LoadExtension<duckdb::SnowflakeExtension>();
}

DUCKDB_EXTENSION_API const char *snowflake_version() {
    return duckdb::DuckDB::LibraryVersion();
}
}