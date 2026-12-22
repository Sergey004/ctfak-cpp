// PNG decoder. See PngReader.h.
#include "PngReader.h"

#include "../core/Zlib.h"

#include <algorithm>
#include <cstring>

namespace ctfak {

namespace {

uint32_t be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

int bytesPerPixel(int colorType, int bitDepth) {
    int channels = (colorType == 0) ? 1 : (colorType == 2) ? 3 :
                   (colorType == 3) ? 1 : (colorType == 4) ? 2 : 4;
    return (channels * bitDepth + 7) / 8;
}

int channelsOf(int colorType) {
    return (colorType == 0) ? 1 : (colorType == 2) ? 3 :
           (colorType == 3) ? 1 : (colorType == 4) ? 2 : 4;
}

int paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

} // namespace

bool decodePng(const std::vector<uint8_t>& png, int& w, int& h,
               std::vector<uint8_t>& rgba, std::string& err) {
    w = h = 0;
    rgba.clear();
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (png.size() < 8 || std::memcmp(png.data(), sig, 8) != 0) {
        err = "not a PNG (bad signature)";
        return false;
    }

    bool haveIhdr = false, haveIend = false;
    int bitDepth = 0, colorType = -1, interlace = 0;
    std::vector<uint8_t> idat, plte;
    size_t pos = 8;
    while (pos + 12 <= png.size()) {
        uint32_t len = be32(png.data() + pos);
        const uint8_t* type = png.data() + pos + 4;
        const uint8_t* data = png.data() + pos + 8;
        if (uint64_t(pos) + 12 + len > png.size()) { err = "truncated PNG chunk"; return false; }
        if (std::memcmp(type, "IHDR", 4) == 0) {
            if (len != 13) { err = "bad IHDR length"; return false; }
            w = static_cast<int>(be32(data));
            h = static_cast<int>(be32(data + 4));
            bitDepth = data[8];
            colorType = data[9];
            if (data[10] != 0 || data[11] != 0) { err = "unsupported PNG compression/filter method"; return false; }
            interlace = data[12];
            haveIhdr = true;
        } else if (std::memcmp(type, "PLTE", 4) == 0) {
            plte.assign(data, data + len);
        } else if (std::memcmp(type, "IDAT", 4) == 0) {
            idat.insert(idat.end(), data, data + len);
        } else if (std::memcmp(type, "IEND", 4) == 0) {
            haveIend = true;
            break;
        }
        pos += 12 + len;
    }
    if (!haveIhdr) { err = "missing IHDR"; return false; }
    if (!haveIend) { err = "missing IEND"; return false; }
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192) { err = "implausible PNG dimensions"; return false; }
    if (interlace != 0) { err = "interlaced PNGs are not supported"; return false; }
    if (bitDepth != 8 && bitDepth != 16) { err = "only 8/16-bit PNGs are supported"; return false; }
    if (colorType != 0 && colorType != 2 && colorType != 3 && colorType != 4 && colorType != 6) {
        err = "unsupported PNG colour type";
        return false;
    }
    if (colorType == 3 && plte.empty()) { err = "palette PNG without PLTE"; return false; }
    if (colorType == 3 && (plte.size() % 3) != 0) { err = "malformed PLTE"; return false; }

    int bpp = bytesPerPixel(colorType, bitDepth);
    size_t rowBytes = (size_t(w) * channelsOf(colorType) * bitDepth + 7) / 8;
    std::vector<uint8_t> raw;
    try {
        raw = zlibInflate(idat, rowBytes * h + h);
    } catch (const std::exception& e) {
        err = std::string("PNG IDAT inflate failed: ") + e.what();
        return false;
    }
    if (raw.size() < rowBytes * h + h) { err = "inflated PNG data too short"; return false; }

    // Un-filter scanlines.
    std::vector<uint8_t> rows(h * rowBytes);
    const uint8_t* src = raw.data();
    uint8_t* dst = rows.data();
    for (int y = 0; y < h; ++y) {
        uint8_t filter = *src++;
        if (filter > 4) { err = "unknown PNG filter type"; return false; }
        const uint8_t* prev = y > 0 ? dst - rowBytes : nullptr;
        uint8_t* cur = dst + y * rowBytes;
        for (size_t x = 0; x < rowBytes; ++x) {
            int v = src[x];
            int a = x >= static_cast<size_t>(bpp) ? cur[x - bpp] : 0;
            int b = prev ? prev[x] : 0;
            int c = (prev && x >= static_cast<size_t>(bpp)) ? prev[x - bpp] : 0;
            switch (filter) {
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: v += paeth(a, b, c); break;
                default: break;
            }
            cur[x] = static_cast<uint8_t>(v & 0xFF);
        }
        src += rowBytes;
    }

    // Expand to 8-bit RGBA.
    rgba.resize(size_t(w) * h * 4);
    auto sample = [&](size_t row, size_t px, int ch) -> uint8_t {
        if (bitDepth == 8) return rows[row * rowBytes + px * bpp + ch];
        return rows[row * rowBytes + px * bpp + ch * 2]; // high byte of the 16-bit sample
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            uint8_t* out = &rgba[(size_t(y) * w + x) * 4];
            switch (colorType) {
                case 0: out[0] = out[1] = out[2] = sample(y, x, 0); out[3] = 255; break;
                case 2: out[0] = sample(y, x, 0); out[1] = sample(y, x, 1); out[2] = sample(y, x, 2); out[3] = 255; break;
                case 3: {
                    uint8_t idx = sample(y, x, 0);
                    if (size_t(idx) * 3 + 2 >= plte.size()) { err = "palette index out of range"; return false; }
                    out[0] = plte[idx * 3]; out[1] = plte[idx * 3 + 1]; out[2] = plte[idx * 3 + 2]; out[3] = 255;
                    break;
                }
                case 4: out[0] = out[1] = out[2] = sample(y, x, 0); out[3] = sample(y, x, 1); break;
                case 6: out[0] = sample(y, x, 0); out[1] = sample(y, x, 1); out[2] = sample(y, x, 2); out[3] = sample(y, x, 3); break;
            }
        }
    }
    return true;
}

} // namespace ctfak
