#pragma once

#include <string>
#include <chrono>
#include "duckdb/common/exception.hpp"

namespace duckdb {

class SnowflakeJWT {
public:
    // Generate a JWT token for Snowflake authentication
    // Parameters:
    //   account_identifier: Full account name (e.g., "myaccount.us-east-1")
    //   username: Snowflake username
    //   private_key_pem: RSA private key in PEM format
    //   private_key_pass: Password for encrypted private key (optional)
    //   validity_seconds: Token validity duration (default: 60 seconds)
    static std::string GenerateToken(const std::string &account_identifier,
                                   const std::string &username,
                                   const std::string &private_key_pem,
                                   const std::string &private_key_pass = "",
                                   int validity_seconds = 60);
    
    // Extract the account name from full identifier (removes region/cloud info)
    static std::string ExtractAccountName(const std::string &account_identifier);
    
    // Calculate SHA256 fingerprint of public key for JWT issuer field
    static std::string CalculatePublicKeyFingerprint(const std::string &private_key_pem,
                                                    const std::string &private_key_pass = "");

private:
    // Base64 URL encode (no padding, URL-safe characters)
    static std::string Base64UrlEncode(const unsigned char *data, size_t len);
    
    // Sign data with RSA SHA256
    static std::string SignRS256(const std::string &data, 
                                const std::string &private_key_pem,
                                const std::string &private_key_pass = "");
    
    // Callback function for OpenSSL password prompt
    static int PasswordCallback(char *buf, int size, int rwflag, void *userdata);
};

} // namespace duckdb