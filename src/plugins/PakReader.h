// Read-only 'FNAF' pak parser, mirroring docs/pak_format.md: 32-byte
// big-endian header, 36-byte texture entries, 32-byte (v1) or 36-byte
// (v2) sound entries, a NUL-terminated name pool, then data blobs.
// Used by `pakdiff` to compare an original pak against a modified one
// asset-by-asset. Never writes, never loads blobs into the game.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ctfak {

struct PakAsset {
    std::string name;
    uint32_t dataOffset = 0;
    uint32_t dataSize = 0;
    uint32_t fmt = 0;       // texture: 0 DXT1, 2 DXT5, 3 A8R8G8B8
    uint32_t origW = 0, origH = 0;
    uint32_t alignW = 0, alignH = 0;
    uint32_t sampleRate = 0, channels = 0, bits = 0; // sounds
    uint32_t loopStart = 0, loopEnd = 0;
};

struct PakInfo {
    uint32_t version = 0;
    std::vector<PakAsset> textures;
    std::vector<PakAsset> sounds;
};

// Parse a whole pak held in memory. Returns false and fills err when
// the header or any entry is malformed or out of bounds.
bool parsePak(const std::vector<uint8_t>& data, PakInfo& out, std::string& err);

// Extract one asset's raw blob bytes.
bool pakAssetBlob(const std::vector<uint8_t>& data, const PakAsset& asset,
                  std::vector<uint8_t>& out);

} // namespace ctfak
