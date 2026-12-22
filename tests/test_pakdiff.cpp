#include "test_framework.h"
#include "plugins/PakDiff.h"
#include "plugins/PakReader.h"
#include "plugins/RecompPack.h"
#include "core/Sha256.h"

using namespace ctfak;

namespace {

PakTextureSpec tex(const char* name, uint32_t fill) {
    PakTextureSpec t;
    t.name = name;
    t.origW = t.origH = t.alignW = t.alignH = 4;
    t.fmt = 3; // A8R8G8B8
    t.data.assign(64, static_cast<uint8_t>(fill));
    return t;
}

PakSoundSpec snd(const char* name, uint32_t fill) {
    PakSoundSpec s;
    s.name = name;
    s.fmt = 0;
    s.sampleRate = 8000;
    s.channels = 1;
    s.bits = 16;
    s.data.assign(200, static_cast<uint8_t>(fill));
    return s;
}

std::vector<uint8_t> buildOrFail(std::vector<PakTextureSpec>& ts,
                                 std::vector<PakSoundSpec>& ss) {
    std::vector<uint8_t> out;
    std::string err;
    EXPECT_TRUE(buildPak(ts, ss, out, err));
    return out;
}

} // namespace

TEST(pakdiff_identical_paks_all_unchanged) {
    auto ts = std::vector<PakTextureSpec>{tex("red", 1), tex("green", 2)};
    auto ss = std::vector<PakSoundSpec>{snd("beep", 3)};
    auto base = buildOrFail(ts, ss);
    auto mod = buildOrFail(ts, ss);
    PakDiff d;
    std::string err;
    EXPECT_TRUE(diffPaks(base, mod, d, err));
    EXPECT_EQ(d.unchangedCount, 3);
    EXPECT_EQ(d.changedCount, 0);
    EXPECT_EQ(d.addedCount, 0);
    EXPECT_EQ(d.removedCount, 0);
    EXPECT_EQ(d.baseSha256, d.modSha256);
    EXPECT_EQ(d.baseSha256, sha256Hex(base));
}

TEST(pakdiff_detects_change_add_remove) {
    auto baseTs = std::vector<PakTextureSpec>{tex("red", 1), tex("green", 2)};
    auto baseSs = std::vector<PakSoundSpec>{snd("beep", 3), snd("hiss", 4)};
    auto base = buildOrFail(baseTs, baseSs);
    auto modTs = std::vector<PakTextureSpec>{tex("red", 9), tex("modonly", 5)}; // red changed, green removed, modonly added
    auto modSs = std::vector<PakSoundSpec>{snd("beep", 3)};                      // beep unchanged, hiss removed
    auto mod = buildOrFail(modTs, modSs);

    PakDiff d;
    std::string err;
    EXPECT_TRUE(diffPaks(base, mod, d, err));
    EXPECT_EQ(d.changedCount, 1);
    EXPECT_EQ(d.addedCount, 1);
    EXPECT_EQ(d.removedCount, 2);
    EXPECT_EQ(d.unchangedCount, 1);
    EXPECT_EQ(d.entries.size(), 5u);

    bool sawRed = false, sawModOnly = false;
    for (const auto& e : d.entries) {
        if (e.name == "red" && e.kind == "texture") {
            sawRed = true;
            EXPECT_EQ(e.status, PakDiffEntry::Changed);
            EXPECT_TRUE(e.oldSha256 != e.newSha256);
        }
        if (e.name == "modonly") {
            sawModOnly = true;
            EXPECT_EQ(e.status, PakDiffEntry::Added);
            EXPECT_TRUE(e.oldSha256.empty());
        }
    }
    EXPECT_TRUE(sawRed);
    EXPECT_TRUE(sawModOnly);
    EXPECT_TRUE(d.baseSha256 != d.modSha256);
}

TEST(pakdiff_rejects_garbage) {
    PakDiff d;
    std::string err;
    EXPECT_TRUE(!diffPaks(std::vector<uint8_t>{1, 2, 3}, std::vector<uint8_t>{1, 2, 3}, d, err));
    EXPECT_TRUE(!err.empty());
}

TEST(parsepak_reads_v1_layout) {
    auto ts = std::vector<PakTextureSpec>{tex("red", 1)};
    auto ss = std::vector<PakSoundSpec>{snd("beep", 3)};
    auto pak = buildOrFail(ts, ss);
    PakInfo info;
    std::string err;
    EXPECT_TRUE(parsePak(pak, info, err));
    EXPECT_EQ(info.version, 1u);
    EXPECT_EQ(info.textures.size(), 1u);
    EXPECT_EQ(info.textures[0].name, std::string("red"));
    EXPECT_EQ(info.sounds.size(), 1u);
    EXPECT_EQ(info.sounds[0].name, std::string("beep"));
    EXPECT_EQ(info.sounds[0].sampleRate, 8000u);
}
