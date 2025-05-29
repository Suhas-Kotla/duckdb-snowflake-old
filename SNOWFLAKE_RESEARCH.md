# Snowflake DuckDB Extension - Technical Research

## Snowflake Connectivity Analysis

### Official Snowflake C/C++ Client Library
The primary option is `libsnowflakeclient` - Snowflake's official C/C++ connector.

**Key Features:**
- Native C/C++ implementation
- Arrow format support for 5-10x performance improvement
- Multiple authentication methods
- Connection pooling capabilities
- Prepared statement support

**Repository:** https://github.com/snowflakedb/libsnowflakeclient

### Authentication Methods

1. **Key Pair Authentication (Recommended for Production)**
   - Uses 2048-bit RSA keys minimum
   - JWT tokens with 60-minute validity
   - Most secure for machine-to-machine communication

2. **OAuth 2.0**
   - Standard OAuth flow
   - Client Credentials for service accounts
   - Supports token refresh

3. **Username/Password**
   - Simple but less secure
   - Good for development/testing

### Data Transfer Architecture

1. **Arrow Format (Preferred)**
   - Columnar data format
   - 5-10x performance improvement
   - Zero-copy potential with DuckDB
   - Native support in libsnowflakeclient

2. **REST API**
   - JSON/CSV formats
   - Higher overhead
   - Good for metadata operations

3. **Streaming**
   - For large result sets
   - Configurable chunk sizes
   - Memory-efficient

### Dependencies and Build Requirements

```cmake
# Core dependencies
- gcc/g++ 8.3 or higher
- CMake 3.14+
- Boost libraries
- Apache Arrow
- OpenSSL
- libcurl

# Build flags
-DBUILD_SHARED_LIBS=OFF  # Static linking preferred
-DENABLE_ARROW=ON        # Enable Arrow support
```

## DuckDB Extension Architecture

### Table Function Pattern

```cpp
class SnowflakeScanner : public TableFunction {
    // Core components:
    // 1. Bind - Validate connection and table
    // 2. Init - Setup connection and query
    // 3. Scan - Fetch data in chunks
    // 4. Cleanup - Release resources
};
```

### Reference Implementation Analysis

**PostgreSQL Scanner Pattern:**
```cpp
// Key insights from postgres_scanner:
- Uses connection caching
- Implements filter/projection pushdown
- Binary protocol for efficiency
- Handles type mapping elegantly
- Supports transactions
```

**SQLite Scanner Pattern:**
```cpp
// Key insights from sqlite_scanner:
- Direct file access when possible
- Transparent database attachment
- Efficient schema discovery
- Minimal overhead design
```

### Data Transfer Strategy

1. **Zero-Copy with Arrow**
   ```cpp
   // Snowflake returns Arrow batches
   // DuckDB can consume Arrow directly
   // Minimal memory overhead
   ```

2. **Pushdown Optimization**
   ```cpp
   // Push filters to Snowflake
   SELECT * FROM snowflake_scan(...) WHERE col > 100
   // Becomes: SELECT * FROM table WHERE col > 100 (in Snowflake)
   ```

3. **Parallel Scanning**
   ```cpp
   // Leverage DuckDB's parallel execution
   // Multiple connections to Snowflake
   // Partition large tables
   ```

## Implementation Recommendations

### Phase 1: MVP Implementation
1. Use libsnowflakeclient with static linking
2. Implement basic authentication (user/pass initially)
3. Simple table scanning without optimization
4. Focus on correctness over performance

### Phase 2: Performance
1. Enable Arrow format
2. Implement filter pushdown
3. Add connection pooling
4. Optimize type mapping

### Phase 3: Production Features
1. Key pair authentication
2. Comprehensive error handling
3. Query cancellation
4. Resource limits

### Critical Design Decisions

1. **Connection Management**
   - Pool connections per Snowflake account
   - Lazy connection establishment
   - Automatic retry with backoff

2. **Memory Management**
   - Stream large results
   - Configure result set size limits
   - Use Arrow's memory pool

3. **Error Handling**
   - Map Snowflake errors to DuckDB errors
   - Provide clear error messages
   - Handle network failures gracefully

4. **Security**
   - Never log credentials
   - Support secure credential storage
   - Validate all inputs

## Next Steps

1. Set up development environment with libsnowflakeclient
2. Create minimal connection test
3. Implement basic table function
4. Add Arrow support
5. Implement optimizations