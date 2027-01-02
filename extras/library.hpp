#pragma once
#include "dialogue.hpp"

namespace extras {
struct Font {
    Bytes bytes;
    std::map<char32_t, View> glyphs;
    // Cells of the Korean PS2 patch, which replace Japanese ones.
    std::map<char32_t, uint16_t> hangul;
    std::set<uint16_t> replaced;
    explicit Font(const File &path) : bytes(readFile(path, 80 << 20, 8)) {
        constexpr size_t stride = 3144;
        const auto end = 8 + stride * number(bytes, 4);
        require(chars(part(bytes, 0, 4)) == "BCF2" && bytes.size() >= end + 4 &&
                    bytes.size() == end + 4 + 8ull * number(bytes, end),
                "Reinstall the player to repair the companion font.");
        for (size_t offset = 8; offset < end; offset += stride)
            glyphs.emplace(number(bytes, offset), part(bytes, offset, stride));
        for (size_t offset = end + 4; offset < bytes.size(); offset += 8)
            if (word(bytes, offset) == 3) {
                hangul.emplace(number(bytes, offset + 4), word(bytes, offset + 2));
                replaced.insert(word(bytes, offset + 2));
            }
    }
    uint16_t koreanCell(char32_t u) const {
        if (auto it = hangul.find(u); it != hangul.end())
            return it->second;
        const auto cell = word(glyphs.at(u), 4);
        return replaced.contains(cell) ? 0 : cell;
    }
    std::string label(std::string_view utf8, bool korean = false) const {
        std::string result;
        for (auto u : decode(utf8)) {
            // The Korean labels may break where they have a space.
            if (u == ';' && !korean)
                continue;
            auto value = !korean ? word(glyphs.at(u), 4) : u == ';' || u == ' ' ? 0x837e : koreanCell(u);
            require(value, "Cannot encode item name.");
            if (value >= 256)
                result += char(value >> 8);
            result += char(value);
        }
        return result;
    }
};
struct Alphabet {
    std::map<char32_t, uint16_t> codes;
    explicit Alphabet(const Script &pages) {
        for (auto &[id, page] : pages)
            for (auto line : {&page.speaker, &page.line})
                for (auto u : *line)
                    if (u >= 32)
                        codes.emplace(u, 0);
        for (unsigned u = 32; u <= 126; ++u)
            codes.emplace(u, 0);
        for (unsigned u = 0x3041; u < 0x3100; ++u)
            codes.emplace(u, 0);
        for (auto u : std::u32string_view(U"\u5de6\u8a71\u76f8\u624b\u9078\u82b1\u5ac1\u5909\u66f4"))
            codes.emplace(u, 0);
        require(codes.size() <= 9000, "Too many characters in this translation.");
        uint16_t n = 16;
        for (auto &[character, id] : codes)
            id = n++;
    }
    void glyphs(Output &out, const Font &font, bool korean) const {
        for (auto &[character, id] : codes) {
            require(font.glyphs.contains(character), "Unsupported character in the companion script.");
            const auto at = out.bytes.size();
            out.raw(font.glyphs.at(character));
            if (korean) {
                const auto cell = font.koreanCell(character);
                out.bytes[at + 4] = uint8_t(cell);
                out.bytes[at + 5] = uint8_t(cell >> 8);
            }
        }
    }
    void write(Output &out, const Script &pages) const {
        size_t available = 4000000;
        for (auto &[id, page] : pages) {
            out.u32(id);
            for (auto line : {&page.speaker, &page.line}) {
                require(line->size() <= 2048 && line->size() <= available, "Companion text is too long.");
                available -= line->size();
                out.u16(uint32_t(line->size()));
                for (auto u : *line) {
                    require(u >= 32 || (u > 0 && u <= korean::afterName), "Invalid name token.");
                    out.u16(u < 32 ? u : codes.at(u));
                }
            }
        }
    }
};

inline void wardrobe(Output &out, const Files &files, const Font &font, const std::string &locale, bool korean) {
    auto raw = files.level("item_list");
    require(number(raw, 4) == 264 && number(raw, 8) == 44, "Unsupported article table.");
    auto row = [&](int index) { return part(raw, 20 + index * 44, 44); };
    // Account for a missing hat and the moved carved figure in the field inventory.
    Bytes mask(260);
    for (int i = 1; i <= 160; ++i)
        mask[i + (i >= 144)] = bool(row(i)[36] & 16);
    mask[227] = bool(row(225)[36] & 16);
    out.raw(mask);
    Blocks labels;
    readTable(labels, files.index.at("data/MENULIST/" + locale + "/b1000000.mpt"));
    for (int i = 258; i < 262; ++i) {
        auto label = text(labels.at(1000000 + i));
        auto pos = label.find(locale == "JA" ? "@1" : "@4");
        require(pos != std::string::npos, "Missing equipment label.");
        label.remove_prefix(pos + 2);
        auto visible = label.substr(0, label.find('@'));
        std::string name;
        if (locale == "ES") {
            // These labels are consumed by the patch's original bytecode.
            for (auto c : decode(visible)) {
                if (c == ';') continue;
                if (c == 0xf1) name += '{';
                else if (c == 0xed) name += '#';
                else {
                    require(c >= 32 && c < 127, "Unsupported equipment letter.");
                    name += char(c);
                }
            }
        } else name = font.label(visible, korean);
        auto item = row(i);
        require(!name.empty() && name.size() < 24 && (item[36] & 16), "Invalid equipment label.");
        if (locale != "JA") {
            for (auto &c : name)
                if (c >= 'A' && c <= 'Z')
                    c += 'a' - 'A';
            if (name[0] >= 'a' && name[0] <= 'z')
                name[0] -= 'a' - 'A';
        }
        out.fixed(name, 24);
        for (auto offset : {16, 18, 22})
            out.u16(word(item, offset));
    }
}

// Preserve cartridge IDs and encoded text, never executable data. The
// presentation layer resolves its own verified disc-to-cartridge addresses.
inline Bytes englishStory(const Files &files) {
    Blocks rows = files.messages("EN");
    for (auto &[path, bytes] : files.index)
        if (path.starts_with("data/MENULIST/EN/"))
            readTable(rows, bytes);
    Output out;
    out.fixed("B5WORDS1", 8);
    out.u32(uint32_t(rows.size()));
    for (auto [key, bytes] : rows) {
        auto s = text(bytes);
        require(s.size() <= 4096, "Unexpected English string length.");
        out.u32(key);
        out.u16(uint32_t(s.size()));
        out.fixed(s, s.size());
    }
    return std::move(out.bytes);
}

inline Bytes library(const Files &files, const Font &font, Edition edition) {
    const bool spanish = edition == Edition::spanish, korean = edition == Edition::korean;
    // The Korean patch replaces the only language of its cartridge.
    const std::string locale = edition == Edition::japanese || korean ? "JA" : spanish ? "ES" : "EN";
    Rules rules(files);
    auto messages = files.messages(locale);
    // The US cartridge lacks one Spanish conversation. Keep the same
    // speaker and topic from its English table rather than shifting IDs.
    if (spanish && !messages.contains(578106))
        messages.emplace(578106, files.messages("EN").at(578106));
    auto pages = script(messages, rules, edition);
    Alphabet alphabet(pages);
    Output out;
    out.fixed("B5TALK02", 8);
    out.u32(korean ? 3 : spanish ? 2 : edition == Edition::japanese);
    out.u32(uint32_t(rules.heads.size()));
    out.u32(uint32_t(pages.size()));
    out.u32(0); // Context links are part of the player and are shared by all editions.
    out.u32(uint32_t(alphabet.codes.size()));
    out.u32(48);
    files.portraits(out);
    out.raw(part(files.level("character_init"), 20 + 10 * 88, 88));
    out.raw(part(files.level("player_level10"), 20, 100 * 36));
    alphabet.glyphs(out, font, korean);
    out.raw(rules.data.bytes);
    alphabet.write(out, pages);
    wardrobe(out, files, font, locale, korean);
    return std::move(out.bytes);
}
} // namespace extras
