// Mod Pack builder. See ModPacker.h.
#include "ModPacker.h"

#include "../core/Sha256.h"
#include "../io/PngReader.h"
#include "../plugins/DxtEncoder.h"
#include "../plugins/RecompPack.h"
#include "../util/Utils.h"

#include <algorithm>
#include <cstring>
#include <cstdio>

namespace ctfak {

namespace {

bool saneName(const std::string& name) {
    if (name.empty() || name.size() > 63) return false;
    for (char c : name) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
        if (!ok) return false;
    }
    return true;
}

bool hasFullAlpha(const std::vector<uint8_t>& rgba) {
    for (size_t i = 3; i < rgba.size(); i += 4)
        if (rgba[i] != 255) return false;
    return true;
}

bool loadAssetFile(const std::string& dir, const std::string& file,
                   std::vector<uint8_t>& out, std::string& err) {
    // Refuse path escape: assets live inside the mod folder.
    if (file.find("..") != std::string::npos || file.front() == '/' ||
        (file.size() > 1 && file[1] == ':')) {
        err = "asset path escapes the mod folder: " + file;
        return false;
    }
    if (!readFileBytes(pathJoin(dir, file), out)) {
        err = "cannot read asset file: " + file;
        return false;
    }
    return true;
}

} // namespace

bool buildModPak(const std::string& dir, const std::string& manifestJson,
                 std::vector<uint8_t>& pak, JsonPtr& sidecar, std::string& err) {
    std::string parseErr;
    JsonPtr root = JsonValue::parse(manifestJson, parseErr);
    if (!root || root->type != JsonValue::Type::Object) {
        err = "invalid manifest.json: " + parseErr;
        return false;
    }
    std::string game = root->getString("game");
    std::string label = root->getString("label");
    std::string version = root->getString("version", "1.0");
    if (!saneName(game)) { err = "manifest: bad or missing \"game\""; return false; }
    if (!saneName(label)) { err = "manifest: bad or missing \"label\""; return false; }

    const JsonPtr* assets = root->find("assets");
    if (!assets || (*assets)->type != JsonValue::Type::Array || (*assets)->array.empty()) {
        err = "manifest: \"assets\" must be a non-empty array";
        return false;
    }

    std::vector<PakTextureSpec> textures;
    std::vector<PakSoundSpec> sounds;
    JsonPtr assetList = JsonValue::makeArray();
    for (const auto& a : (*assets)->array) {
        if (!a || a->type != JsonValue::Type::Object) { err = "manifest: asset entry is not an object"; return false; }
        std::string kind = a->getString("kind");
        std::string name = a->getString("name");
        std::string file = a->getString("file");
        std::string format = a->getString("format");
        if (!saneName(name)) { err = "asset: bad or missing \"name\""; return false; }
        if (file.empty()) { err = "asset \"" + name + "\": missing \"file\""; return false; }

        std::vector<uint8_t> raw;
        if (!loadAssetFile(dir, file, raw, err)) return false;

        if (kind == "texture") {
            if (format.empty()) format = "auto"; // dxt5 if any alpha, else dxt1
            int w = 0, h = 0;
            std::string pngErr;
            std::vector<uint8_t> rgba;
            if (!decodePng(raw, w, h, rgba, pngErr)) {
                err = "asset \"" + name + "\": not a decodable PNG: " + pngErr;
                return false;
            }
            uint32_t alignW = ((uint32_t(w) + 31) / 32) * 32;
            uint32_t alignH = ((uint32_t(h) + 31) / 32) * 32;
            std::vector<uint8_t> padded;
            if (alignW != uint32_t(w) || alignH != uint32_t(h))
                padImageRGBA(rgba, w, h, padded, static_cast<int>(alignW), static_cast<int>(alignH));
            else
                padded = rgba;

            PakTextureSpec t;
            t.name = name;
            t.origW = static_cast<uint32_t>(w);
            t.origH = static_cast<uint32_t>(h);
            t.alignW = alignW;
            t.alignH = alignH;
            if (format == "argb") {
                // A8R8G8B8: LE 32-bit words (A<<24 | R<<16 | G<<8 | B),
                // the byte order the console's PakLoader reads for fmt 3.
                t.fmt = 3;
                t.data.resize(padded.size());
                for (size_t i = 0; i + 3 < padded.size(); i += 4) {
                    t.data[i] = padded[i + 2];
                    t.data[i + 1] = padded[i + 1];
                    t.data[i + 2] = padded[i];
                    t.data[i + 3] = padded[i + 3];
                }
            } else {
                bool useDxt5 = (format == "dxt5") || (format == "auto" && !hasFullAlpha(padded));
                if (format != "auto" && format != "dxt1" && format != "dxt5") {
                    err = "asset \"" + name + "\": unknown texture format \"" + format + "\"";
                    return false;
                }
                t.fmt = useDxt5 ? 2u : 0u;
                if (!dxtCompress(padded.data(), static_cast<int>(alignW),
                                 static_cast<int>(alignH), useDxt5, t.data)) {
                    err = "asset \"" + name + "\": DXT compression failed";
                    return false;
                }
            }
            textures.push_back(std::move(t));
        } else if (kind == "sound") {
            PakSoundSpec s;
            s.name = name;
            s.data = raw;
            if (format == "mp3") {
                s.fmt = 2; // passthrough, decoded by the game runtime
                s.sourceFormat = "mp3";
            } else if (format == "wav" || format.empty()) {
                uint32_t rate = 0, ch = 0, bits = 16;
                size_t off = 0, size = 0;
                std::string werr;
                if (!parseWav(raw, rate, ch, bits, off, size, werr)) {
                    err = "asset \"" + name + "\": not a PCM WAV: " + werr;
                    return false;
                }
                s.fmt = 0;
                s.sampleRate = rate;
                s.channels = ch;
                s.bits = bits;
                s.sourceFormat = "wav";
            } else {
                err = "asset \"" + name + "\": unknown sound format \"" + format + "\"";
                return false;
            }
            sounds.push_back(std::move(s));
        } else {
            err = "asset \"" + name + "\": unknown kind \"" + kind + "\"";
            return false;
        }

        JsonPtr entry = JsonValue::makeObject();
        entry->set("kind", JsonValue::makeString(kind));
        entry->set("name", JsonValue::makeString(name));
        entry->set("file", JsonValue::makeString(file));
        entry->set("format", JsonValue::makeString(format));
        entry->set("sha256", JsonValue::makeString(sha256Hex(raw)));
        assetList->push(std::move(entry));
    }

    if (!buildPak(textures, sounds, pak, err)) return false;

    sidecar = JsonValue::makeObject();
    sidecar->set("game", JsonValue::makeString(game));
    sidecar->set("label", JsonValue::makeString(label));
    sidecar->set("version", JsonValue::makeString(version));
    sidecar->set("pak", JsonValue::makeString(game + "_" + label + ".pak"));
    sidecar->set("sha256", JsonValue::makeString(sha256Hex(pak)));
    sidecar->set("bytes", JsonValue::makeInt(static_cast<int64_t>(pak.size())));
    sidecar->set("textures", JsonValue::makeInt(static_cast<int64_t>(textures.size())));
    sidecar->set("sounds", JsonValue::makeInt(static_cast<int64_t>(sounds.size())));
    sidecar->set("assets", std::move(assetList));
    return true;
}

bool writeModPak(const std::string& dir, std::string& err) {
    std::vector<uint8_t> manifest;
    if (!readFileBytes(pathJoin(dir, "manifest.json"), manifest)) {
        err = "cannot read " + pathJoin(dir, "manifest.json");
        return false;
    }
    std::string text(manifest.begin(), manifest.end());
    std::vector<uint8_t> pak;
    JsonPtr sidecar;
    if (!buildModPak(dir, text, pak, sidecar, err)) return false;

    std::string stem = sidecar->getString("pak");
    std::string pakPath = pathJoin(dir, stem);
    if (!writeFileBytes(pakPath, pak)) { err = "cannot write " + pakPath; return false; }
    std::string jsonPath = pathJoin(dir, stem.substr(0, stem.size() - 4) + ".json");
    std::string jsonText = sidecar->dump();
    jsonText += "\n";
    if (!writeFileBytes(jsonPath, std::vector<uint8_t>(jsonText.begin(), jsonText.end()))) {
        err = "cannot write " + jsonPath;
        return false;
    }
    return true;
}

} // namespace ctfak
