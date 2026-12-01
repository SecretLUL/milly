// Binär-Schreiber und -Leser für die Netz-Pakete (aus core/net.cpp herausgezogen, Grundgerüst 29.11.2026).
// So können die Feature-Gruppen (Feld-Ausrüstung, Killserien) ihre eigenen Snapshot-Blöcke in ihren eigenen Dateien
// packen und entpacken (core/game_field_new.cpp, spiel_ks_*.cpp), ohne net.cpp anzufassen.
// x64 Windows & Linux sind beide Little-Endian; alle Leser prüfen Längen und Grenzen.
#pragma once

#include "core/math.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace milly::netzbytes {

inline constexpr float NETZ_PI = 3.14159265358979323846f;

inline std::int16_t packeWinkel16(float rad) {
    float w = std::fmod(rad + NETZ_PI, 2.0f * NETZ_PI);
    if (w < 0.0f) w += 2.0f * NETZ_PI;
    w -= NETZ_PI;
    return static_cast<std::int16_t>(std::clamp(std::lround((w / NETZ_PI) * 32767.0f), -32767l, 32767l));
}

inline float entpackeWinkel16(std::int16_t v) {
    return (static_cast<float>(v) / 32767.0f) * NETZ_PI;
}

inline std::uint8_t packePhase8(float rad) {
    float w = std::fmod(rad, 2.0f * NETZ_PI);
    if (w < 0.0f) w += 2.0f * NETZ_PI;
    return static_cast<std::uint8_t>(std::clamp(std::lround((w / (2.0f * NETZ_PI)) * 255.0f), 0l, 255l));
}

inline float entpackePhase8(std::uint8_t v) {
    return (static_cast<float>(v) / 255.0f) * (2.0f * NETZ_PI);
}

inline std::uint8_t packeNorm8(float x) {
    return static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(x, 0.0f, 1.0f) * 255.0f), 0l, 255l));
}

inline float entpackeNorm8(std::uint8_t v) {
    return static_cast<float>(v) / 255.0f;
}

inline std::uint8_t packeNorm4(float x) {
    return static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(x, 0.0f, 1.0f) * 15.0f), 0l, 15l));
}

inline float entpackeNorm4(std::uint8_t v) {
    return static_cast<float>(v & 0x0Fu) / 15.0f;
}

// Zeit in Zehntelsekunden als u8 (0..25,5 s).
inline std::uint8_t packeZehntel8(float sekunden) {
    return static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(sekunden, 0.0f, 25.5f) * 10.0f), 0l, 255l));
}

inline float entpackeZehntel8(std::uint8_t v) {
    return static_cast<float>(v) * 0.1f;
}

// Werte in Zehnteln als u16 (0..6500,0; z. B. HP, Panzerung, Zeiten).
inline std::uint16_t packeZehntel16(float x) {
    return static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(x, 0.0f, 6500.0f) * 10.0f), 0l, 65000l));
}

inline float entpackeZehntel16(std::uint16_t v) {
    return static_cast<float>(v) * 0.1f;
}

// Einfacher, überlaufsicherer Binär-Schreiber.
struct Schreiber {
    std::vector<std::uint8_t> buf;

    // art: das erste Byte (PaketArt als Zahl).
    explicit Schreiber(std::uint8_t art) {
        buf.reserve(512);
        u8(art);
    }
    void u8(std::uint8_t v) { buf.push_back(v); }
    void i8(std::int8_t v) { u8(static_cast<std::uint8_t>(v)); }
    void b(bool v) { u8(v ? 1 : 0); }
    template <typename T>
    void roh(const T& v) {
        const std::size_t alt = buf.size();
        buf.resize(alt + sizeof(T));
        std::memcpy(buf.data() + alt, &v, sizeof(T));
    }
    void u16(std::uint16_t v) { roh(v); }
    void i16(std::int16_t v) { roh(v); }
    void u32(std::uint32_t v) { roh(v); }
    void i32(std::int32_t v) { roh(v); }
    void u64(std::uint64_t v) { roh(v); }
    void f(float v) { roh(v); }
    void vec3(Vec3 v) {
        f(v.x);
        f(v.y);
        f(v.z);
    }
    // Ort auf 1 cm genau in 3 × i16 (±327 m).
    void ort16(Vec3 v) {
        i16(static_cast<std::int16_t>(std::clamp(std::lround(v.x * 100.0f), -32767l, 32767l)));
        i16(static_cast<std::int16_t>(std::clamp(std::lround(v.y * 100.0f), -32767l, 32767l)));
        i16(static_cast<std::int16_t>(std::clamp(std::lround(v.z * 100.0f), -32767l, 32767l)));
    }
    void uvar(std::uint32_t v) {
        while (v >= 128u) {
            u8(static_cast<std::uint8_t>((v & 0x7Fu) | 0x80u));
            v >>= 7;
        }
        u8(static_cast<std::uint8_t>(v));
    }
    void text8(const std::string& s, std::size_t maxLen = 255) {
        const std::size_t n = std::min(s.size(), std::min<std::size_t>(maxLen, 255));
        u8(static_cast<std::uint8_t>(n));
        if (n > 0) {
            const std::size_t alt = buf.size();
            buf.resize(alt + n);
            std::memcpy(buf.data() + alt, s.data(), n);
        }
    }
    void text(const std::string& s, std::size_t maxLen = 512) {
        const std::size_t n = std::min(s.size(), maxLen);
        u16(static_cast<std::uint16_t>(n));
        if (n > 0) {
            const std::size_t alt = buf.size();
            buf.resize(alt + n);
            std::memcpy(buf.data() + alt, s.data(), n);
        }
    }
};

struct Leser {
    const std::uint8_t* p = nullptr;
    std::size_t ende = 0;
    std::size_t pos = 0;
    bool ok = true;

    // erwartet: das erste Byte (PaketArt als Zahl).
    Leser(const std::uint8_t* daten, std::size_t groesse, std::uint8_t erwartet) : p(daten), ende(groesse) {
        std::uint8_t art = 0;
        if (!u8(art) || art != erwartet) ok = false;
    }
    // Sind noch n Bytes übrig? Sonst wird der Leser ungültig.
    bool hat(std::size_t n) {
        if (!ok || n > ende - pos) ok = false;
        return ok;
    }
    bool u8(std::uint8_t& v) {
        if (!ok || pos + 1 > ende) {
            ok = false;
            return false;
        }
        v = p[pos++];
        return true;
    }
    bool i8(std::int8_t& v) {
        std::uint8_t tmp = 0;
        if (!u8(tmp)) return false;
        v = static_cast<std::int8_t>(tmp);
        return true;
    }
    bool b(bool& v) {
        std::uint8_t tmp = 0;
        if (!u8(tmp)) return false;
        v = tmp != 0;
        return true;
    }
    template <typename T>
    bool roh(T& v) {
        if (!ok || pos + sizeof(T) > ende) {
            ok = false;
            return false;
        }
        std::memcpy(&v, p + pos, sizeof(T));
        pos += sizeof(T);
        return true;
    }
    bool u16(std::uint16_t& v) { return roh(v); }
    bool i16(std::int16_t& v) { return roh(v); }
    bool u32(std::uint32_t& v) { return roh(v); }
    bool i32(std::int32_t& v) { return roh(v); }
    bool u64(std::uint64_t& v) { return roh(v); }
    bool f(float& v) { return roh(v); }
    bool vec3(Vec3& v) { return f(v.x) && f(v.y) && f(v.z); }
    bool ort16(Vec3& v) {
        std::int16_t x = 0, y = 0, z = 0;
        if (!i16(x) || !i16(y) || !i16(z)) return false;
        v = {static_cast<float>(x) * 0.01f, static_cast<float>(y) * 0.01f, static_cast<float>(z) * 0.01f};
        return true;
    }
    bool uvar(std::uint32_t& v) {
        v = 0;
        unsigned shift = 0;
        for (int i = 0; i < 5; ++i) {
            std::uint8_t byte = 0;
            if (!u8(byte)) return false;
            v |= static_cast<std::uint32_t>(byte & 0x7Fu) << shift;
            if ((byte & 0x80u) == 0u) return true;
            shift += 7;
        }
        ok = false;
        return false;
    }
    bool text8(std::string& s, std::size_t maxLen = 255) {
        std::uint8_t n = 0;
        if (!u8(n) || n > maxLen || pos + n > ende) {
            ok = false;
            return false;
        }
        s.assign(reinterpret_cast<const char*>(p + pos), n);
        pos += n;
        return true;
    }
    bool text(std::string& s, std::size_t maxLen = 512) {
        std::uint16_t n = 0;
        if (!u16(n) || n > maxLen || pos + n > ende) {
            ok = false;
            return false;
        }
        s.assign(reinterpret_cast<const char*>(p + pos), n);
        pos += n;
        return true;
    }
};

} // namespace milly::netzbytes
