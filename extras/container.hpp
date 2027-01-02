#pragma once
#include "archive.hpp"
#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include <string_view>

namespace extras {
inline View part(View data, size_t offset, size_t count) {
    require(offset <= data.size() && count <= data.size() - offset, "Invalid cartridge table.");
    return data.subspan(offset, count);
}
inline uint16_t word(View data, size_t at) {
    auto s = part(data, at, 2);
    return uint16_t(s[0] | s[1] << 8);
}
inline uint32_t number(View data, size_t at) {
    return word(data, at) | (uint32_t(word(data, at + 2)) << 16);
}
inline std::string_view chars(View bytes) {
    return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}
inline std::string_view text(View data) {
    auto s = chars(data);
    return s.substr(0, s.find('\0'));
}

struct Output {
    Bytes bytes;
    void raw(View data) { bytes.insert(bytes.end(), data.begin(), data.end()); }
    void fixed(std::string_view s, size_t size) {
        require(s.size() <= size, "String exceeds its field.");
        bytes.insert(bytes.end(), s.begin(), s.end());
        bytes.insert(bytes.end(), size - s.size(), 0);
    }
    void u16(uint32_t n) {
        require(n <= 65535, "Value exceeds a 16-bit field.");
        bytes.push_back(uint8_t(n));
        bytes.push_back(uint8_t(n >> 8));
    }
    void u32(uint32_t n) {
        u16(n & 65535);
        u16(n >> 16);
    }
};

using Blocks = std::map<uint32_t, View>;
inline void readTable(Blocks &entries, View data) {
    require(chars(part(data, 0, 4)) == "MPT0" && number(data, 4) == data.size(), "Invalid message container.");
    auto base = number(data, 8), count = number(data, 16);
    size_t begin = number(data, 20), start = begin + number(data, 24);
    for (size_t i = 0; i < count; ++i) {
        size_t at = begin + 6 * i;
        entries[base + word(data, at)] = part(data, start + word(data, at + 4) * 4, word(data, at + 2));
    }
}

// All views borrow a verified cartridge. No names or paths are extracted.
struct Files {
    std::map<std::string, View> index;
    explicit Files(const Cartridge &source) {
        auto &data = source.data;
        size_t tree = number(data, 64), fat = number(data, 72);
        auto visit = [&](auto &&self, unsigned id, const std::string &prefix) -> void {
            size_t directory = tree + 8 * (id & 4095);
            size_t at = tree + number(data, directory), entry = word(data, directory + 4);
            while (auto type = data.at(at++)) {
                size_t n = type & 127;
                std::string path = prefix + std::string(chars(part(data, at, n)));
                at += n;
                if (type & 128) {
                    self(self, word(data, at), path + "/");
                    at += 2;
                } else {
                    size_t offset = fat + 8 * entry++;
                    size_t first = number(data, offset);
                    index[path] = part(data, first, number(data, offset + 4) - first);
                }
            }
        };
        visit(visit, 0, "");
    }
    View level(const std::string &name) const {
        return index.at("data/LEVELDATA/dq5ds_" + name + ".dat");
    }
    Blocks messages(const std::string &locale) const {
        Blocks entries;
        auto prefix = "data/MESS5/" + locale + "/";
        for (auto &[path, data] : index)
            if (path.starts_with(prefix))
                readTable(entries, data);
        return entries;
    }
    static void icon(Output &out, const Blocks &tiles, unsigned index, unsigned side) {
        auto colors = part(tiles.at(9999), 0, 512);
        auto pixels = part(tiles.at(index), 0, side * side);
        for (unsigned y = 0; y < side; ++y)
            for (unsigned x = 0; x < side; ++x) {
                auto id = pixels[(y / 8 * (side / 8) + x / 8) * 64 + (y % 8) * 8 + x % 8];
                auto value = word(colors, 2 * id);
                for (int shift : {0, 5, 10})
                    out.bytes.push_back(((value >> shift) & 31) * 255 / 31);
                out.bytes.push_back(id ? 255 : 0);
            }
    }
    void portraits(Output &out) const {
        Blocks faces;
        readTable(faces, index.at("data/G2D/ICON/face48.mpt"));
        for (unsigned i = 0; i < 96; ++i) icon(out, faces, i, 48);
    }
    Bytes itemIcons() const {
        Blocks tiles;
        // The 16-bit MPT word offset wraps at tile 256. This particular
        // bank is a dense sequence of 336 tiles followed by one palette.
        auto data = index.at("data/G2D/ICON/item32.mpt");
        require(number(data, 16) == 337 && number(data, 28) == 336 * 1024 + 512, "Invalid icon bank.");
        const auto first = number(data, 20) + number(data, 24);
        for (unsigned i = 0; i < 336; ++i) tiles.emplace(i, part(data, first + i * 1024, 1024));
        tiles.emplace(9999, part(data, first + 336 * 1024, 512));
        Output out;
        out.fixed("B5ICON01", 8);
        for (unsigned i = 0; i < 264; ++i)
            icon(out, tiles, i, 32);
        return std::move(out.bytes);
    }
};

struct Rules {
    Output data;
    std::vector<uint32_t> heads;
    std::set<uint32_t> brides;
    explicit Rules(const Files &files) {
        auto locations = files.level("floor_list");
        std::map<int, std::string_view> areas;
        for (size_t i = 20; i < locations.size(); i += 16)
            areas[word(locations, i)] = text(part(locations, i + 4, 12));
        areas[901] = "world";
        areas[902] = areas[903] = "fairy";
        areas[904] = "dark";
        uint8_t era = 0;
        for (std::string group : {"younen", "seinen", "sounen", "ending", "monster"}) {
            auto rows = files.level("partytalk_" + group);
            for (size_t i = 20; i < rows.size(); i += 44) {
                auto row = part(rows, i, 44);
                data.fixed(areas[word(row, 32)], 16);
                data.bytes.insert(data.bytes.end(), {era, row[38], row[34], row[35],
                                                      row[36], row[37], row[39], row[40]});
                data.raw(part(row, 28, 4));
                data.raw(part(row, 0, 28));
                heads.push_back(number(row, 4));
                if (row[38] == 7)
                    brides.insert(number(row, 4));
            }
            ++era;
        }
        require(heads.size() == 14444, "Unexpected number of party chat rules.");
    }
};
} // namespace extras
