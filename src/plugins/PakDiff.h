// pakdiff: compare an ORIGINAL game pak against a MODIFIED one
// (a mod overlay pak, or a rebuilt full pak) asset-by-asset.
//
// Every texture/sound is matched by kind + name (case-sensitive, as
// in the pak) and its raw blob is hashed with SHA-256 — only in
// CTFAK. The report lists, per asset:
//   * unchanged — same name, same blob digest;
//   * changed   — same name, different digest (old -> new digest);
//   * added     — present only in the modified pak;
//   * removed   — present only in the original pak.
// Metadata-only differences (fmt/origW/...) are reported too but do
// not count as a content change: the digest is over blob bytes only.
//
// Whole-pak digests are printed as well, so a rebuilt pak that
// differs only in layout still shows identical per-asset results.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ctfak {

struct PakDiffEntry {
    std::string kind;   // "texture" | "sound"
    std::string name;
    enum Status { Unchanged, Changed, Added, Removed } status;
    std::string oldSha256; // "" for Added
    std::string newSha256; // "" for Removed
    uint32_t oldSize = 0, newSize = 0;
    std::string note;   // metadata-only difference, e.g. "fmt 0 -> 2"
};

struct PakDiff {
    std::string baseSha256, modSha256; // whole-file digests
    uint32_t baseVersion = 0, modVersion = 0;
    std::vector<PakDiffEntry> entries; // sorted: textures, then sounds,
                                       // each in base order, then Added
    int changedCount = 0, addedCount = 0, removedCount = 0, unchangedCount = 0;
};

// Compute the diff between two whole pak byte buffers.
bool diffPaks(const std::vector<uint8_t>& base, const std::vector<uint8_t>& mod,
              PakDiff& out, std::string& err);

// Render the diff as human-readable text (used by the CLI).
std::string formatPakDiff(const PakDiff& diff);

// Render the diff as JSON (used with `pakdiff --json`).
std::string formatPakDiffJson(const PakDiff& diff);

// CLI helper: read both files, diff, print. Returns process exit code
// (0 when diffs computed, 1 on error).
int runPakDiff(const std::string& basePath, const std::string& modPath, bool asJson);

} // namespace ctfak
