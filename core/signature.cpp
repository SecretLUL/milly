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

OeffentlicherSchluessel oeffentlicherTeil(const GeheimerSchluessel& geheim) {
    OeffentlicherSchluessel o{};
    std::memcpy(o.data(), geheim.data(), OEFFENTLICH_BYTES);
    return o;
}

#ifdef _WIN32

namespace {

constexpr ULONG TEIL = 32; // Bytes je Zahl bei P-256

struct Anbieter {
    BCRYPT_ALG_HANDLE h = nullptr;
    Anbieter() {
        if (BCryptOpenAlgorithmProvider(&h, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) h = nullptr;
    }
    ~Anbieter() {
        if (h) BCryptCloseAlgorithmProvider(h, 0);
    }
};

struct Schluessel {
    BCRYPT_KEY_HANDLE h = nullptr;
    ~Schluessel() {
        if (h) BCryptDestroyKey(h);
    }
};

} // namespace

bool signaturVerfuegbar() {
    return true;
}

bool pruefeSignatur(const std::uint8_t* daten, std::size_t laenge, const std::uint8_t* signatur, std::size_t signaturLaenge,
                    const OeffentlicherSchluessel& oeffentlich) {
    if (!daten || !signatur || signaturLaenge != SIGNATUR_BYTES) return false;
    Anbieter anbieter;
    if (!anbieter.h) return false;
    std::uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + OEFFENTLICH_BYTES];
    BCRYPT_ECCKEY_BLOB kopf{};
    kopf.dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
    kopf.cbKey = TEIL;
    std::memcpy(blob, &kopf, sizeof kopf);
    std::memcpy(blob + sizeof kopf, oeffentlich.data(), OEFFENTLICH_BYTES);
    Schluessel schluessel;
    if (BCryptImportKeyPair(anbieter.h, nullptr, BCRYPT_ECCPUBLIC_BLOB, &schluessel.h, blob, sizeof blob, 0) != 0) return false;
    Sha256Wert summe = sha256(daten, laenge);
    // Die Funktion will veränderbare Zeiger, ändert die Daten aber nicht.
    Signatur kopie{};
    std::memcpy(kopie.data(), signatur, SIGNATUR_BYTES);
    return BCryptVerifySignature(schluessel.h, nullptr, summe.data(), static_cast<ULONG>(summe.size()), kopie.data(),
                                 static_cast<ULONG>(kopie.size()), 0) == 0;
}

bool erzeugeSchluesselpaar(GeheimerSchluessel& geheim) {
    Anbieter anbieter;
    if (!anbieter.h) return false;
    Schluessel schluessel;
    if (BCryptGenerateKeyPair(anbieter.h, &schluessel.h, 256, 0) != 0) return false;
    if (BCryptFinalizeKeyPair(schluessel.h, 0) != 0) return false;
    std::uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + GEHEIM_BYTES];
    ULONG geschrieben = 0;
    if (BCryptExportKey(schluessel.h, nullptr, BCRYPT_ECCPRIVATE_BLOB, blob, sizeof blob, &geschrieben, 0) != 0) return false;
    if (geschrieben != sizeof blob) return false;
    std::memcpy(geheim.data(), blob + sizeof(BCRYPT_ECCKEY_BLOB), GEHEIM_BYTES);
    SecureZeroMemory(blob, sizeof blob);
    return true;
}

bool signiere(const std::uint8_t* daten, std::size_t laenge, const GeheimerSchluessel& geheim, Signatur& signatur) {
    Anbieter anbieter;
    if (!anbieter.h) return false;
    std::uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + GEHEIM_BYTES];
    BCRYPT_ECCKEY_BLOB kopf{};
    kopf.dwMagic = BCRYPT_ECDSA_PRIVATE_P256_MAGIC;
    kopf.cbKey = TEIL;
    std::memcpy(blob, &kopf, sizeof kopf);
    std::memcpy(blob + sizeof kopf, geheim.data(), GEHEIM_BYTES);
    Schluessel schluessel;
    const bool geladen = BCryptImportKeyPair(anbieter.h, nullptr, BCRYPT_ECCPRIVATE_BLOB, &schluessel.h, blob, sizeof blob, 0) == 0;
    SecureZeroMemory(blob, sizeof blob);
    if (!geladen) return false;
    Sha256Wert summe = sha256(daten, laenge);
    ULONG geschrieben = 0;
    if (BCryptSignHash(schluessel.h, nullptr, summe.data(), static_cast<ULONG>(summe.size()), signatur.data(),
                       static_cast<ULONG>(signatur.size()), &geschrieben, 0) != 0) {
        return false;
    }
    return geschrieben == SIGNATUR_BYTES;
}

#else // Linux: nur der Server, er prüft und unterschreibt nichts.

bool signaturVerfuegbar() {
    return false;
}

bool pruefeSignatur(const std::uint8_t*, std::size_t, const std::uint8_t*, std::size_t, const OeffentlicherSchluessel&) {
    return false;
}

bool erzeugeSchluesselpaar(GeheimerSchluessel&) {
    return false;
}

bool signiere(const std::uint8_t*, std::size_t, const GeheimerSchluessel&, Signatur&) {
    return false;
}

#endif

} // namespace milly
