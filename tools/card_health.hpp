#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <filesystem>
#include <fstream>

// Match the reader's 8 MiB card geometry and per-sector error correction.
// This checks the medium, not the game's own adventure log checksums.
namespace card_health {
inline bool readable(const unsigned char *bytes, const unsigned char *ecc) {
    unsigned columns = 0, rows = 0, odd = 0;
    for (unsigned i = 0; i < 128; ++i) {
        columns ^= bytes[i];
        unsigned parity = std::popcount(unsigned(bytes[i])) & 1;
        rows ^= i * parity;
        odd ^= parity;
    }
    unsigned column = 0x77 ^ ecc[0];
    constexpr unsigned masks[] = {0x55, 0x33, 0x0f, 0, 0xaa, 0xcc, 0xf0};
    for (unsigned bit = 0; bit < 7; ++bit)
        column ^= unsigned(std::popcount(columns & masks[bit]) & 1) << bit;
    unsigned low = 127 ^ rows ^ (odd * 127) ^ ecc[1];
    unsigned high = 127 ^ rows ^ ecc[2];
    if (!(column | low | high)) return true;
    unsigned lines = low ^ high, bits = ((column >> 4) ^ column) & 7;
    return (lines == 127 && bits == 7) || std::popcount(lines) + std::popcount(bits) == 1;
}

inline bool valid(const std::filesystem::path &path, bool allowBlank = true) {
    namespace fs = std::filesystem;
    if (fs::is_symlink(path) || !fs::is_regular_file(path) || fs::file_size(path) != 0x840000)
        return false;
    std::ifstream in(path, std::ios::binary);
    std::array<unsigned char, 528> page;
    bool blank = false;
    for (unsigned index = 0; index < 16384; ++index) {
        if (!in.read(reinterpret_cast<char *>(page.data()), page.size())) return false;
        if (!index) {
            blank = page.back() == 255;
            if (blank && !allowBlank) return false;
            constexpr char magic[] = "Sony PS2 Memory Card Format ";
            auto word = [&](int p) { return page[p] + 256 * page[p + 1]; };
            if (!blank && (std::memcmp(page.data(), magic, sizeof magic - 1) || word(40) != 512 ||
                           word(42) != 2 || word(44) != 16 || word(48) != 8192 || word(50) != 0))
                return false;
        }
        if (blank) {
            if (!std::all_of(page.begin(), page.end(), [](auto b) { return b == 255; })) return false;
        } else if (page.back() != 255) {
            for (int i = 0; i < 4; ++i)
                if (!readable(page.data() + 128 * i, page.data() + 512 + 3 * i)) return false;
        }
    }
    return true;
}
}
