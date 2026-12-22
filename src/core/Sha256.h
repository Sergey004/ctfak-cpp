// SHA-256 (FIPS 180-4), single-file implementation used by the mod
// builder so every produced mod pak carries a stable digest that the
// console's ModRegistry can re-verify before applying an overlay.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ctfak {

class Sha256 {
public:
    Sha256();
    void update(const uint8_t* data, size_t len);
    void update(const std::vector<uint8_t>& data) { update(data.data(), data.size()); }
    // Final 32-byte digest; the object is not usable afterwards.
    std::array<uint8_t, 32> finish();

private:
    void transform(const uint8_t* block);
    uint32_t state_[8];
    uint64_t bitlen_;
    uint8_t buf_[64];
    size_t bufLen_;
};

// One-shot convenience: digest + lowercase hex string.
std::string sha256Hex(const uint8_t* data, size_t len);
std::string sha256Hex(const std::vector<uint8_t>& data);

} // namespace ctfak
