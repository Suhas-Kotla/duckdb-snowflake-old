#include "include/snowflake_jwt.hpp"
#include "yyjson.hpp"
#include <openssl/pem.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <openssl/sha.h>
#include <openssl/bio.h>
#include <openssl/buffer.h>
#include <sstream>
#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>
#include <iostream>

namespace duckdb {

using namespace duckdb_yyjson;

// Callback function for OpenSSL password prompt
int SnowflakeJWT::PasswordCallback(char *buf, int size, int rwflag, void *userdata) {
    if (!userdata) {
        return 0;
    }
    
    std::string *pass = static_cast<std::string*>(userdata);
    if (pass->empty()) {
        return 0;
    }
    
    int len = pass->length();
    if (len > size - 1) {
        len = size - 1;
    }
    
    memcpy(buf, pass->c_str(), len);
    buf[len] = '\0';
    
    return len;
}

std::string SnowflakeJWT::ExtractAccountName(const std::string &account_identifier) {
    // Extract account name from full identifier
    // e.g., "myaccount.us-east-1" -> "MYACCOUNT"
    size_t dot_pos = account_identifier.find('.');
    std::string account = (dot_pos != std::string::npos) 
        ? account_identifier.substr(0, dot_pos) 
        : account_identifier;
    
    // Convert to uppercase
    std::transform(account.begin(), account.end(), account.begin(), ::toupper);
    return account;
}

std::string SnowflakeJWT::Base64UrlEncode(const unsigned char *data, size_t len) {
    // Use OpenSSL for base64 encoding
    BIO *bio = BIO_new(BIO_s_mem());
    BIO *b64 = BIO_new(BIO_f_base64());
    BIO_set_flags(b64, BIO_FLAGS_BASE64_NO_NL);
    bio = BIO_push(b64, bio);
    
    BIO_write(bio, data, len);
    BIO_flush(bio);
    
    BUF_MEM *bufferPtr;
    BIO_get_mem_ptr(bio, &bufferPtr);
    
    std::string encoded(bufferPtr->data, bufferPtr->length);
    BIO_free_all(bio);
    
    // Convert to base64url: replace + with -, / with _, remove padding
    std::replace(encoded.begin(), encoded.end(), '+', '-');
    std::replace(encoded.begin(), encoded.end(), '/', '_');
    
    // Remove padding
    size_t padding_pos = encoded.find('=');
    if (padding_pos != std::string::npos) {
        encoded.erase(padding_pos);
    }
    
    return encoded;
}

std::string SnowflakeJWT::CalculatePublicKeyFingerprint(const std::string &private_key_pem,
                                                       const std::string &private_key_pass) {
    // Create a BIO from the PEM string
    BIO *bio = BIO_new_mem_buf(private_key_pem.c_str(), -1);
    if (!bio) {
        throw IOException("Failed to create BIO for private key");
    }
    
    // Read the private key (with password if provided)
    EVP_PKEY *pkey = nullptr;
    if (!private_key_pass.empty()) {
        // Use password callback for encrypted keys
        pkey = PEM_read_bio_PrivateKey(bio, nullptr, PasswordCallback, 
                                      const_cast<void*>(static_cast<const void*>(&private_key_pass)));
    } else {
        // No password
        pkey = PEM_read_bio_PrivateKey(bio, nullptr, nullptr, nullptr);
    }
    BIO_free(bio);
    
    if (!pkey) {
        throw IOException("Failed to parse private key");
    }
    
    // Extract public key in DER format for fingerprint
    bio = BIO_new(BIO_s_mem());
    if (i2d_PUBKEY_bio(bio, pkey) != 1) {
        BIO_free(bio);
        EVP_PKEY_free(pkey);
        throw IOException("Failed to extract public key in DER format");
    }
    
    // Get the public key DER data
    char *pubkey_der;
    long pubkey_len = BIO_get_mem_data(bio, &pubkey_der);
    
    // Calculate SHA256 of the DER-encoded public key
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(pubkey_der), 
           pubkey_len, hash);
    
    BIO_free(bio);
    EVP_PKEY_free(pkey);
    
    // Convert to base64
    return Base64UrlEncode(hash, SHA256_DIGEST_LENGTH);
}

std::string SnowflakeJWT::SignRS256(const std::string &data, const std::string &private_key_pem,
                                  const std::string &private_key_pass) {
    // Create a BIO from the PEM string
    BIO *bio = BIO_new_mem_buf(private_key_pem.c_str(), -1);
    if (!bio) {
        throw IOException("Failed to create BIO for private key");
    }
    
    // Read the private key (with password if provided)
    EVP_PKEY *pkey = nullptr;
    if (!private_key_pass.empty()) {
        // Use password callback for encrypted keys
        pkey = PEM_read_bio_PrivateKey(bio, nullptr, PasswordCallback, 
                                      const_cast<void*>(static_cast<const void*>(&private_key_pass)));
    } else {
        // No password
        pkey = PEM_read_bio_PrivateKey(bio, nullptr, nullptr, nullptr);
    }
    BIO_free(bio);
    
    if (!pkey) {
        throw IOException("Failed to parse private key for signing");
    }
    
    // Create signing context
    EVP_MD_CTX *mdctx = EVP_MD_CTX_new();
    if (!mdctx) {
        EVP_PKEY_free(pkey);
        throw IOException("Failed to create signing context");
    }
    
    // Initialize signing operation
    if (EVP_DigestSignInit(mdctx, nullptr, EVP_sha256(), nullptr, pkey) != 1) {
        EVP_MD_CTX_free(mdctx);
        EVP_PKEY_free(pkey);
        throw IOException("Failed to initialize signing");
    }
    
    // Update with data to sign
    if (EVP_DigestSignUpdate(mdctx, data.c_str(), data.length()) != 1) {
        EVP_MD_CTX_free(mdctx);
        EVP_PKEY_free(pkey);
        throw IOException("Failed to update signing data");
    }
    
    // Determine buffer length
    size_t sig_len;
    if (EVP_DigestSignFinal(mdctx, nullptr, &sig_len) != 1) {
        EVP_MD_CTX_free(mdctx);
        EVP_PKEY_free(pkey);
        throw IOException("Failed to get signature length");
    }
    
    // Allocate buffer and sign
    std::vector<unsigned char> signature(sig_len);
    if (EVP_DigestSignFinal(mdctx, signature.data(), &sig_len) != 1) {
        EVP_MD_CTX_free(mdctx);
        EVP_PKEY_free(pkey);
        throw IOException("Failed to sign data");
    }
    
    // Clean up
    EVP_MD_CTX_free(mdctx);
    EVP_PKEY_free(pkey);
    
    // Resize to actual signature length
    signature.resize(sig_len);
    
    return Base64UrlEncode(signature.data(), sig_len);
}

std::string SnowflakeJWT::GenerateToken(const std::string &account_identifier,
                                       const std::string &username,
                                       const std::string &private_key_pem,
                                       const std::string &private_key_pass,
                                       int validity_seconds) {
    // Extract account name and convert to uppercase
    std::string account_upper = ExtractAccountName(account_identifier);
    
    // Calculate public key fingerprint
    std::string fingerprint = CalculatePublicKeyFingerprint(private_key_pem, private_key_pass);
    
    // Debug output
    std::cout << "DEBUG JWT: Account: " << account_upper << std::endl;
    std::cout << "DEBUG JWT: Username: " << username << std::endl;
    std::cout << "DEBUG JWT: Fingerprint: " << fingerprint << std::endl;
    
    // Get current time
    auto now = std::chrono::system_clock::now();
    auto iat = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    auto exp = iat + validity_seconds;
    
    // Create JWT header
    yyjson_mut_doc *header_doc = yyjson_mut_doc_new(nullptr);
    yyjson_mut_val *header_root = yyjson_mut_obj(header_doc);
    yyjson_mut_doc_set_root(header_doc, header_root);
    
    yyjson_mut_obj_add_str(header_doc, header_root, "alg", "RS256");
    yyjson_mut_obj_add_str(header_doc, header_root, "typ", "JWT");
    
    const char *header_json = yyjson_mut_write(header_doc, 0, nullptr);
    std::string header_b64 = Base64UrlEncode(
        reinterpret_cast<const unsigned char*>(header_json), strlen(header_json));
    
    free((void*)header_json);
    yyjson_mut_doc_free(header_doc);
    
    // Create JWT payload
    yyjson_mut_doc *payload_doc = yyjson_mut_doc_new(nullptr);
    yyjson_mut_val *payload_root = yyjson_mut_obj(payload_doc);
    yyjson_mut_doc_set_root(payload_doc, payload_root);
    
    // Convert username to uppercase too
    std::string username_upper = username;
    std::transform(username_upper.begin(), username_upper.end(), username_upper.begin(), ::toupper);
    
    // Create issuer: ACCOUNT.USERNAME.FINGERPRINT
    std::string issuer = account_upper + "." + username_upper + "." + fingerprint;
    std::string subject = account_upper + "." + username_upper;
    
    yyjson_mut_obj_add_str(payload_doc, payload_root, "iss", issuer.c_str());
    yyjson_mut_obj_add_str(payload_doc, payload_root, "sub", subject.c_str());
    yyjson_mut_obj_add_int(payload_doc, payload_root, "iat", iat);
    yyjson_mut_obj_add_int(payload_doc, payload_root, "exp", exp);
    
    const char *payload_json = yyjson_mut_write(payload_doc, 0, nullptr);
    std::string payload_b64 = Base64UrlEncode(
        reinterpret_cast<const unsigned char*>(payload_json), strlen(payload_json));
    
    free((void*)payload_json);
    yyjson_mut_doc_free(payload_doc);
    
    // Create signature
    std::string data_to_sign = header_b64 + "." + payload_b64;
    std::string signature = SignRS256(data_to_sign, private_key_pem, private_key_pass);
    
    // Combine to create JWT
    std::string jwt = data_to_sign + "." + signature;
    
    // Debug: print JWT parts
    std::cout << "DEBUG JWT: Issuer: " << issuer << std::endl;
    std::cout << "DEBUG JWT: Subject: " << subject << std::endl;
    std::cout << "DEBUG JWT: IAT: " << iat << ", EXP: " << exp << std::endl;
    
    return jwt;
}

} // namespace duckdb