// Security.h
// Password hashing and random tokens, written from scratch (no external library).
//  - sha256 / hmacSha256 follow FIPS 180-4 and RFC 2104 and are checked against the official test vectors.
//  - Passwords are never stored: we store PBKDF2-HMAC-SHA256(password, random salt, many rounds).
//    The many rounds make guessing millions of passwords slow if the accounts file ever leaks.
#ifndef PANTRYPAL_SECURITY_H
#define PANTRYPAL_SECURITY_H

#include <string>

// Raw 32-byte digest (not printable). Use toHex() to show it.
std::string sha256(const std::string& data);
std::string hmacSha256(const std::string& key, const std::string& message);
// PBKDF2 with HMAC-SHA256, 32-byte result, returned as 64 hex characters.
std::string pbkdf2Sha256Hex(const std::string& password, const std::string& salt, int iterations);

std::string toHex(const std::string& bytes);
// 'byteCount' random bytes as hex (so the result has 2*byteCount characters). Used for salts and session ids.
std::string randomHex(int byteCount);
// Compares without stopping at the first difference, so timing does not reveal how much of a hash matched.
bool constantTimeEquals(const std::string& a, const std::string& b);

const int PASSWORD_HASH_ROUNDS = 20000;

#endif
