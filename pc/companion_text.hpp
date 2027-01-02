#pragma once
#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace companions {
// Optional, local text packs can change displayed words, never the game's
// conditions, speaker identity, equipment, instructions or sequence of pages.
template<class Library> struct Translation {
    using Page = typename decltype(Library::pages)::mapped_type;
    using Glyph = typename decltype(Library::glyphs)::value_type;
    using File = std::filesystem::path;
    Library &lib;
    unsigned locale;
    Translation(Library &library, unsigned target) : lib(library), locale(target) {}
    std::map<unsigned, unsigned> indexes;
    std::map<unsigned, unsigned> aliases;
    std::vector<Glyph> bank;
    static bool read(std::istream &f, auto &v) {
        return bool(f.read(reinterpret_cast<char *>(&v), sizeof(v)));
    }
    static bool regular(const File &file) {
        std::error_code ec;
        return !std::filesystem::is_symlink(file, ec) && !ec && std::filesystem::is_regular_file(file, ec);
    }
    // Read the open-font table only on the three patches with different
    // character encodings. Also use it for player-entered names without a pack.
    bool font(std::istream &in) {
        char magic[4];
        uint32_t count;
        if (!read(in, magic) || std::string_view(magic, 4) != "BCF2" || !read(in, count) ||
            !count || count > 24000)
            return false;
        bank.resize(count);
        if (!in.read(reinterpret_cast<char *>(bank.data()), sizeof(Glyph) * count))
            return false;
        for (unsigned i = 0; i < count; ++i) {
            const auto &g = bank[i];
            if (!g.advance || g.advance > 64 || g.code < 32 || g.code > 0x10ffff || !indexes.emplace(g.code, i).second)
                return false;
        }
        if (!read(in, count) || count > 32000)
            return false;
        std::map<unsigned, unsigned> names;
        for (unsigned i = 0; i < count; ++i) {
            uint16_t target, cell;
            uint32_t code;
            if (!read(in, target) || !read(in, cell) || !read(in, code) || !indexes.contains(code))
                return false;
            if (target == locale) {
                auto low = cell & 255;
                if (cell < 0x8140 || cell > 0xeffc || low < 64 || low == 127 || low > 252)
                    return false;
                aliases.try_emplace(code, cell);
                names[cell] = code;
            }
        }
        if (in.peek() != EOF || bank.size() + lib.glyphs.size() >= 65535)
            return false;
        for (auto [cell, code] : names)
            lib.codes[cell] = letter(code);
        return true;
    }
    uint16_t letter(unsigned c) {
        auto &id = letters[c];
        if (!id) {
            auto glyph = bank[indexes.at(c)];
            // Never pass a patch's Japanese alias or control syntax to
            // the message interpreter. Native cells come from our tables.
            if (aliases.contains(c))
                glyph.sjis = uint16_t(aliases.at(c));
            else if (c == ' ')
                glyph.sjis = 0x8140;
            else if (c < 0x3000 || c > 0x30ff)
                glyph.sjis = 0;
            id = uint16_t(lib.glyphs.size());
            lib.glyphs.push_back(glyph);
        }
        return id;
    }
    std::map<unsigned, uint16_t> letters;
    // The game interprets a separate bytecode for story messages. Submit
    // short, representable pages as plain glyphs with trusted separators.
    // If a page cannot be represented, the original script stays in use.
    std::string event(const Page &page) const {
        std::string text;
        unsigned columns = 0, rows = 1;
        for (const auto *p : {&page.name, &page.line}) {
            for (auto c : *p) {
                if (c >= 16 && lib.glyphs[c].code == '\n') {
                    if (++rows > 3)
                        return {};
                    text += '\n';
                    columns = 0;
                    continue;
                }
                if (c >= 1 && c <= 3) {
                    text += c == 1 ? "@\x8e\xe5@" : c == 2 ? "@\x8e\x71@" : "@\x96\xba@";
                    columns += 4;
                } else {
                    if (c < 16 || lib.glyphs[c].sjis < 0x8140)
                        return {};
                    auto cell = lib.glyphs[c].sjis;
                    text += char(cell >> 8);
                    text += char(cell);
                    ++columns;
                }
                if (columns > 18)
                    return {};
            }
            if (p == &page.name && !p->empty()) {
                text += '\n';
                columns = 0;
                ++rows;
            }
        }
        return text;
    }
    bool apply(std::istream &f) {
        char magic[8];
        uint32_t target, count;
        if (!read(f, magic) || std::string_view(magic, 8) != "B5TEXT01" ||
            !read(f, target) || target != locale + (lib.japanese ? 256u : 0u) ||
            !read(f, count) || !count || count > lib.pages.size())
            return false;
        std::map<unsigned, Page> translated;
        std::map<unsigned, std::string> native;
        std::size_t budget = 4000000;
        for (unsigned i = 0; i < count; ++i) {
            uint32_t key;
            uint16_t speaker, length;
            if (!read(f, key) || !lib.pages.contains(key) || translated.contains(key) ||
                !read(f, speaker) || speaker > 16 || !read(f, length) || !length || length > 2048 ||
                unsigned(speaker + length) > budget)
                return false;
            budget -= speaker + length;
            Page page;
            page.rtl = locale == 2;
            for (auto *t : {&page.name, &page.line}) {
                const auto &original = t == &page.name ? lib.pages.at(key).name : lib.pages.at(key).line;
                std::multiset<unsigned> tokens;
                for (auto c : original)
                    if (c < 8)
                        tokens.insert(c);
                auto n = t == &page.name ? speaker : length;
                for (unsigned j = 0; j < n; ++j) {
                    uint32_t c;
                    if (!read(f, c))
                        return false;
                    if (c >= 1 && c < 8) {
                        auto it = tokens.find(c);
                        if (it == tokens.end())
                            return false;
                        tokens.erase(it);
                        t->push_back(uint16_t(c));
                    } else if (c == 10 && t == &page.line && j && j + 1 < n) {
                        if (!letters[c]) {
                            letters[c] = uint16_t(lib.glyphs.size());
                            lib.glyphs.push_back(Glyph{10, 0, 0, {}});
                        }
                        if (t->back() == letters[c])
                            return false;
                        t->push_back(letters[c]);
                    } else if (c < 0xf0000 && indexes.contains(c))
                        t->push_back(letter(c));
                    else
                        return false;
                }
                if (!tokens.empty())
                    return false;
            }
            if (auto plain = event(page); !plain.empty())
                native.emplace(key, std::move(plain));
            translated.emplace(key, std::move(page));
        }
        if (f.peek() != EOF)
            return false;
        lib.overlay.swap(translated);
        lib.events.swap(native);
        return true;
    }
    void load(const File &file, const File &folder) {
        if (file.empty() || !regular(file))
            return;
        std::ifstream in(file, std::ios::binary);
        if (!font(in)) {
            std::fprintf(stderr, "[party] Invalid optional character map.\n");
            return;
        }
        if (folder.empty())
            return;
        auto pack = folder / (std::string("party-") + (locale == 1 ? "zh-" : locale == 2 ? "ar-" : "ko-") +
                              (lib.japanese ? "ja.btext" : "en.btext"));
        if (!regular(pack))
            return;
        std::ifstream input(pack, std::ios::binary);
        if (apply(input))
            std::fprintf(stderr, "[party] Text pack: %zu pages, %zu fit native messages.\n",
                         lib.overlay.size(), lib.events.size());
        else
            std::fprintf(stderr, "[party] Invalid text pack. Keeping cartridge text.\n");
    }
};
} // namespace companions
