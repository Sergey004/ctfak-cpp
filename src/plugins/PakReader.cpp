// Read-only pak parser. See PakReader.h.
#include "PakReader.h"

#include <cstring>

namespace ctfak {

namespace {

uint32_t be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
           (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

bool readName(const std::vector<uint8_t>& data, uint32_t off, std::string& out) {
    if (off >= data.size()) return false;
    const uint8_t* start = data.data() + off;
    size_t maxLen = data.size() - off;
    const uint8_t* nul = static_cast<const uint8_t*>(std::memchr(start, 0, maxLen));
    if (!nul) return false;
    out.assign(reinterpret_cast<const char*>(start), nul - start);
    return !out.empty();
}

} // namespace

bool parsePak(const std::vector<uint8_t>& data, PakInfo& out, std::string& err) {
    out = PakInfo{};
    if (data.size() < 32) { err = "pak too small for header"; return false; }
    if (be32(data.data()) != 0x464E4146u) { err = "not a FNAF pak (bad magic)"; return false; }
    out.version = be32(data.data() + 4);
    if (out.version != 1 && out.version != 2) { err = "unsupported pak version"; return false; }
    uint32_t numTex = be32(data.data() + 8);
    uint32_t numSnd = be32(data.data() + 12);
    if (numTex > 100000 || numSnd > 100000) { err = "implausible pak entry counts"; return false; }
    uint32_t stringsOff = be32(data.data() + 24);
    uint32_t dataOff = be32(data.data() + 28);
    if (stringsOff > data.size() || dataOff > data.size() || stringsOff > dataOff) {
        err = "bad strings/data offsets"; return false;
    }

    uint32_t texTable = 32;
    for (uint32_t i = 0; i < numTex; ++i) {
        if (texTable + 36 > data.size()) { err = "truncated texture table"; return false; }
        const uint8_t* e = data.data() + texTable;
        PakAsset a;
        a.dataOffset = be32(e + 4);
        a.dataSize = be32(e + 8);
        a.fmt = be32(e + 12);
        a.origW = be32(e + 16);
        a.origH = be32(e + 20);
        a.alignW = be32(e + 24);
        a.alignH = be32(e + 28);
        if (a.dataOffset + a.dataSize > data.size()) { err = "texture blob out of bounds"; return false; }
        if (!readName(data, be32(e), a.name)) { err = "bad texture name"; return false; }
        out.textures.push_back(std::move(a));
        texTable += 36;
    }

    uint32_t sndEntrySize = (out.version >= 2) ? 36 : 32;
    uint32_t sndTable = texTable;
    for (uint32_t i = 0; i < numSnd; ++i) {
        if (sndTable + sndEntrySize > data.size()) { err = "truncated sound table"; return false; }
        const uint8_t* e = data.data() + sndTable;
        PakAsset a;
        a.dataOffset = be32(e + 4);
        a.dataSize = be32(e + 8);
        a.fmt = be32(e + 12);
        a.sampleRate = be32(e + 16);
        a.channels = be32(e + 20);
        size_t cursor = 24;
        if (out.version >= 2) { a.bits = be32(e + cursor); cursor += 4; }
        a.loopStart = be32(e + cursor);
        a.loopEnd = be32(e + cursor + 4);
        if (a.dataOffset + a.dataSize > data.size()) { err = "sound blob out of bounds"; return false; }
        if (!readName(data, be32(e), a.name)) { err = "bad sound name"; return false; }
        out.sounds.push_back(std::move(a));
        sndTable += sndEntrySize;
    }
    return true;
}

bool pakAssetBlob(const std::vector<uint8_t>& data, const PakAsset& asset,
                  std::vector<uint8_t>& out) {
    if (asset.dataOffset + asset.dataSize > data.size()) return false;
    out.assign(data.begin() + asset.dataOffset,
               data.begin() + asset.dataOffset + asset.dataSize);
    return true;
}

} // namespace ctfak
