// Digital signature for the self-updater.
//
// Method: ECDSA with curve P-256 over the SHA-256 digest. Computed using
// Windows built-in CNG (bcrypt.dll) with no extra library. The secret key
// resides only on the owner's PC (outside the repo); the game embeds only
// the public key to verify signatures.
//
// On Linux (co-op server) this is unavailable: the server only relays update
// files, verification happens in the game client.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace milly {

inline constexpr std::size_t SIGNATURE_BYTES = 64;   // r and s, 32 bytes each
inline constexpr std::size_t PUBLIC_KEY_BYTES = 64;  // X and Y of public key
inline constexpr std::size_t SECRET_KEY_BYTES = 96;  // X, Y, and secret scalar

using Signature = std::array<std::uint8_t, SIGNATURE_BYTES>;
using PublicKey = std::array<std::uint8_t, PUBLIC_KEY_BYTES>;
using SecretKey = std::array<std::uint8_t, SECRET_KEY_BYTES>;

// Can this binary verify signatures? (Windows: yes, Linux: no)
bool signatureAvailable();

// Does the signature match these bytes and this public key?
bool verifySignature(const std::uint8_t* data, std::size_t length, const std::uint8_t* signature, std::size_t signatureLength,
                     const PublicKey& publicKey);

// For publishing (owner PC) and tests only:
bool generateKeypair(SecretKey& secretKey);
bool signMessage(const std::uint8_t* data, std::size_t length, const SecretKey& secretKey, Signature& signature);
// Public portion of a secret key (its first 64 bytes).
PublicKey publicKeyFromSecret(const SecretKey& secretKey);

} // namespace milly
