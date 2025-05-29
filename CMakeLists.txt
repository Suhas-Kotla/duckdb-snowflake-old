cmake_minimum_required(VERSION 3.5)

# Set extension name here
set(TARGET_NAME snowflake)

# Find required libraries for custom Snowflake connection
# CURL is usually available system-wide
find_package(CURL QUIET)
if(NOT CURL_FOUND)
    # Try to find curl manually
    find_path(CURL_INCLUDE_DIR curl/curl.h
        PATHS /usr/include /usr/local/include
    )
    find_library(CURL_LIBRARY NAMES curl
        PATHS /usr/lib /usr/local/lib /usr/lib/x86_64-linux-gnu
    )
    if(CURL_INCLUDE_DIR AND CURL_LIBRARY)
        set(CURL_FOUND TRUE)
        set(CURL_LIBRARIES ${CURL_LIBRARY})
        set(CURL_INCLUDE_DIRS ${CURL_INCLUDE_DIR})
    endif()
endif()

# Find OpenSSL for JWT support
find_package(OpenSSL QUIET)
if(NOT OPENSSL_FOUND)
    # Try to find OpenSSL manually
    find_path(OPENSSL_INCLUDE_DIR openssl/ssl.h
        PATHS /usr/include /usr/local/include
    )
    find_library(OPENSSL_SSL_LIBRARY NAMES ssl
        PATHS /usr/lib /usr/local/lib /usr/lib/x86_64-linux-gnu
    )
    find_library(OPENSSL_CRYPTO_LIBRARY NAMES crypto
        PATHS /usr/lib /usr/local/lib /usr/lib/x86_64-linux-gnu
    )
    if(OPENSSL_INCLUDE_DIR AND OPENSSL_SSL_LIBRARY AND OPENSSL_CRYPTO_LIBRARY)
        set(OPENSSL_FOUND TRUE)
        set(OPENSSL_LIBRARIES ${OPENSSL_SSL_LIBRARY} ${OPENSSL_CRYPTO_LIBRARY})
        set(OPENSSL_INCLUDE_DIRS ${OPENSSL_INCLUDE_DIR})
    endif()
endif()

set(EXTENSION_NAME ${TARGET_NAME}_extension)
set(LOADABLE_EXTENSION_NAME ${TARGET_NAME}_loadable_extension)

project(${TARGET_NAME})
include_directories(src/include)

set(EXTENSION_SOURCES 
    src/snowflake_extension.cpp
    src/snowflake_functions.cpp
    src/snowflake_mock.cpp
    src/snowflake_connection.cpp
    src/snowflake_type_mapper.cpp
    src/snowflake_table_reader.cpp
    src/snowflake_jwt.cpp
)

build_static_extension(${TARGET_NAME} ${EXTENSION_SOURCES})
build_loadable_extension(${TARGET_NAME} " " ${EXTENSION_SOURCES})

# Link required libraries
if(CURL_FOUND)
    message(STATUS "CURL found: ${CURL_LIBRARIES}")
    target_include_directories(${EXTENSION_NAME} PRIVATE ${CURL_INCLUDE_DIRS})
    target_include_directories(${LOADABLE_EXTENSION_NAME} PRIVATE ${CURL_INCLUDE_DIRS})
    target_link_libraries(${EXTENSION_NAME} ${CURL_LIBRARIES})
    target_link_libraries(${LOADABLE_EXTENSION_NAME} ${CURL_LIBRARIES})
    target_compile_definitions(${EXTENSION_NAME} PRIVATE DUCKDB_BUILD_LOADABLE_EXTENSION)
    target_compile_definitions(${LOADABLE_EXTENSION_NAME} PRIVATE DUCKDB_BUILD_LOADABLE_EXTENSION)
else()
    message(WARNING "CURL not found. Snowflake connection features will be limited.")
endif()

if(OPENSSL_FOUND)
    message(STATUS "OpenSSL found: ${OPENSSL_LIBRARIES}")
    target_include_directories(${EXTENSION_NAME} PRIVATE ${OPENSSL_INCLUDE_DIRS})
    target_include_directories(${LOADABLE_EXTENSION_NAME} PRIVATE ${OPENSSL_INCLUDE_DIRS})
    target_link_libraries(${EXTENSION_NAME} ${OPENSSL_LIBRARIES})
    target_link_libraries(${LOADABLE_EXTENSION_NAME} ${OPENSSL_LIBRARIES})
else()
    message(WARNING "OpenSSL not found. JWT authentication will not be available.")
endif()

install(
  TARGETS ${EXTENSION_NAME}
  EXPORT "${DUCKDB_EXPORT_SET}"
  LIBRARY DESTINATION "${INSTALL_LIB_DIR}"
  ARCHIVE DESTINATION "${INSTALL_LIB_DIR}")

# Add tests if building tests is enabled
if(BUILD_TESTS)
    add_subdirectory(test/cpp)
endif()