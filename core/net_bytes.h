// Binary writer and reader for network packets.
// Allows feature groups (field upgrades, killstreaks) to pack and unpack their own
// snapshot blocks in their own files without touching net_packets.cpp.
// x64 Windows & Linux are both little-endian; all readers validate lengths and bounds.
#pragma once

#include "core/math.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace milly::net_bytes {

inline constexpr float NET_PI = 3.14159265358979323846f;

inline std::int16_t packAngle16(float rad) {
    float w = std::fmod(rad + NET_PI, 2.0f * NET_PI);
    if (w < 0.0f) w += 2.0f * NET_PI;
    w -= NET_PI;
    return static_cast<std::int16_t>(std::clamp(std::lround((w / NET_PI) * 32767.0f), -32767l, 32767l));
}

inline float unpackAngle16(std::int16_t v) {
    return (static_cast<float>(v) / 32767.0f) * NET_PI;
}

inline std::uint8_t packPhase8(float rad) {
    float w = std::fmod(rad, 2.0f * NET_PI);
    if (w < 0.0f) w += 2.0f * NET_PI;
    return static_cast<std::uint8_t>(std::clamp(std::lround((w / (2.0f * NET_PI)) * 255.0f), 0l, 255l));
}

inline float unpackPhase8(std::uint8_t v) {
    return (static_cast<float>(v) / 255.0f) * (2.0f * NET_PI);
}

inline std::uint8_t packNorm8(float x) {
    return static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(x, 0.0f, 1.0f) * 255.0f), 0l, 255l));
}

inline float unpackNorm8(std::uint8_t v) {
    return static_cast<float>(v) / 255.0f;
}

inline std::uint8_t packNorm4(float x) {
    return static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(x, 0.0f, 1.0f) * 15.0f), 0l, 15l));
}

inline float unpackNorm4(std::uint8_t v) {
    return static_cast<float>(v & 0x0Fu) / 15.0f;
}

// Time in tenths of a second as u8 (0..25.5 s).
inline std::uint8_t packTenths8(float seconds) {
    return static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(seconds, 0.0f, 25.5f) * 10.0f), 0l, 255l));
}

inline float unpackTenths8(std::uint8_t v) {
    return static_cast<float>(v) * 0.1f;
}

// Values in tenths as u16 (0..6500.0; e.g., HP, armor, timers).
inline std::uint16_t packTenths16(float x) {
    return static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(x, 0.0f, 6500.0f) * 10.0f), 0l, 65000l));
}

inline float unpackTenths16(std::uint16_t v) {
    return static_cast<float>(v) * 0.1f;
}

// Simple overflow-safe binary writer.
struct Writer {
    std::vector<std::uint8_t> buf;

    // kind: the first byte (PacketKind as integer).
    explicit Writer(std::uint8_t kind) {
        buf.reserve(512);
        u8(kind);
    }
    void u8(std::uint8_t v) { buf.push_back(v); }
    void i8(std::int8_t v) { u8(static_cast<std::uint8_t>(v)); }
    void b(bool v) { u8(v ? 1 : 0); }
    template <typename T>
    void raw(const T& v) {
        const std::size_t oldSize = buf.size();
        buf.resize(oldSize + sizeof(T));
        std::memcpy(buf.data() + oldSize, &v, sizeof(T));
    }
    void u16(std::uint16_t v) { raw(v); }
    void i16(std::int16_t v) { raw(v); }
    void u32(std::uint32_t v) { raw(v); }
    void i32(std::int32_t v) { raw(v); }
    void u64(std::uint64_t v) { raw(v); }
    void f(float v) { raw(v); }
    void vec3(Vec3 v) {
        f(v.x);
        f(v.y);
        f(v.z);
    }
    // Position at 1 cm precision in 3 x i16 (+/-327 m).
    void pos16(Vec3 v) {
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
            const std::size_t oldSize = buf.size();
            buf.resize(oldSize + n);
            std::memcpy(buf.data() + oldSize, s.data(), n);
        }
    }
    void text(const std::string& s, std::size_t maxLen = 512) {
        const std::size_t n = std::min(s.size(), maxLen);
        u16(static_cast<std::uint16_t>(n));
        if (n > 0) {
            const std::size_t oldSize = buf.size();
            buf.resize(oldSize + n);
            std::memcpy(buf.data() + oldSize, s.data(), n);
        }
    }
};

struct Reader {
    const std::uint8_t* p = nullptr;
    std::size_t end = 0;
    std::size_t pos = 0;
    bool ok = true;

    // expected: the first byte (PacketKind as integer).
    Reader(const std::uint8_t* data, std::size_t size, std::uint8_t expected) : p(data), end(size) {
        std::uint8_t kind = 0;
        if (!u8(kind) || kind != expected) ok = false;
    }
    // Are n bytes still remaining? Otherwise the reader becomes invalid.
    bool has(std::size_t n) {
        if (!ok || n > end - pos) ok = false;
        return ok;
    }
    bool u8(std::uint8_t& v) {
        if (!ok || pos + 1 > end) {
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
    bool raw(T& v) {
        if (!ok || pos + sizeof(T) > end) {
            ok = false;
            return false;
        }
        std::memcpy(&v, p + pos, sizeof(T));
        pos += sizeof(T);
        return true;
    }
    bool u16(std::uint16_t& v) { return raw(v); }
    bool i16(std::int16_t& v) { return raw(v); }
    bool u32(std::uint32_t& v) { return raw(v); }
    bool i32(std::int32_t& v) { return raw(v); }
    bool u64(std::uint64_t& v) { return raw(v); }
    bool f(float& v) { return raw(v); }
    bool vec3(Vec3& v) { return f(v.x) && f(v.y) && f(v.z); }
    bool pos16(Vec3& v) {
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
        if (!u8(n) || n > maxLen || pos + n > end) {
            ok = false;
            return false;
        }
        s.assign(reinterpret_cast<const char*>(p + pos), n);
        pos += n;
        return true;
    }
    bool text(std::string& s, std::size_t maxLen = 512) {
        std::uint16_t n = 0;
        if (!u16(n) || n > maxLen || pos + n > end) {
            ok = false;
            return false;
        }
        s.assign(reinterpret_cast<const char*>(p + pos), n);
        pos += n;
        return true;
    }
};

} // namespace milly::net_bytes
