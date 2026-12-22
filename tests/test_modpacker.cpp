#include "test_framework.h"
#include "plugins/ModPacker.h"
#include "plugins/RecompPack.h"
#include "io/PngWriter.h"
#include "core/Sha256.h"
#include "util/Utils.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace ctfak;

namespace {

std::string tmpDir() {
    return "test_modpack_" + std::to_string(static_cast<int>(std::rand() % 100000));
}

uint32_t be32At(const std::vector<uint8_t>& d, size_t off) {
    return (uint32_t(d[off]) << 24) | (uint32_t(d[off + 1]) << 16) |
           (uint32_t(d[off + 2]) << 8) | uint32_t(d[off + 3]);
}

std::vector<uint8_t> makeWavPcm16() {
    // Minimal 8000 Hz mono 16-bit PCM WAV, 100 samples.
    std::vector<uint8_t> wav;
    auto le32 = [&](uint32_t v) {
        wav.push_back(v & 0xFF); wav.push_back((v >> 8) & 0xFF);
        wav.push_back((v >> 16) & 0xFF); wav.push_back((v >> 24) & 0xFF);
    };
    auto le16 = [&](uint16_t v) { wav.push_back(v & 0xFF); wav.push_back((v >> 8) & 0xFF); };
    const uint32_t dataBytes = 200;
    wav.insert(wav.end(), {'R', 'I', 'F', 'F'});
    le32(36 + dataBytes); wav.insert(wav.end(), {'W', 'A', 'V', 'E'});
    wav.insert(wav.end(), {'f', 'm', 't', ' '});
    le32(16); le16(1); le16(1); le32(8000); le32(16000); le16(2); le16(16);
    wav.insert(wav.end(), {'d', 'a', 't', 'a'});
    le32(dataBytes);
    for (int i = 0; i < 100; ++i) le16(static_cast<uint16_t>(i * 100));
    return wav;
}

std::vector<uint8_t> makePng(int w, int h, uint8_t alpha) {
    std::vector<uint8_t> rgba(size_t(w) * h * 4);
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        rgba[i] = 200; rgba[i + 1] = 30; rgba[i + 2] = 40; rgba[i + 3] = alpha;
    }
    return PngWriter::encode(w, h, rgba.data(), rgba.size());
}

void writeText(const std::string& path, const std::string& text) {
    writeFileBytes(path, std::vector<uint8_t>(text.begin(), text.end()));
}

} // namespace

TEST(modpacker_builds_dxt1_and_wav) {
    std::string dir = tmpDir();
    createDirectories(dir);
    EXPECT_TRUE(writeFileBytes(pathJoin(dir, "red.png"), makePng(4, 4, 255)));
    EXPECT_TRUE(writeFileBytes(pathJoin(dir, "beep.wav"), makeWavPcm16()));
    writeText(pathJoin(dir, "manifest.json"),
        "{\"game\": \"fnaf4\", \"label\": \"testmod\", \"version\": \"1.0\", "
        "\"assets\": ["
        "  {\"kind\": \"texture\", \"name\": \"red\", \"file\": \"red.png\"},"
        "  {\"kind\": \"sound\", \"name\": \"beep\", \"file\": \"beep.wav\"}"
        "]}");

    std::vector<uint8_t> pak;
    JsonPtr sidecar;
    std::string err;
    EXPECT_TRUE(buildModPak(dir, std::string(
        "{\"game\": \"fnaf4\", \"label\": \"testmod\", \"version\": \"1.0\", "
        "\"assets\": ["
        "  {\"kind\": \"texture\", \"name\": \"red\", \"file\": \"red.png\"},"
        "  {\"kind\": \"sound\", \"name\": \"beep\", \"file\": \"beep.wav\"}"
        "]}"), pak, sidecar, err));

    // Header: FNAF, v1, 1 tex, 1 snd.
    EXPECT_EQ(be32At(pak, 0), 0x464E4146u);
    EXPECT_EQ(be32At(pak, 4), 1u);
    EXPECT_EQ(be32At(pak, 8), 1u);
    EXPECT_EQ(be32At(pak, 12), 1u);
    // Texture entry at 32: fmt field is 4th word.
    EXPECT_EQ(be32At(pak, 32 + 3 * 4), 0u); // DXT1 (opaque)
    EXPECT_EQ(be32At(pak, 32 + 5 * 4), 4u); // origW
    EXPECT_EQ(be32At(pak, 32 + 7 * 4), 32u); // alignW (32-grid)

    // Sidecar carries the pak digest.
    EXPECT_TRUE(sidecar);
    EXPECT_EQ(sidecar->getString("sha256"), sha256Hex(pak));
    EXPECT_EQ(sidecar->getString("pak"), std::string("fnaf4_testmod.pak"));
}

TEST(modpacker_auto_alpha_uses_dxt5) {
    std::string dir = tmpDir();
    createDirectories(dir);
    EXPECT_TRUE(writeFileBytes(pathJoin(dir, "ghost.png"), makePng(4, 4, 128)));
    std::string manifest =
        "{\"game\": \"fnaf1\", \"label\": \"ghost\", "
        "\"assets\": [{\"kind\": \"texture\", \"name\": \"ghost\", \"file\": \"ghost.png\"}]}";
    std::vector<uint8_t> pak;
    JsonPtr sidecar;
    std::string err;
    EXPECT_TRUE(buildModPak(dir, manifest, pak, sidecar, err));
    EXPECT_EQ(be32At(pak, 32 + 3 * 4), 2u); // DXT5
}

TEST(modpacker_rejects_bad_manifest_and_escape) {
    std::string dir = tmpDir();
    createDirectories(dir);
    std::vector<uint8_t> pak;
    JsonPtr sidecar;
    std::string err;
    EXPECT_TRUE(!(buildModPak(dir, "{\"game\": \"fnaf4\"}", pak, sidecar, err)));
    EXPECT_TRUE(!(buildModPak(dir, "not json", pak, sidecar, err)));
    std::string escape =
        "{\"game\": \"fnaf4\", \"label\": \"x\", "
        "\"assets\": [{\"kind\": \"texture\", \"name\": \"red\", \"file\": \"../secret.png\"}]}";
    EXPECT_TRUE(!(buildModPak(dir, escape, pak, sidecar, err)));
}
