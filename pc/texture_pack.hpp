#pragma once
// PCSX2 texture packs. A pack names each replacement after the texture that it
// stands for: the hash of its bytes in graphics memory, the hash of its palette
// and a word with the format and size. This header reads those names, so packs
// made for the disc work here without conversion.
#include <algorithm>
#include <array>
#include <bit>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace texture_pack {

// XXH3-64 with the default secret and no seed, the hash that names the files.
// Algorithm and secret: xxHash, Copyright (C) 2012-2023 Yann Collet, BSD 2-Clause.
namespace xxh3 {
inline constexpr std::array<std::uint64_t, 24> words = {
    0xbe4ba423396cfeb8ull, 0x1cad21f72c81017cull, 0xdb979083e96dd4deull, 0x1f67b3b7a4a44072ull,
    0x78e5c0cc4ee679cbull, 0x2172ffcc7dd05a82ull, 0x8e2443f7744608b8ull, 0x4c263a81e69035e0ull,
    0xcb00c391bb52283cull, 0xa32e531b8b65d088ull, 0x4ef90da297486471ull, 0xd8acdea946ef1938ull,
    0x3f349ce33f76faa8ull, 0x1d4f0bc7c7bbdcf9ull, 0x3159b4cd4be0518aull, 0x647378d9c97e9fc8ull,
    0xc3ebd33483acc5eaull, 0xeb6313faffa081c5ull, 0x49daf0b751dd0d17ull, 0x9e68d429265516d3ull,
    0xfca1477d58be162bull, 0xce31d07ad1b8f88full, 0x280416958f3acb45ull, 0x7e404bbbcafbd7afull};
inline constexpr std::uint64_t p32_1 = 0x9E3779B1u, p32_2 = 0x85EBCA77u, p32_3 = 0xC2B2AE3Du,
                               p64_1 = 0x9E3779B185EBCA87ull, p64_2 = 0xC2B2AE3D27D4EB4Full,
                               p64_3 = 0x165667B19E3779F9ull, p64_4 = 0x85EBCA77C2B2AE63ull,
                               p64_5 = 0x27D4EB2F165667C5ull;

inline std::uint64_t read(const void *p) {
    std::uint64_t v;
    std::memcpy(&v, p, 8);
    return v;
}
inline const std::uint8_t *secret() { return reinterpret_cast<const std::uint8_t *>(words.data()); }
inline std::uint64_t fold(std::uint64_t a, std::uint64_t b) {
    const auto product = static_cast<unsigned __int128>(a) * b;
    return static_cast<std::uint64_t>(product) ^ static_cast<std::uint64_t>(product >> 64);
}
inline std::uint64_t finish(std::uint64_t h) {
    h = (h ^ (h >> 37)) * 0x165667919E3779F9ull;
    return h ^ (h >> 32);
}
inline std::uint64_t mix(const std::uint8_t *in, std::size_t key) {
    return fold(read(in) ^ read(secret() + key), read(in + 8) ^ read(secret() + key + 8));
}
inline void stripe(std::uint64_t *acc, const std::uint8_t *in, const std::uint8_t *key) {
    for (int i = 0; i < 8; ++i) {
        const auto value = read(in + 8 * i), keyed = value ^ read(key + 8 * i);
        acc[i ^ 1] += value;
        acc[i] += (keyed & 0xFFFFFFFFu) * (keyed >> 32);
    }
}

// Textures and palettes hold at least 17 bytes. Shorter inputs have no name.
inline std::uint64_t hash(const std::uint8_t *in, std::size_t size) {
    if (size <= 16) return 0;
    std::uint64_t h = size * p64_1;
    if (size <= 128) {
        for (std::size_t i = (size - 1) / 32 + 1; i-- > 0;)
            h += mix(in + 16 * i, 32 * i) + mix(in + size - 16 * (i + 1), 32 * i + 16);
        return finish(h);
    }
    if (size <= 240) {
        for (std::size_t i = 0; i < 8; ++i) h += mix(in + 16 * i, 16 * i);
        h = finish(h);
        for (std::size_t i = 8; i < size / 16; ++i) h += mix(in + 16 * i, 16 * (i - 8) + 3);
        return finish(h + mix(in + size - 16, 136 - 17));
    }
    constexpr std::size_t block = 1024, keys = sizeof words;
    std::uint64_t acc[8] = {p32_3, p64_1, p64_2, p64_3, p64_4, p32_2, p64_5, p32_1};
    const std::size_t blocks = (size - 1) / block;
    for (std::size_t b = 0; b < blocks; ++b) {
        for (std::size_t n = 0; n < 16; ++n) stripe(acc, in + b * block + n * 64, secret() + 8 * n);
        for (int i = 0; i < 8; ++i)
            acc[i] = (acc[i] ^ (acc[i] >> 47) ^ read(secret() + keys - 64 + 8 * i)) * p32_1;
    }
    for (std::size_t n = 0; n < (size - 1 - blocks * block) / 64; ++n)
        stripe(acc, in + blocks * block + n * 64, secret() + 8 * n);
    stripe(acc, in + size - 64, secret() + keys - 64 - 7);
    for (int i = 0; i < 4; ++i)
        h += fold(acc[2 * i] ^ read(secret() + 11 + 16 * i), acc[2 * i + 1] ^ read(secret() + 19 + 16 * i));
    return finish(h);
}
} // namespace xxh3

struct Name {
    std::uint64_t texture = 0, palette = 0;
    std::uint32_t bits = 0; // pixel format, log2 width and height, TCC, TEXA
    bool operator==(const Name &) const = default;
};
struct NameHash {
    std::size_t operator()(const Name &n) const {
        return static_cast<std::size_t>(n.texture ^ (n.palette * 0x9E3779B97F4A7C15ull) ^ n.bits);
    }
};

// <texture>-<palette>-<bits>.<ext>, or <texture>-<bits>.<ext> without a palette.
// Older versions of PCSX2 leave out leading zeros.
inline bool parse(std::string_view stem, Name &name) {
    std::uint64_t part[3] = {};
    int parts = 0;
    while (parts < 3) {
        const auto dash = stem.find('-');
        const auto field = stem.substr(0, dash);
        if (field.empty() || field.size() > 16) return false;
        for (const char c : field) {
            const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                            : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (digit < 0) return false;
            part[parts] = part[parts] << 4 | static_cast<unsigned>(digit);
        }
        ++parts;
        if (dash == stem.npos) break;
        stem.remove_prefix(dash + 1);
        if (parts == 3) return false;
    }
    if (parts < 2 || part[parts - 1] >> 32) return false;
    name = {part[0], parts == 3 ? part[1] : 0, static_cast<std::uint32_t>(part[parts - 1])};
    return true;
}

struct Image {
    std::uint32_t width = 0, height = 0;
    std::vector<std::uint32_t> pixels; // R, G, B, A from the low byte. Alpha as the GS has it: 128 is opaque.
};

// The block formats of DDS files. Every decoder fills 16 pixels in rows of four.
namespace blocks {
using Pixels = std::array<std::uint32_t, 16>;
inline std::uint32_t pack(unsigned r, unsigned g, unsigned b, unsigned a) { return r | g << 8 | b << 16 | a << 24; }
inline std::uint64_t word(const std::uint8_t *p) { return xxh3::read(p); }

// `cutout`: BC1 alone has blocks with three colors and a transparent one.
inline void colors(const std::uint8_t *p, Pixels &out, bool cutout) {
    const auto bits = word(p);
    unsigned c[4][3];
    for (int i = 0; i < 2; ++i) {
        const unsigned v = bits >> (16 * i) & 0xFFFF, r = v >> 11, g = v >> 5 & 63, b = v & 31;
        c[i][0] = r << 3 | r >> 2, c[i][1] = g << 2 | g >> 4, c[i][2] = b << 3 | b >> 2;
    }
    const bool three = cutout && (bits & 0xFFFF) <= (bits >> 16 & 0xFFFF);
    for (int k = 0; k < 3; ++k) {
        c[2][k] = three ? (c[0][k] + c[1][k]) / 2 : (2 * c[0][k] + c[1][k]) / 3;
        c[3][k] = three ? 0 : (c[0][k] + 2 * c[1][k]) / 3;
    }
    for (int i = 0; i < 16; ++i) {
        const auto n = bits >> (32 + 2 * i) & 3;
        out[i] = pack(c[n][0], c[n][1], c[n][2], three && n == 3 ? 0 : 255);
    }
}
inline void bc1(const std::uint8_t *p, Pixels &out) { colors(p, out, true); }
inline void bc2(const std::uint8_t *p, Pixels &out) {
    colors(p + 8, out, false);
    for (int i = 0; i < 16; ++i)
        out[i] = (out[i] & 0xFFFFFF) | static_cast<std::uint32_t>(word(p) >> (4 * i) & 15) * 17 << 24;
}
inline void bc3(const std::uint8_t *p, Pixels &out) {
    colors(p + 8, out, false);
    unsigned a[8] = {p[0], p[1]};
    const unsigned steps = a[0] > a[1] ? 7 : 5;
    for (unsigned i = 1; i < steps; ++i) a[i + 1] = ((steps - i) * a[0] + i * a[1]) / steps;
    if (steps == 5) a[6] = 0, a[7] = 255;
    for (int i = 0; i < 16; ++i) out[i] = (out[i] & 0xFFFFFF) | a[word(p) >> (16 + 3 * i) & 7] << 24;
}

struct Bits {
    std::uint64_t lo, hi;
    unsigned take(unsigned n) {
        if (!n) return 0;
        const auto v = static_cast<unsigned>(lo & ((1u << n) - 1));
        lo = lo >> n | hi << (64 - n);
        hi >>= n;
        return v;
    }
};
inline constexpr std::uint16_t two[64] = {
    0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8,
    0xff00, 0xfff0, 0xf000, 0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110,
    0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c, 0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696,
    0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660, 0x0272, 0x04e4, 0x4e40, 0x2720,
    0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22};
inline constexpr std::uint32_t three[64] = {
    0xaa685050, 0x6a5a5040, 0x5a5a4200, 0x5450a0a8, 0xa5a50000, 0xa0a05050, 0x5555a0a0, 0x5a5a5050,
    0xaa550000, 0xaa555500, 0xaaaa5500, 0x90909090, 0x94949494, 0xa4a4a4a4, 0xa9a59450, 0x2a0a4250,
    0xa5945040, 0x0a425054, 0xa5a5a500, 0x55a0a0a0, 0xa8a85454, 0x6a6a4040, 0xa4a45000, 0x1a1a0500,
    0x0050a4a4, 0xaaa59090, 0x14696914, 0x69691400, 0xa08585a0, 0xaa821414, 0x50a4a450, 0x6a5a0200,
    0xa9a58000, 0x5090a0a8, 0xa8a09050, 0x24242424, 0x00aa5500, 0x24924924, 0x24499224, 0x50a50a50,
    0x500aa550, 0xaaaa4444, 0x66660000, 0xa5a0a5a0, 0x50a050a0, 0x69286928, 0x44aaaa44, 0x66666600,
    0xaa444444, 0x54a854a8, 0x95809580, 0x96969600, 0xa85454a8, 0x80959580, 0xaa141414, 0x96960000,
    0xaaaa1414, 0xa05050a0, 0xa0a5a5a0, 0x96000000, 0x40804080, 0xa9a8a9a8, 0xaaaaaa44, 0x2a4a5254};
inline constexpr std::uint8_t anchor[3][64] = {
    {15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2,  8, 2, 2,  8,
     8,  15, 2,  8,  2,  2,  8,  8,  2,  2,  15, 15, 6,  8,  2,  8,  15, 15, 2, 8, 2,  2,
     2,  15, 15, 6,  6,  2,  6,  8,  15, 15, 2,  2,  15, 15, 15, 15, 15, 2,  2, 15},
    {3, 3, 15, 15, 8, 3, 15, 15, 8,  8,  6,  6,  6,  5, 3,  3, 3, 3, 8, 15, 3, 3,
     6, 10, 5, 8, 8, 6, 8, 5, 15, 15, 8,  15, 3, 5, 6, 10, 8, 15, 15, 3, 15, 5,
     15, 15, 15, 15, 3, 15, 5, 5, 5, 8,  5,  10, 5, 10, 8, 13, 15, 12, 3, 3},
    {15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3, 15, 8,
     15, 8, 3, 15, 6, 10, 15, 15, 10, 8, 15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15,
     3, 6, 6, 8, 15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8}};
inline unsigned weight(unsigned bits, unsigned i) {
    constexpr std::uint8_t w[] = {0, 21, 43, 64, 0, 9, 18, 27, 37, 46, 55, 64, 0, 4,
                                  9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    return w[(1u << bits) - 4 + i];
}
inline void bc7(const std::uint8_t *p, Pixels &out) {
    struct Mode {
        std::uint8_t subsets, partition, rotation, select, color, alpha, own, shared, index, second;
    };
    static constexpr Mode modes[8] = {{3, 4, 0, 0, 4, 0, 1, 0, 3, 0}, {2, 6, 0, 0, 6, 0, 0, 1, 3, 0},
                                      {3, 6, 0, 0, 5, 0, 0, 0, 2, 0}, {2, 6, 0, 0, 7, 0, 1, 0, 2, 0},
                                      {1, 0, 2, 1, 5, 6, 0, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 0, 2, 2},
                                      {1, 0, 0, 0, 7, 7, 1, 0, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 0, 2, 0}};
    out.fill(0);
    if (!p[0]) return;
    Bits in{word(p), word(p + 8)};
    const unsigned number = std::countr_zero(p[0]);
    in.take(number + 1);
    const Mode m = modes[number];
    const unsigned partition = in.take(m.partition), rotation = in.take(m.rotation), swapped = in.take(m.select);
    const unsigned ends = m.subsets * 2u;
    unsigned e[6][4];
    for (int c = 0; c < 4; ++c)
        for (unsigned i = 0; i < ends; ++i) e[i][c] = c < 3 ? in.take(m.color) : in.take(m.alpha);
    unsigned extra[6] = {};
    for (unsigned i = 0; i < ends; ++i)
        extra[i] = m.own ? in.take(1) : !m.shared ? 0 : i & 1 ? extra[i - 1] : in.take(1);
    for (unsigned i = 0; i < ends; ++i)
        for (int c = 0; c < 4; ++c) {
            unsigned bits = c < 3 ? m.color : m.alpha;
            if (!bits) {
                e[i][c] = 255;
                continue;
            }
            if (m.own || m.shared) e[i][c] = e[i][c] << 1 | extra[i], ++bits;
            e[i][c] = (e[i][c] << (8 - bits) | (e[i][c] << (8 - bits)) >> bits) & 255;
        }
    const auto subset = [&](unsigned i) {
        return m.subsets == 1 ? 0u : m.subsets == 2 ? two[partition] >> i & 1u : three[partition] >> (2 * i) & 3u;
    };
    unsigned index[2][16] = {};
    for (unsigned i = 0; i < 16; ++i) {
        const bool first = !i || (m.subsets == 2 && i == anchor[0][partition]) ||
                           (m.subsets == 3 && (i == anchor[1][partition] || i == anchor[2][partition]));
        index[0][i] = in.take(m.index - first);
    }
    if (m.second)
        for (unsigned i = 0; i < 16; ++i) index[1][i] = in.take(m.second - !i);
    for (unsigned i = 0; i < 16; ++i) {
        const auto *a = e[2 * subset(i)], *b = e[2 * subset(i) + 1];
        const unsigned color = swapped ? weight(m.second, index[1][i]) : weight(m.index, index[0][i]);
        const unsigned alpha = !m.second || swapped ? weight(m.index, index[0][i]) : weight(m.second, index[1][i]);
        unsigned v[4];
        for (int c = 0; c < 4; ++c) {
            const unsigned w = c < 3 ? color : alpha;
            v[c] = ((64 - w) * a[c] + w * b[c] + 32) >> 6;
        }
        if (rotation) std::swap(v[3], v[rotation - 1]);
        out[i] = pack(v[0], v[1], v[2], v[3]);
    }
}
} // namespace blocks

// The first level of a DDS file: BC1 to BC3, BC7 or 32 bits a pixel.
inline bool dds(const std::vector<std::uint8_t> &file, Image &out) {
    const auto at = [&](std::size_t p) {
        std::uint32_t v;
        std::memcpy(&v, file.data() + p, 4);
        return v;
    };
    if (file.size() < 128 || at(0) != 0x20534444) return false;
    out.height = at(12), out.width = at(16);
    if (!out.width || !out.height || out.width > 8192 || out.height > 8192) return false;
    std::size_t start = 128;
    void (*decode)(const std::uint8_t *, blocks::Pixels &) = nullptr;
    unsigned bytes = 16;
    bool bgr = false, opaque = false;
    if (at(80) & 4) {
        const auto code = at(84);
        const auto dxgi = code == 0x30315844 && file.size() >= 148 ? at(128) : 0; // "DX10"
        if (dxgi) start = 148;
        if (code == 0x31545844 || dxgi == 71 || dxgi == 72) decode = blocks::bc1, bytes = 8;
        else if (code == 0x33545844 || dxgi == 74 || dxgi == 75) decode = blocks::bc2;
        else if (code == 0x35545844 || dxgi == 77 || dxgi == 78) decode = blocks::bc3;
        else if (dxgi == 98 || dxgi == 99) decode = blocks::bc7;
        else if (dxgi == 87 || dxgi == 91) bgr = true;
        else if (dxgi != 28 && dxgi != 29) return false;
    } else {
        if (at(88) != 32 || at(96) != 0xFF00 || (at(92) != 0xFF && at(92) != 0xFF0000)) return false;
        bgr = at(92) != 0xFF;
        opaque = !at(104);
    }
    out.pixels.resize(std::size_t(out.width) * out.height);
    if (!decode) {
        if (file.size() - start < out.pixels.size() * 4) return false;
        std::memcpy(out.pixels.data(), file.data() + start, out.pixels.size() * 4);
        for (auto &v : out.pixels) {
            if (bgr) v = (v & 0xFF00FF00) | (v & 0xFF) << 16 | (v >> 16 & 0xFF);
            if (opaque) v = (v & 0xFFFFFF) | 0x80000000;
        }
        return true;
    }
    const std::uint32_t columns = (out.width + 3) / 4, rows = (out.height + 3) / 4;
    if (file.size() - start < std::size_t(columns) * rows * bytes) return false;
    const auto *p = file.data() + start;
    blocks::Pixels block;
    for (std::uint32_t y = 0; y < out.height; y += 4)
        for (std::uint32_t x = 0; x < out.width; x += 4, p += bytes) {
            decode(p, block);
            const auto wide = std::min(4u, out.width - x);
            for (std::uint32_t row = 0; row < std::min(4u, out.height - y); ++row)
                std::copy_n(&block[row * 4], wide, &out.pixels[std::size_t(y + row) * out.width + x]);
        }
    return true;
}

// The mean of a source box for every pixel. Transparent pixels do not color their neighbors.
inline Image resized(const Image &from, std::uint32_t width, std::uint32_t height) {
    Image to{width, height, std::vector<std::uint32_t>(std::size_t(width) * height)};
    for (std::uint32_t y = 0; y < height; ++y) {
        const auto y0 = std::uint64_t(y) * from.height / height;
        const auto y1 = std::max(y0 + 1, std::uint64_t(y + 1) * from.height / height);
        for (std::uint32_t x = 0; x < width; ++x) {
            const auto x0 = std::uint64_t(x) * from.width / width;
            const auto x1 = std::max(x0 + 1, std::uint64_t(x + 1) * from.width / width);
            std::uint64_t sum[3] = {}, plain[3] = {}, alpha = 0;
            for (auto sy = y0; sy < y1; ++sy)
                for (auto sx = x0; sx < x1; ++sx) {
                    const auto v = from.pixels[sy * from.width + sx];
                    const auto a = v >> 24;
                    for (int c = 0; c < 3; ++c) {
                        const auto part = v >> (8 * c) & 255;
                        sum[c] += std::uint64_t(part) * a, plain[c] += part;
                    }
                    alpha += a;
                }
            const auto count = (y1 - y0) * (x1 - x0);
            std::uint32_t v = static_cast<std::uint32_t>((alpha + count / 2) / count) << 24;
            for (int c = 0; c < 3; ++c)
                v |= static_cast<std::uint32_t>(alpha ? (sum[c] + alpha / 2) / alpha : (plain[c] + count / 2) / count)
                     << (8 * c);
            to.pixels[std::size_t(y) * width + x] = v;
        }
    }
    return to;
}

// Leaves and railings are either clear or opaque, and the game draws them without
// blending. Enlarging and compressing such an image leaves faint texels on its edges,
// and block compression mixes the black of clear texels into the opaque ones beside
// them. Both show as black dots. Compare the image with the game's texture: drop what
// is less than half opaque and restore edges that are darker than any color nearby.
inline void cut_out(Image &image, const std::vector<std::uint32_t> &original, std::uint32_t width, std::uint32_t height) {
    if (original.size() != std::size_t(width) * height) return;
    bool clear = false;
    for (const auto v : original) {
        const auto alpha = v >> 24;
        if (alpha && alpha < 64) return; // soft edges, a glow or smoke
        clear |= !alpha;
    }
    if (!clear) return;
    const auto light = [](std::uint32_t v) { return (v & 255) * 2 + (v >> 8 & 255) * 5 + (v >> 16 & 255); };
    for (std::uint32_t top = 0; top < image.height; top += 4)
        for (std::uint32_t left = 0; left < image.width; left += 4) {
            bool edge = false;
            const auto bottom = std::min(top + 4, image.height), right = std::min(left + 4, image.width);
            for (auto y = top; y < bottom; ++y)
                for (auto x = left; x < right; ++x) {
                    auto &v = image.pixels[std::size_t(y) * image.width + x];
                    if (v >> 24 < 64) v = 0, edge = true;
                }
            if (!edge) continue;
            for (auto y = top; y < bottom; ++y)
                for (auto x = left; x < right; ++x) {
                    auto &v = image.pixels[std::size_t(y) * image.width + x];
                    if (!v) continue;
                    const auto ox = static_cast<std::uint32_t>(std::uint64_t(x) * width / image.width);
                    const auto oy = static_cast<std::uint32_t>(std::uint64_t(y) * height / image.height);
                    unsigned sum[3] = {}, count = 0, darkest = ~0u;
                    for (auto j = oy - std::min(oy, 1u); j <= std::min(oy + 1, height - 1); ++j)
                        for (auto i = ox - std::min(ox, 1u); i <= std::min(ox + 1, width - 1); ++i) {
                            const auto o = original[std::size_t(j) * width + i];
                            if (!(o >> 24)) continue;
                            for (int c = 0; c < 3; ++c) sum[c] += o >> (8 * c) & 255;
                            darkest = std::min(darkest, light(o));
                            ++count;
                        }
                    if (count && light(v) * 4 < darkest * 3)
                        v = (v & 0xFF000000) | sum[0] / count | sum[1] / count << 8 | sum[2] / count << 16;
                }
        }
}

// What the renderer stores: the replacement at 2^shift times the original size,
// then every halving down to the original size, one after the other.
struct Levels {
    unsigned shift = 0;
    std::vector<std::uint32_t> words;
};
inline Levels levels(Image image, std::uint32_t width, std::uint32_t height) {
    Levels out;
    while (out.shift < 3 && (width << (out.shift + 1)) <= image.width && (height << (out.shift + 1)) <= image.height)
        ++out.shift;
    const auto wide = width << out.shift, high = height << out.shift;
    if (image.width != wide || image.height != high) image = resized(image, wide, high);
    for (unsigned level = 0;; ++level) {
        out.words.insert(out.words.end(), image.pixels.begin(), image.pixels.end());
        if (level == out.shift) return out;
        image = resized(image, image.width / 2, image.height / 2);
    }
}

// Reads and decodes files beside the game, so a new scene never waits for the disk.
class Loader {
  public:
    using Decode = std::function<bool(const std::filesystem::path &, Image &)>;
    struct Request {
        std::uint32_t id;
        std::filesystem::path file;
        std::uint32_t width, height;
        std::vector<std::uint32_t> original; // the game's own texture, or nothing if it has no clear texels
    };
    struct Result {
        std::uint32_t id;
        Levels image; // no words: the file cannot be used
    };

    ~Loader() {
        {
            std::lock_guard lock(mutex_);
            closing_ = true;
        }
        wake_.notify_all();
        for (auto &t : threads_) t.join();
    }
    // `png` decodes a PNG file with its alpha unchanged.
    void start(Decode png) {
        png_ = std::move(png);
        try {
            while (threads_.size() < 2) threads_.emplace_back(&Loader::run, this);
        } catch (const std::system_error &) {
        }
    }
    bool running() const { return !threads_.empty(); }
    void ask(Request r) {
        {
            std::lock_guard lock(mutex_);
            waiting_.push_back(std::move(r));
        }
        wake_.notify_one();
    }
    // One finished file at a time, in the order they finished.
    bool take(Result &out) {
        std::lock_guard lock(mutex_);
        if (done_.empty()) return false;
        out = std::move(done_.front());
        done_.pop_front();
        return true;
    }

  private:
    Levels read(const Request &r) const {
        Image image;
        if (r.file.extension() == ".png") {
            if (!png_(r.file, image)) return {};
        } else {
            std::ifstream in(r.file, std::ios::binary | std::ios::ate);
            const auto size = in ? static_cast<std::streamoff>(in.tellg()) : 0;
            if (size <= 0 || size > (256 << 20)) return {};
            std::vector<std::uint8_t> file(static_cast<std::size_t>(size));
            in.seekg(0);
            if (!in.read(reinterpret_cast<char *>(file.data()), size) || !dds(file, image)) return {};
        }
        if (image.width < r.width || image.height < r.height) return {};
        cut_out(image, r.original, r.width, r.height);
        return levels(std::move(image), r.width, r.height);
    }
    void run() {
        std::unique_lock lock(mutex_);
        for (;;) {
            wake_.wait(lock, [this] { return closing_ || !waiting_.empty(); });
            if (closing_) return;
            const auto r = std::move(waiting_.front());
            waiting_.pop_front();
            lock.unlock();
            Result result{r.id, {}};
            try {
                result.image = read(r);
            } catch (const std::exception &) {
                result.image = {};
            }
            lock.lock();
            done_.push_back(std::move(result));
        }
    }

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Request> waiting_;
    std::deque<Result> done_;
    std::vector<std::thread> threads_;
    Decode png_;
    bool closing_ = false;
};

// Every usable file below a folder. The first of two files with one name wins.
template <class Add> std::size_t scan(const std::filesystem::path &folder, Add add) {
    std::size_t count = 0;
    std::error_code error;
    using Walk = std::filesystem::recursive_directory_iterator;
    for (Walk it(folder, std::filesystem::directory_options::skip_permission_denied, error), end; !error && it != end;
         it.increment(error)) {
        std::error_code ignored;
        const auto extension = it->path().extension();
        if ((extension != ".dds" && extension != ".png") || !it->is_regular_file(ignored)) continue;
        std::string stem;
        const auto file = it->path().stem();
        for (const auto c : file.native()) stem += c < 128 ? static_cast<char>(c) : '?';
        Name name;
        if (parse(stem, name)) count += add(name, it->path());
    }
    return count;
}

} // namespace texture_pack
