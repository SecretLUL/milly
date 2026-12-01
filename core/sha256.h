// SHA-256 checksum (for the self-updater): custom implementation following
// FIPS 180-4 so no external library is needed and Windows and Linux compute
// the exact same result.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace milly {

using Sha256Digest = std::array<std::uint8_t, 32>;

class Sha256 {
public:
    Sha256();
    void update(const void* data, std::size_t length);
    Sha256Digest finish(); // do not reuse after calling finish()

private:
    void processBlock(const std::uint8_t* b);
    std::uint32_t h_[8];
    std::uint8_t buffer_[64];
    std::size_t inBuffer_ = 0;
    std::uint64_t total_ = 0;
};

Sha256Digest sha256(const void* data, std::size_t length);
// Checksum and size of a file. Returns false if unreadable.
bool sha256File(const std::string& path, Sha256Digest& digest, std::uint64_t* size = nullptr);

// Bytes as lowercase hex digits and back (fromHex: false on wrong length or invalid chars).
std::string toHex(const std::uint8_t* data, std::size_t length);
bool fromHex(const std::string& text, std::uint8_t* out, std::size_t length);

} // namespace milly
