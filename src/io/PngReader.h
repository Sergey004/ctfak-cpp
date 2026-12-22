// Minimal PNG decoder (non-interlaced, 8/16-bit) built on the shared
// zlib inflate. Used by the Mod Pack tool to turn author-supplied PNGs
// into the pak's DXT/ARGB textures. Output is always 8-bit RGBA.
//
// Supported: colour types 0 (grey), 2 (RGB), 3 (palette), 4 (grey+alpha),
// 6 (RGBA); bit depths 8 and 16; all five scanline filters (None/Sub/
// Up/Average/Paeth). Interlaced (Adam7) PNGs, 1/2/4-bit depths and tRNS
// transparency are rejected with an error, not silently mis-decoded.
// The CRCs of IDAT chunks are not verified (the inflate result is
// checked against the expected scanline layout instead).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ctfak {

// Decode a PNG into w/h + RGBA pixels (row-major, top-down).
bool decodePng(const std::vector<uint8_t>& png, int& w, int& h,
               std::vector<uint8_t>& rgba, std::string& err);

} // namespace ctfak
