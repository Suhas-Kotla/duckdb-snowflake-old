#pragma once

#include "duckdb.hpp"

namespace duckdb {

void RegisterSnowflakeScanFunction(DatabaseInstance &db);
void RegisterSnowflakeConnectionFunctions(DatabaseInstance &db);

} // namespace duckdb