#include "core/sha256.h"

#include <cstring>
#include <fstream>

namespace milly {

namespace {

constexpr std::uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

inline std::uint32_t dreheRechts(std::uint32_t x, int n) {
    return (x >> n) | (x << (32 - n));
}

} // namespace

Sha256::Sha256() {
    h_[0] = 0x6a09e667;
    h_[1] = 0xbb67ae85;
    h_[2] = 0x3c6ef372;
    h_[3] = 0xa54ff53a;
    h_[4] = 0x510e527f;
    h_[5] = 0x9b05688c;
    h_[6] = 0x1f83d9ab;
    h_[7] = 0x5be0cd19;
}

void Sha256::block(const std::uint8_t* b) {
    std::uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = (static_cast<std::uint32_t>(b[4 * i]) << 24) | (static_cast<std::uint32_t>(b[4 * i + 1]) << 16) |
               (static_cast<std::uint32_t>(b[4 * i + 2]) << 8) | static_cast<std::uint32_t>(b[4 * i + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        const std::uint32_t s0 = dreheRechts(w[i - 15], 7) ^ dreheRechts(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const std::uint32_t s1 = dreheRechts(w[i - 2], 17) ^ dreheRechts(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    std::uint32_t a = h_[0], bb = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
    for (int i = 0; i < 64; ++i) {
        const std::uint32_t s1 = dreheRechts(e, 6) ^ dreheRechts(e, 11) ^ dreheRechts(e, 25);
        const std::uint32_t wahl = (e & f) ^ (~e & g);
        const std::uint32_t t1 = h + s1 + wahl + K[i] + w[i];
        const std::uint32_t s0 = dreheRechts(a, 2) ^ dreheRechts(a, 13) ^ dreheRechts(a, 22);
        const std::uint32_t mehrheit = (a & bb) ^ (a & c) ^ (bb & c);
        const std::uint32_t t2 = s0 + mehrheit;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = bb;
        bb = a;
        a = t1 + t2;
    }
    h_[0] += a;
    h_[1] += bb;
    h_[2] += c;
    h_[3] += d;
    h_[4] += e;
    h_[5] += f;
    h_[6] += g;
    h_[7] += h;
}

void Sha256::fuege(const void* daten, std::size_t laenge) {
    const auto* p = static_cast<const std::uint8_t*>(daten);
    gesamt_ += laenge;
    if (imPuffer_ > 0) {
        const std::size_t frei = 64 - imPuffer_;
        const std::size_t n = laenge < frei ? laenge : frei;
        std::memcpy(puffer_ + imPuffer_, p, n);
        imPuffer_ += n;
        p += n;
        laenge -= n;
        if (imPuffer_ < 64) return;
        block(puffer_);
        imPuffer_ = 0;
    }
    while (laenge >= 64) {
        block(p);
        p += 64;
        laenge -= 64;
    }
    if (laenge > 0) {
        std::memcpy(puffer_, p, laenge);
        imPuffer_ = laenge;
    }
}

Sha256Wert Sha256::ende() {
    const std::uint64_t bits = gesamt_ * 8;
    const std::uint8_t eins = 0x80;
    fuege(&eins, 1);
    const std::uint8_t null[64] = {};
    const std::size_t fuellung = imPuffer_ <= 56 ? 56 - imPuffer_ : 120 - imPuffer_;
    fuege(null, fuellung);
    std::uint8_t laenge[8];
    for (int i = 0; i < 8; ++i) laenge[i] = static_cast<std::uint8_t>(bits >> (56 - 8 * i));
    fuege(laenge, 8);
    Sha256Wert wert{};
    for (int i = 0; i < 8; ++i) {
        wert[static_cast<std::size_t>(4 * i)] = static_cast<std::uint8_t>(h_[i] >> 24);
        wert[static_cast<std::size_t>(4 * i + 1)] = static_cast<std::uint8_t>(h_[i] >> 16);
        wert[static_cast<std::size_t>(4 * i + 2)] = static_cast<std::uint8_t>(h_[i] >> 8);
        wert[static_cast<std::size_t>(4 * i + 3)] = static_cast<std::uint8_t>(h_[i]);
    }
    return wert;
}

Sha256Wert sha256(const void* daten, std::size_t laenge) {
    Sha256 s;
    s.fuege(daten, laenge);
    return s.ende();
}

bool sha256Datei(const std::string& pfad, Sha256Wert& wert, std::uint64_t* groesse) {
    std::ifstream datei(pfad, std::ios::binary);
    if (!datei) return false;
    Sha256 s;
    std::vector<char> puffer(256 * 1024);
    std::uint64_t gesamt = 0;
    for (;;) {
        datei.read(puffer.data(), static_cast<std::streamsize>(puffer.size()));
        const std::size_t n = static_cast<std::size_t>(datei.gcount());
        if (n > 0) {
            s.fuege(puffer.data(), n);
            gesamt += n;
        }
        if (n < puffer.size()) break;
    }
    if (datei.bad()) return false;
    wert = s.ende();
    if (groesse) *groesse = gesamt;
    return true;
}

std::string alsHex(const std::uint8_t* daten, std::size_t laenge) {
    static const char ZIFFERN[] = "0123456789abcdef";
    std::string text;
    text.reserve(laenge * 2);
    for (std::size_t i = 0; i < laenge; ++i) {
        text += ZIFFERN[daten[i] >> 4];
        text += ZIFFERN[daten[i] & 15];
    }
    return text;
}

bool ausHex(const std::string& text, std::uint8_t* ziel, std::size_t laenge) {
    if (text.size() != laenge * 2) return false;
    auto wert = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < laenge; ++i) {
        const int hoch = wert(text[2 * i]);
        const int tief = wert(text[2 * i + 1]);
        if (hoch < 0 || tief < 0) return false;
        ziel[i] = static_cast<std::uint8_t>(hoch * 16 + tief);
    }
    return true;
}

} // namespace milly
