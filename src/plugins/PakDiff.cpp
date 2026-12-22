// pakdiff implementation. See PakDiff.h.
#include "PakDiff.h"

#include "../core/Sha256.h"
#include "../io/JsonWriter.h"
#include "../util/Utils.h"
#include "PakReader.h"

#include <cstdio>
#include <iostream>
#include <map>

namespace ctfak {

namespace {

struct Key {
    std::string kind, name;
    bool operator<(const Key& o) const {
        if (kind != o.kind) return kind < o.kind;
        return name < o.name;
    }
};

std::string blobSha(const std::vector<uint8_t>& data, const PakAsset& a) {
    std::vector<uint8_t> blob;
    if (!pakAssetBlob(data, a, blob)) return "";
    return sha256Hex(blob);
}

std::string metaNote(const PakAsset& a, const PakAsset& b) {
    std::string note;
    auto add = [&](const std::string& field, uint32_t x, uint32_t y) {
        if (x != y) {
            if (!note.empty()) note += "; ";
            note += field + " " + std::to_string(x) + " -> " + std::to_string(y);
        }
    };
    add("fmt", a.fmt, b.fmt);
    add("origW", a.origW, b.origW);
    add("origH", a.origH, b.origH);
    add("alignW", a.alignW, b.alignW);
    add("alignH", a.alignH, b.alignH);
    add("sampleRate", a.sampleRate, b.sampleRate);
    add("channels", a.channels, b.channels);
    add("bits", a.bits, b.bits);
    add("loopStart", a.loopStart, b.loopStart);
    add("loopEnd", a.loopEnd, b.loopEnd);
    return note;
}

void diffKind(const std::vector<uint8_t>& baseData, const PakInfo& base,
              const std::vector<uint8_t>& modData, const PakInfo& mod,
              const char* kind, const std::vector<PakAsset>& baseAssets,
              const std::vector<PakAsset>& modAssets, PakDiff& out) {
    std::map<std::string, const PakAsset*> byName;
    for (const auto& a : modAssets) byName[a.name] = &a;
    for (const auto& a : baseAssets) {
        PakDiffEntry e;
        e.kind = kind;
        e.name = a.name;
        e.oldSha256 = blobSha(baseData, a);
        e.oldSize = a.dataSize;
        auto it = byName.find(a.name);
        if (it == byName.end()) {
            e.status = PakDiffEntry::Removed;
            ++out.removedCount;
        } else {
            const PakAsset& b = *it->second;
            e.newSha256 = blobSha(modData, b);
            e.newSize = b.dataSize;
            e.note = metaNote(a, b);
            if (e.oldSha256 == e.newSha256) {
                e.status = PakDiffEntry::Unchanged;
                ++out.unchangedCount;
            } else {
                e.status = PakDiffEntry::Changed;
                ++out.changedCount;
            }
            byName.erase(it);
        }
        out.entries.push_back(std::move(e));
    }
    for (const auto& kv : byName) { // leftovers: only in the modified pak
        PakDiffEntry e;
        e.kind = kind;
        e.name = kv.first;
        e.status = PakDiffEntry::Added;
        e.newSha256 = blobSha(modData, *kv.second);
        e.newSize = kv.second->dataSize;
        ++out.addedCount;
        out.entries.push_back(std::move(e));
    }
}

const char* statusName(PakDiffEntry::Status s) {
    switch (s) {
        case PakDiffEntry::Unchanged: return "unchanged";
        case PakDiffEntry::Changed: return "changed";
        case PakDiffEntry::Added: return "added";
        case PakDiffEntry::Removed: return "removed";
    }
    return "?";
}

} // namespace

bool diffPaks(const std::vector<uint8_t>& base, const std::vector<uint8_t>& mod,
              PakDiff& out, std::string& err) {
    out = PakDiff{};
    PakInfo baseInfo, modInfo;
    if (!parsePak(base, baseInfo, err)) { err = "base pak: " + err; return false; }
    if (!parsePak(mod, modInfo, err)) { err = "mod pak: " + err; return false; }
    out.baseSha256 = sha256Hex(base);
    out.modSha256 = sha256Hex(mod);
    out.baseVersion = baseInfo.version;
    out.modVersion = modInfo.version;
    diffKind(base, baseInfo, mod, modInfo, "texture",
             baseInfo.textures, modInfo.textures, out);
    diffKind(base, baseInfo, mod, modInfo, "sound",
             baseInfo.sounds, modInfo.sounds, out);
    return true;
}

std::string formatPakDiff(const PakDiff& d) {
    std::string out;
    auto line = [&](const std::string& s) { out += s; out += '\n'; };
    line("pakdiff");
    line("  base sha256: " + d.baseSha256);
    line("  mod  sha256: " + d.modSha256);
    line("  base version " + std::to_string(d.baseVersion) +
         ", mod version " + std::to_string(d.modVersion));
    for (const auto& e : d.entries) {
        std::string s = "  ";
        s += e.kind == "texture" ? "tex " : "snd ";
        s += statusName(e.status);
        s += " ";
        s += e.name;
        if (e.status == PakDiffEntry::Changed) {
            s += "  (" + std::to_string(e.oldSize) + " -> " + std::to_string(e.newSize) +
                 " bytes) " + e.oldSha256 + " -> " + e.newSha256;
            if (!e.note.empty()) s += "  [" + e.note + "]";
        } else if (e.status == PakDiffEntry::Added) {
            s += "  (" + std::to_string(e.newSize) + " bytes) " + e.newSha256;
        } else if (e.status == PakDiffEntry::Removed) {
            s += "  (" + std::to_string(e.oldSize) + " bytes) " + e.oldSha256;
        } else if (!e.note.empty()) {
            s += "  [" + e.note + "]";
        }
        line(s);
    }
    line("summary: " + std::to_string(d.unchangedCount) + " unchanged, " +
         std::to_string(d.changedCount) + " changed, " +
         std::to_string(d.addedCount) + " added, " +
         std::to_string(d.removedCount) + " removed");
    return out;
}

std::string formatPakDiffJson(const PakDiff& d) {
    JsonPtr root = JsonValue::makeObject();
    root->set("base_sha256", JsonValue::makeString(d.baseSha256));
    root->set("mod_sha256", JsonValue::makeString(d.modSha256));
    root->set("base_version", JsonValue::makeInt(d.baseVersion));
    root->set("mod_version", JsonValue::makeInt(d.modVersion));
    JsonPtr entries = JsonValue::makeArray();
    for (const auto& e : d.entries) {
        JsonPtr j = JsonValue::makeObject();
        j->set("kind", JsonValue::makeString(e.kind));
        j->set("name", JsonValue::makeString(e.name));
        j->set("status", JsonValue::makeString(statusName(e.status)));
        if (!e.oldSha256.empty()) j->set("old_sha256", JsonValue::makeString(e.oldSha256));
        if (!e.newSha256.empty()) j->set("new_sha256", JsonValue::makeString(e.newSha256));
        j->set("old_size", JsonValue::makeInt(e.oldSize));
        j->set("new_size", JsonValue::makeInt(e.newSize));
        if (!e.note.empty()) j->set("note", JsonValue::makeString(e.note));
        entries->push(std::move(j));
    }
    root->set("entries", std::move(entries));
    JsonPtr summary = JsonValue::makeObject();
    summary->set("unchanged", JsonValue::makeInt(d.unchangedCount));
    summary->set("changed", JsonValue::makeInt(d.changedCount));
    summary->set("added", JsonValue::makeInt(d.addedCount));
    summary->set("removed", JsonValue::makeInt(d.removedCount));
    root->set("summary", std::move(summary));
    std::string text = root->dump();
    text += "\n";
    return text;
}

int runPakDiff(const std::string& basePath, const std::string& modPath, bool asJson) {
    std::vector<uint8_t> base, mod;
    if (!readFileBytes(basePath, base)) {
        std::cout << "ERROR: pakdiff: cannot read base pak " << basePath << "\n";
        return 1;
    }
    if (!readFileBytes(modPath, mod)) {
        std::cout << "ERROR: pakdiff: cannot read mod pak " << modPath << "\n";
        return 1;
    }
    PakDiff diff;
    std::string err;
    if (!diffPaks(base, mod, diff, err)) {
        std::cout << "ERROR: pakdiff: " << err << "\n";
        return 1;
    }
    std::cout << (asJson ? formatPakDiffJson(diff) : formatPakDiff(diff));
    return 0;
}

} // namespace ctfak
