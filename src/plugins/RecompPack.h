// Recomp Pack (tool #10): bridges extracted game assets to the C++
// recompilation project by producing a GPU-ready "fnaf1.pak" container plus
// regenerated asset mapping tables, all derived from the parsed game data.
//
// Outputs (under <dumps>/<Game>/RecompPack/):
//   fnaf1.pak          -- big-endian container consumed by PakLoader.cpp
//                         (magic 'FNAF', DXT1/DXT5 textures, WAV/MP3 sounds)
//   pak_manifest.json  -- full layout listing of the generated pak
//   asset_mapping.hpp  -- ground-truth 605-entry {handle,name,w,h,alpha} table
#pragma once

#include "Plugin.h"
#include <cstdint>
#include <string>
#include <vector>

namespace ctfak {

// One texture blob as it will live inside the pak.
struct PakTextureSpec {
    std::string name;      // NUL-terminated lookup name, e.g. "img_39"
    uint32_t origW = 0, origH = 0;
    uint32_t alignW = 0, alignH = 0;
    uint32_t fmt = 3;      // 0 = DXT1, 2 = DXT5, 3 = A8R8G8B8
    uint32_t mip = 1;
    std::vector<uint8_t> data;
};

// One sound blob as it will live inside the pak.
struct PakSoundSpec {
    std::string name;      // e.g. "snd_Buzz_Fan"
    uint32_t fmt = 0;      // 0 = complete WAV/PCM, 2 = original runtime-decoded blob
    uint32_t sampleRate = 0;
    uint32_t channels = 0;
    uint32_t bits = 16;    // bit depth (8, 16, etc.); default 16 for backward compat
    uint32_t loopStart = 0, loopEnd = 0;
    // The container the sound came from ("wav", "mp3", "ogg", ...) — the
    // manifest records it, so a converted source is visible at a glance.
    std::string sourceFormat;
    std::vector<uint8_t> data;
};

// One text blob as it will live inside the pak (v2.191 localization):
// a 16-byte table entry after the sound table; encoding 0 = UTF-8
// (the CTFAK writer only emits UTF-8), 1 = UTF-16LE.
struct PakTextSpec {
    std::string name;      // e.g. "fnaf4_end_00"
    uint32_t encoding = 0; // 0 = UTF-8, 1 = UTF-16LE
    std::vector<uint8_t> data;
};

// Assemble the big-endian pak container:
//   header: 'FNAF', version, numTex, numSnd, numTxt, numFnt, stringsOff, dataOff
//   then texture entries (36 B each), sound entries (32 B each), text
//   entries (16 B each: nameOff, dataOff, dataSize, encoding),
//   the name string pool, and 16-byte-aligned data blobs.
// The text table sits after the sound table and before the name pool, so
// readers that jump to stringsOffset keep working; header word 4 is the
// repurposed (previously dead) numMus field. Pass an empty texts vector
// for a plain texture/sound pak (numTxt = 0).
// Returns false and fills err on invalid input.
bool buildPak(const std::vector<PakTextureSpec>& textures,
              const std::vector<PakSoundSpec>& sounds,
              const std::vector<PakTextSpec>& texts,
              std::vector<uint8_t>& out, std::string& err);

// Back-compat overload (no text entries).
inline bool buildPak(const std::vector<PakTextureSpec>& textures,
                     const std::vector<PakSoundSpec>& sounds,
                     std::vector<uint8_t>& out, std::string& err) {
    static const std::vector<PakTextSpec> kNoTexts;
    return buildPak(textures, sounds, kNoTexts, out, err);
}

// Parse a RIFF/WAVE payload. On success fills sampleRate/channels/bits and
// the absolute offset+size of the data chunk inside `data`.
bool parseWav(const std::vector<uint8_t>& data, uint32_t& sampleRate,
              uint32_t& channels, uint32_t& bits, size_t& pcmOffset,
              size_t& pcmSize, std::string& err);

class RecompPack : public FusionTool {
public:
    const char* name() const override { return "Recomp Pack"; }
    void execute(GameData& game) override;
};

} // namespace ctfak
