#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace companions::korean {
// The importer keeps both forms of a particle after a name, because only the
// player knows the name. 8 starts the form after a vowel, 9 the form after a
// final consonant and 10 ends the pair.
enum Particle : uint16_t { afterVowel = 8, afterConsonant, afterName };
inline bool particle(unsigned c) { return c >= afterVowel && c <= afterName; }
// Pairs never nest and always hold both forms.
inline bool balanced(const std::vector<uint16_t> &line) {
    unsigned expected = afterVowel;
    for (auto c : line)
        if (particle(c)) {
            if (c != expected)
                return false;
            expected = c == afterName ? afterVowel : c + 1;
        }
    return expected == afterVowel;
}
inline unsigned finalConsonant(uint32_t c) { return c >= 0xac00 && c <= 0xd7a3 ? (c - 0xac00) % 28 : 0; }

template <class Glyphs> std::u32string read(const Glyphs &glyphs, const uint16_t *from, const uint16_t *to) {
    std::u32string out;
    for (; from != to; ++from)
        out += *from < 16 ? U'\0' : char32_t(glyphs[*from].code);
    return out;
}
// Party Chat knows every name before it draws the line.
template <class Glyphs> void settle(std::vector<uint16_t> &line, const Glyphs &glyphs) {
    std::vector<uint16_t> out;
    for (auto at = line.begin(); at != line.end(); ++at) {
        if (*at != afterVowel) {
            out.push_back(*at);
            continue;
        }
        const auto first = at + 1, middle = std::find(first, line.end(), afterConsonant);
        const auto close = std::find(middle, line.end(), afterName);
        if (close == line.end())
            return;
        const unsigned end = out.empty() || out.back() < 16 ? 0 : finalConsonant(glyphs[out.back()].code);
        // The direction particle keeps its short form after a final L.
        constexpr unsigned rieul = 8;
        const bool direction = close - middle > 1 && glyphs[middle[1]].code == U'\uc73c';
        const bool vowel = !end || (end == rieul && direction);
        out.insert(out.end(), vowel ? first : middle + 1, vowel ? middle : close);
        at = close;
    }
    line.swap(out);
}

// Story messages go through the program of the patched PS2 game. It picks
// the particle itself from a code after the name.
inline std::string nativeParticle(std::u32string_view vowel, std::u32string_view consonant, std::u32string_view &rest) {
    struct Pair {
        std::u32string_view vowel, consonant;
        char code;
    };
    static constexpr Pair pairs[] = {{U"\ub294", U"\uc740", '\x80'}, {U"\uac00", U"\uc774", '\x81'},
                                     {U"\ub97c", U"\uc744", '\x82'}, {U"\uc640", U"\uacfc", '\x83'},
                                     {U"\uc57c", U"\uc544", '\x84'}};
    rest = {};
    for (const auto &pair : pairs)
        if (pair.vowel == vowel && pair.consonant == consonant)
            return std::string("\xea") + pair.code;
    if (vowel == U"\uc600" && consonant == U"\uc774\uc5c8")
        return "\xea\x86\xea\x88";
    // The remaining pairs only add a vowel before the same ending.
    if (consonant.size() == vowel.size() + 1 && consonant.substr(1) == vowel) {
        rest = vowel;
        if (consonant[0] == U'\uc774')
            return "\xea\x86";
        if (consonant[0] == U'\uc73c')
            return "\xea\x85";
    }
    rest = vowel;
    return {};
}

// Write a cartridge page in the form of the PS2 patch: a voice mark, the
// name before an opening bracket and words which wrap onto indented rows.
// Never pass cartridge text on as a command.
inline bool man(std::u32string_view name) {
    static constexpr std::u32string_view men[] = {U"\ub8e8\ub4dc\ub9cc", U"\uc0b0\ucd08", U"\uc2e0\ubd80",
                                                  U"\uc564\ub514", U"\uc790\ubbf8", U"\ub358\ucee8",
                                                  U"\uc624\uc9c0\ub860", U"\ud5e8\ub9ac"};
    return std::find(std::begin(men), std::end(men), name) != std::end(men);
}
template <class Library, class Page> std::string storyLine(const Library &lib, const Page &page, bool man) {
    constexpr unsigned limit = 40;
    static constexpr std::string_view debora = "\x81\x64\x81\xce\x81\x53";
    struct Word {
        std::string bytes;
        unsigned width{};
    };
    auto cell = [&](Word &word, unsigned glyph) {
        const auto &g = lib.glyphs[glyph];
        unsigned code = g.code == 0x2026 ? 0x8163 : g.sjis;
        // The patched font has separate opening and closing marks.
        const bool opening = word.bytes.empty() || word.bytes.ends_with("\x81\x75");
        if (g.code == '"')
            code = opening ? 0x8167 : 0x8168;
        if (g.code == '\'')
            code = opening ? 0x8165 : 0x8166;
        if (code < 33 || code == '@' || code == '[' || code == ']' || code == '%' ||
            (code >= 127 && (code < 0x8140 || code > 0xe9fc || (code & 255) < 64 || (code & 255) == 127)))
            code = '?';
        if (code > 255)
            word.bytes += char(code >> 8);
        word.bytes += char(code);
        word.width += code > 255 ? 2 : 1;
    };
    auto name = [](Word &word, unsigned token) {
        word.bytes += token == 1   ? std::string_view("@\x8e\xe5@")
                      : token == 2 ? std::string_view("@\x8e\x71@")
                      : token == 3 ? std::string_view("@\x96\xba@")
                                   : debora;
        word.width += token == 5 ? 6 : 8;
    };
    std::vector<Word> words(1);
    if (!page.name.empty()) {
        auto &tag = words.back();
        for (auto c : page.name) {
            if (c >= 16 && lib.glyphs[c].code == ' ') {
                tag.bytes += "\x83\x7e";
                ++tag.width;
            } else if (c >= 16)
                cell(tag, c);
            else if (c <= 3 || c == 5)
                name(tag, c);
            else
                return {};
        }
        tag.bytes += "\x81\x75";
        tag.width += 2;
    }
    for (auto at = page.line.begin(); at != page.line.end(); ++at) {
        const auto c = *at;
        if (c >= 16) {
            if (lib.glyphs[c].code == ' ')
                words.emplace_back();
            else
                cell(words.back(), c);
        } else if (c <= 3 || c == 5)
            name(words.back(), c);
        else if (c == afterVowel) {
            const auto middle = std::find(at, page.line.end(), afterConsonant);
            const auto close = std::find(middle, page.line.end(), afterName);
            if (close == page.line.end())
                return {};
            const auto *text = page.line.data();
            const auto index = [&](auto it) { return text + (it - page.line.begin()); };
            const auto first = read(lib.glyphs, index(at) + 1, index(middle));
            const auto second = read(lib.glyphs, index(middle) + 1, index(close));
            std::u32string_view rest;
            const auto code = nativeParticle(first, second, rest);
            words.back().bytes += code;
            words.back().width += unsigned(code.size());
            for (size_t i = 0; i < rest.size(); ++i)
                cell(words.back(), at[1 + i]);
            at = close;
        } else
            return {};
    }
    std::string line = page.name.empty() ? "" : man ? "@\x92\x6a@" : "@\x8f\x97@";
    unsigned width = 0;
    bool start = true;
    for (const auto &word : words) {
        if (word.bytes.empty())
            continue;
        if (!start && width + 1 + word.width > limit) {
            line += '\n';
            width = 0;
            if (!page.name.empty()) {
                line += "\x81\x40\x81\x40";
                width = 4;
            }
        } else if (!start && !line.ends_with("\x81\x75")) {
            line += "\x83\x7e";
            ++width;
        }
        line += word.bytes;
        width += word.width;
        start = false;
    }
    return start ? std::string{} : line;
}
// Battle messages of the patched game part words with a one-byte space.
inline std::string battleLine(std::string_view line) {
    std::string out;
    for (size_t i = 0, step; i < line.size(); i += step) {
        const auto lead = uint8_t(line[i]);
        step = (lead >= 0x81 && lead < 0xa0) || lead >= 0xe0 ? 2 : 1;
        const auto cell = line.substr(i, step);
        out += cell == "\x83\x7e" ? std::string_view("\x7f") : cell;
    }
    return out;
}
} // namespace companions::korean
