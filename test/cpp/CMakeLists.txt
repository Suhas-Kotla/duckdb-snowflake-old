# CMakeLists.txt for Snowflake extension C++ tests

# Find Google Test
find_package(GTest)

if(GTest_FOUND)
    # Add test executable
    add_executable(snowflake_connection_test
        test_snowflake_connection.cpp
    )

    # Link with necessary libraries
    target_link_libraries(snowflake_connection_test
        ${EXTENSION_NAME}
        duckdb
        GTest::GTest
        GTest::Main
        pthread
    )

    # Include directories
    target_include_directories(snowflake_connection_test PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/include
    )

    # Add test
    add_test(NAME snowflake_connection_test COMMAND snowflake_connection_test)
    
    # Set test properties
    set_tests_properties(snowflake_connection_test PROPERTIES
        TIMEOUT 60
        ENVIRONMENT "DUCKDB_EXTENSION_PATH=${CMAKE_BINARY_DIR}"
    )
else()
    message(WARNING "Google Test not found. C++ unit tests will not be built.")
endif()