#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

// The caller verifies both discs. These extra FNV-1a checks lock the layout
// to the tested font members and the byte-exact result, not arbitrary mods.
inline bool addKana(std::string &englishMsf, const std::string &japaneseMsf) {
    using View = std::string_view;
    auto tag = [](View bytes) {
        std::uint64_t h = 14695981039346656037ULL;
        for (unsigned char c : bytes) h = (h ^ c) * 1099511628211ULL;
        return h;
    };
    const auto source = tag(englishMsf);
    const bool spanish = source == 0xe868e16072ad24dbULL;
    const bool italian = source == 0xac8afe1be1da2f5cULL;
    if (englishMsf.size() != (italian ? 720896 : 649216) || japaneseMsf.size() != 647584 ||
        (!spanish && !italian && source != 0x2b0db0feda7981c5ULL) || tag(japaneseMsf) != 0x55e26a605f5f0eb1ULL)
        return false;

    // Three sorted directories with 8-byte records. The last section of
    // the English file contains extra data, including place names. Keep it.
    constexpr std::size_t first = 0x330, pixels = 0x4a00, tail = 0x9cfa0;
    constexpr std::size_t tile = 24 * 24 / 2;
    auto word = [](View s, std::size_t pos, unsigned bytes) {
        std::uint32_t v = 0;
        for (unsigned i = 0; i < bytes; ++i)
            v |= std::uint32_t(static_cast<unsigned char>(s[pos + i])) << (8 * i);
        return v;
    };
    std::string result = englishMsf;
    auto put = [&](std::size_t pos, std::uint32_t value, unsigned bytes) {
        for (unsigned i = 0; i < bytes; ++i)
            result[pos + i] = static_cast<char>((value >> (8 * i)) & 255u);
    };
    struct Glyph { char width; View bitmap; };
    std::map<View, std::size_t> offsets;
    std::size_t en = first, ja = first, entry = first, next = pixels;
    for (std::size_t group = 1; group <= 3; ++group) {
        std::map<unsigned, Glyph> glyphs;
        auto read = [&](View file, std::size_t &pos, bool donor) {
            const auto count = word(file, 16 * group, 4);
            if (count > (file.size() - pos) / 8) return false;
            for (unsigned i = 0; i < count; ++i, pos += 8) {
                const auto code = word(file, pos, 2);
                const auto off = word(file, pos + 4, 4);
                if (off > file.size() - tile) return false;
                if (donor) {
                    if (group == 1 || !((code >= 0x829f && code <= 0x82f1) ||
                                        (code >= 0x8340 && code <= 0x8396))) continue;
                    // The small katakana tsu has an all-zero English menu tile.
                    const auto it = glyphs.find(code);
                    if (it != glyphs.end() && (code != 0x8362 ||
                        it->second.bitmap.find_first_not_of(char(0)) != View::npos)) continue;
                }
                glyphs[code] = {file[pos + 2], file.substr(off, tile)};
            }
            return true;
        };
        if (!read(englishMsf, en, false) || !read(japaneseMsf, ja, true)) return false;
        put(16 * group, static_cast<std::uint32_t>(glyphs.size()), 4);
        for (auto &[code, glyph] : glyphs) {
            if (entry > pixels - 8) return false;
            // Identical tiles share an offset. Both inputs stay alive and
            // unmodified while the views are used as keys.
            auto [it, fresh] = offsets.emplace(glyph.bitmap, next);
            if (fresh) {
                if (next > tail - tile) return false;
                result.replace(next, tile, glyph.bitmap);
                next += tile;
            }
            put(entry, code, 2);
            result[entry + 2] = glyph.width;
            result[entry + 3] = static_cast<char>(0xcc);
            put(entry + 4, static_cast<std::uint32_t>(it->second), 4);
            entry += 8;
        }
    }
    const auto expected = italian ? 0xc53a5f703bfa31e3ULL : spanish ? 0x6207ba7c0136a81fULL : 0x2efd731e588b3ad3ULL;
    if (tag(result) != expected) return false;
    englishMsf.swap(result);
    return true;
}
