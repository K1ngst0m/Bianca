#pragma once
#include "typography.hpp"
#include <fstream>
#include <unordered_map>
#include <vector>

namespace typography {
// BFT2 retains the BFT1 HD section. The final index addresses independent
// 1-bit grids by mapping ID, so two aliases can share HD ink but differ in DS.
struct FontCatalog {
    struct Entry {
        uint32_t id, mask;
        float advance;
        uint32_t flags;
    };
    struct Grid {
        uint32_t id, offset;
        float advance;
        uint16_t width, height;
    };
    static_assert(sizeof(Entry) == 16 && sizeof(Grid) == 16);
    std::vector<Entry> rows;
    std::unordered_map<unsigned, Entry> byId;
    std::unordered_map<unsigned, Grid> grids;
    std::vector<uint8_t> bits;
    unsigned count{};
    bool packed{};

    bool read(std::istream &in) {
        uint32_t header[3];
        if (!in.seekg(0).read(reinterpret_cast<char *>(header), sizeof(header))) return false;
        packed = header[0] == 0x32544642;
        count = header[1];
        if ((!packed && header[0] != 0x31544642) || !count || count > 32768 || header[2] > 65536) return false;
        rows.resize(header[2]);
        if (!in.seekg(12 + 16384ULL * count).read(reinterpret_cast<char *>(rows.data()), rows.size() * 16))
            return false;
        for (const auto &r : rows)
            if (r.mask >= count || !(r.advance >= 2 && r.advance <= 18) || r.flags > 3 ||
                !byId.emplace(r.id, r).second)
                return false;
        if (packed) {
            uint32_t n[2];
            if (!in.read(reinterpret_cast<char *>(n), 8) || n[0] > 262144 || n[1] > (64u << 20)) return false;
            for (unsigned i = 0; i < n[0]; ++i) {
                Grid g;
                if (!in.read(reinterpret_cast<char *>(&g), 16) || !g.width || !g.height || g.width > 128 ||
                    g.height > 128 || !(g.advance > 0 && g.advance <= 32) || g.offset > n[1] ||
                    ((g.width + 7u) / 8u) * g.height > n[1] - g.offset || !grids.emplace(g.id, g).second)
                    return false;
            }
            bits.resize(n[1]);
            if (!in.read(reinterpret_cast<char *>(bits.data()), bits.size())) return false;
        }
        if (in.peek() != EOF) return false;
        in.clear();
        return true;
    }
    bool hd(std::istream &in, unsigned mask, void *out) const {
        return mask < count && bool(in.seekg(12 + 16384ULL * mask).read(static_cast<char *>(out), 16384));
    }
    const Grid *grid(unsigned id) const {
        auto it = grids.find(id);
        return it == grids.end() ? nullptr : &it->second;
    }
    void unpack(const Grid &g, uint8_t *out) const {
        const unsigned stride = (g.width + 7) / 8;
        for (unsigned y = 0; y < 128; ++y) {
            const auto *row = bits.data() + g.offset + ((2 * y + 1) * g.height / 256) * stride;
            for (unsigned x = 0; x < 128; ++x) {
                const unsigned u = (2 * x + 1) * g.width / 256;
                *out++ = (row[u / 8] & (128u >> (u % 8))) ? 255 : 0;
            }
        }
    }
};
} // namespace typography
