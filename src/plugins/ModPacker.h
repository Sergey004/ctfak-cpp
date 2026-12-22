// Mod Pack: builds a mod overlay pak from a manifest-driven folder.
//
// A mod folder looks like:
//
//     redmoon/
//       manifest.json
//       red.png
//       beep.wav
//
// manifest.json:
//
//     {
//       "game": "fnaf4",
//       "label": "redmoon",
//       "version": "1.0",
//       "assets": [
//         {"kind": "texture", "name": "red",   "file": "red.png",  "format": "dxt5"},
//         {"kind": "sound",   "name": "beep",  "file": "beep.wav", "format": "wav"}
//       ]
//     }
//
// Textures are PNGs (decoded, padded to a 32-pixel grid, DXT1 when fully
// opaque / DXT5 otherwise, or raw A8R8G8B8 with "format": "argb").
// Sounds are WAV (kept whole, RIFF header intact) or MP3 (kept whole as
// a passthrough blob). The result is a normal v1 'FNAF' pak — the same
// container RecompPack emits — named "<game>_<label>.pak", plus a
// "<game>_<label>.json" sidecar carrying the pak's SHA-256 so the
// console's ModRegistry can verify the file before applying it.
#pragma once

#include "../io/JsonWriter.h"
#include <cstdint>
#include <string>
#include <vector>

namespace ctfak {

// Build a mod pak from a manifest JSON string; asset files are read
// relative to `dir`. On success `pak` holds the container bytes and
// `sidecar` the JSON document to store next to the pak (its SHA-256
// covers `pak`). Returns false and fills err on any bad input.
bool buildModPak(const std::string& dir, const std::string& manifestJson,
                 std::vector<uint8_t>& pak, JsonPtr& sidecar, std::string& err);

// Convenience: read <dir>/manifest.json, build, and write
// <dir>/<game>_<label>.pak + .json sidecar. Returns false + err.
bool writeModPak(const std::string& dir, std::string& err);

} // namespace ctfak
