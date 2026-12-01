#include "core/signature.h"

#include "core/sha256.h"

#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <bcrypt.h>
#endif

namespace milly {

PublicKey publicKeyFromSecret(const SecretKey& secretKey) {
    PublicKey pub{};
    std::memcpy(pub.data(), secretKey.data(), PUBLIC_KEY_BYTES);
    return pub;
}

#ifdef _WIN32

namespace {

constexpr ULONG PART_SIZE = 32; // bytes per coordinate for P-256

struct AlgProvider {
    BCRYPT_ALG_HANDLE h = nullptr;
    AlgProvider() {
        if (BCryptOpenAlgorithmProvider(&h, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) h = nullptr;
    }
    ~AlgProvider() {
        if (h) BCryptCloseAlgorithmProvider(h, 0);
    }
};

struct KeyHandle {
    BCRYPT_KEY_HANDLE h = nullptr;
    ~KeyHandle() {
        if (h) BCryptDestroyKey(h);
    }
};

} // namespace

bool signatureAvailable() {
    return true;
}

bool verifySignature(const std::uint8_t* data, std::size_t length, const std::uint8_t* signature, std::size_t signatureLength,
                     const PublicKey& publicKey) {
    if (!data || !signature || signatureLength != SIGNATURE_BYTES) return false;
    AlgProvider provider;
    if (!provider.h) return false;
    std::uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + PUBLIC_KEY_BYTES];
    BCRYPT_ECCKEY_BLOB header{};
    header.dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
    header.cbKey = PART_SIZE;
    std::memcpy(blob, &header, sizeof header);
    std::memcpy(blob + sizeof header, publicKey.data(), PUBLIC_KEY_BYTES);
    KeyHandle key;
    if (BCryptImportKeyPair(provider.h, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key.h, blob, sizeof blob, 0) != 0) return false;
    Sha256Digest digest = sha256(data, length);
    // API takes non-const pointer, but does not modify the data.
    Signature copy{};
    std::memcpy(copy.data(), signature, SIGNATURE_BYTES);
    return BCryptVerifySignature(key.h, nullptr, digest.data(), static_cast<ULONG>(digest.size()), copy.data(),
                                 static_cast<ULONG>(copy.size()), 0) == 0;
}

bool generateKeypair(SecretKey& secretKey) {
    AlgProvider provider;
    if (!provider.h) return false;
    KeyHandle key;
    if (BCryptGenerateKeyPair(provider.h, &key.h, 256, 0) != 0) return false;
    if (BCryptFinalizeKeyPair(key.h, 0) != 0) return false;
    std::uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + SECRET_KEY_BYTES];
    ULONG written = 0;
    if (BCryptExportKey(key.h, nullptr, BCRYPT_ECCPRIVATE_BLOB, blob, sizeof blob, &written, 0) != 0) return false;
    if (written != sizeof blob) return false;
    std::memcpy(secretKey.data(), blob + sizeof(BCRYPT_ECCKEY_BLOB), SECRET_KEY_BYTES);
    SecureZeroMemory(blob, sizeof blob);
    return true;
}

bool signMessage(const std::uint8_t* data, std::size_t length, const SecretKey& secretKey, Signature& signature) {
    AlgProvider provider;
    if (!provider.h) return false;
    std::uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + SECRET_KEY_BYTES];
    BCRYPT_ECCKEY_BLOB header{};
    header.dwMagic = BCRYPT_ECDSA_PRIVATE_P256_MAGIC;
    header.cbKey = PART_SIZE;
    std::memcpy(blob, &header, sizeof header);
    std::memcpy(blob + sizeof header, secretKey.data(), SECRET_KEY_BYTES);
    KeyHandle key;
    const bool loaded = BCryptImportKeyPair(provider.h, nullptr, BCRYPT_ECCPRIVATE_BLOB, &key.h, blob, sizeof blob, 0) == 0;
    SecureZeroMemory(blob, sizeof blob);
    if (!loaded) return false;
    Sha256Digest digest = sha256(data, length);
    ULONG written = 0;
    if (BCryptSignHash(key.h, nullptr, digest.data(), static_cast<ULONG>(digest.size()), signature.data(),
                       static_cast<ULONG>(signature.size()), &written, 0) != 0) {
        return false;
    }
    return written == SIGNATURE_BYTES;
}

#else // Linux: server only, does not verify or sign.

bool signatureAvailable() {
    return false;
}

bool verifySignature(const std::uint8_t*, std::size_t, const std::uint8_t*, std::size_t, const PublicKey&) {
    return false;
}

bool generateKeypair(SecretKey&) {
    return false;
}

bool signMessage(const std::uint8_t*, std::size_t, const SecretKey&, Signature&) {
    return false;
}

#endif

} // namespace milly
