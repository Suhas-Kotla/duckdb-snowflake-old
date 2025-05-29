# DuckDB Snowflake Extension Development Plan

## Overview
This plan outlines the development of a DuckDB extension that enables reading data directly from Snowflake databases, similar to how the PostgreSQL scanner extension works.

## Architecture Design

### Core Components

1. **Snowflake Connection Manager**
   - Handle authentication (key-pair)
   - Manage Snowflake sessions and warehouses
   - Connection pooling for efficiency

2. **Snowflake Scanner Function**
   - Table function: `snowflake_scan(connection, schema, table, filters)`
   - Support for lazy evaluation and pushdown

3. **Data Type Mapper**
   - Map Snowflake types to DuckDB types
   - Handle special types (VARIANT, GEOGRAPHY, etc.)

4. **Query Engine Integration**
   - Filter pushdown to reduce data transfer
   - Column pruning for efficiency
   - Potential aggregate pushdown

## Implementation Phases

### Phase 1: Basic Connectivity (Week 1-2)
- Set up Snowflake C++ driver integration
- Implement basic authentication
- Create connection management system
- Simple table reading without optimization

### Phase 2: Core Functionality (Week 3-4)
- Implement `snowflake_scan` table function
- Add data type mapping
- Support basic SELECT queries
- Handle NULL values correctly

### Phase 3: Performance Optimization (Week 5-6)
- Implement filter pushdown
- Add column pruning
- Optimize data transfer batching
- Add connection pooling

### Phase 4: Advanced Features (Week 7-8)
- Support for Snowflake stages
- Warehouse selection
- Query result caching
- Parallel data transfer

### Phase 5: Testing & Documentation (Week 9-10)
- Comprehensive test suite
- Performance benchmarks
- User documentation
- Example notebooks

## Technical Details

### Dependencies
```cmake
# Required libraries
- Snowflake C++ Driver (snowflake-client-c++)
- OpenSSL (for secure connections)
- libcurl (for HTTP communication)
- Arrow (for efficient data transfer)
```

### API Design
```sql
-- Basic usage
SELECT * FROM snowflake_scan('account.snowflakecomputing.com', 
                            'username', 'password',
                            'database', 'schema', 'table');

-- With connection string
SELECT * FROM snowflake_scan('snowflake://user:pass@account/database/schema/table');

-- With filter pushdown
SELECT col1, col2 
FROM snowflake_scan('connection_string', 'table')
WHERE col1 > 100;
```

### Connection Management
```cpp
class SnowflakeConnection {
    // Connection parameters
    std::string account;
    std::string user;
    std::string password;
    std::string warehouse;
    std::string database;
    std::string schema;
    
    // Connection state
    std::shared_ptr<SnowflakeClient> client;
    ConnectionPool pool;
};
```

### Data Transfer Strategy
1. Use Arrow format for efficient columnar transfer
2. Implement batching (configurable batch size)
3. Support streaming for large result sets
4. Compress data during transfer

## Security Considerations
- Secure credential storage
- Support for key-pair authentication
- OAuth token refresh handling
- Connection encryption

## Performance Goals
- Minimize data transfer through pushdown
- Achieve >100MB/s transfer rates
- Support parallel scanning
- Efficient memory usage

## Testing Strategy
1. Unit tests for each component
2. Integration tests with mock Snowflake
3. Performance benchmarks
4. Real Snowflake testing (requires account)

## Future Enhancements
- Write support (INSERT/UPDATE)
- Support for Snowflake UDFs
- Materialized view support
- Time travel queries
- Data sharing support

## Success Metrics
- Query performance comparable to native Snowflake
- Support for 90% of common Snowflake data types
- Stable connection handling
- Clear error messages
- Comprehensive documentation