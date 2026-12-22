#include "test_framework.h"
#include "core/Sha256.h"

#include <cstring>
#include <vector>

using namespace ctfak;

TEST(sha256_empty) {
    EXPECT_EQ(sha256Hex(reinterpret_cast<const uint8_t*>(""), 0),
              std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
}

TEST(sha256_abc) {
    EXPECT_EQ(sha256Hex(reinterpret_cast<const uint8_t*>("abc"), 3),
              std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
}

TEST(sha256_two_block) {
    const char* s = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    EXPECT_EQ(sha256Hex(reinterpret_cast<const uint8_t*>(s), std::strlen(s)),
              std::string("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
}

TEST(sha256_incremental_matches_oneshot) {
    std::vector<uint8_t> data(1000);
    for (size_t i = 0; i < data.size(); ++i) data[i] = static_cast<uint8_t>(i * 7 + 1);
    Sha256 h;
    for (size_t off = 0; off < data.size(); off += 64)
        h.update(data.data() + off, std::min<size_t>(64, data.size() - off));
    auto d = h.finish();
    std::string hex;
    static const char digits[] = "0123456789abcdef";
    for (uint8_t b : d) { hex += digits[b >> 4]; hex += digits[b & 0xF]; }
    EXPECT_EQ(hex, sha256Hex(data));
}
