#pragma once
#include "story_text.hpp"
#include "korean_text.hpp"
#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <map>

namespace companions {
// Temporary art on the original field and wedding rigs. Keep the appearance
// policy separate from the route, dialogue and saved character identity.
inline std::string costume(bool wedding, std::span<const uint8_t> colors) {
    if (colors.size() != 1024)
        return {};
    std::string palette(reinterpret_cast<const char *>(colors.data()), 1024);
    for (int i = 0; i < 256; ++i) {
        auto p = colors.data() + i * 4;
        int v = std::max({p[0], p[1], p[2]});
        auto dye = [&](int r, int g, int b) {
            palette[i * 4] = char(r);
            palette[i * 4 + 1] = char(g);
            palette[i * 4 + 2] = char(b);
        };
        if (wedding ? (i >= 8 && i <= 66 && i != 16 && p[0] + 32 < p[2])
                    : (i >= 92 && i < 134 && i != 110 && i != 111 && i != 130)) {
            int shade = v * v / 960;
            dye(10 + shade, 7 + shade, 14 + shade);
        } else if (wedding)
            continue;
        else if ((i >= 24 && i < 64 && i != 45) || (i >= 9 && i <= 13) || i == 15)
            dye(v * 9 / 10, v * v / 1750, v / 5);
        else if (i >= 134 && i <= 159 && p[0] + 10 < p[2])
            dye(v * 7 / 10, v / 6, v / 3);
    }
    return palette;
}
inline std::string familyColors(unsigned model, std::span<const uint8_t> colors) {
    if (model == 74 || model == 57)
        return costume(model == 57, colors);
    if ((model != 69 && model != 71) || colors.size() != 1024)
        return {};
    std::string out(reinterpret_cast<const char *>(colors.data()), colors.size());
    for (int i = 0; i < 256; ++i) {
        auto p = colors.data() + i * 4;
        // Leave blue-grey accessories, eye highlights and clothing alone.
        if (p[2] <= p[0] + 11 || p[2] <= p[1] + 4)
            continue;
        if (model == 69) {
            if (i == 58 || i == 84 || i == 90 || i == 99 || i == 101 || i == 116 || i == 117 || i == 120 ||
                i == 121 || i == 133 || i == 142 || i == 148 || i == 156 || i == 163 || i == 177 || i == 187)
                continue;
        } else if ((i >= 9 && i <= 11) || i == 13 || i == 19 || i == 22 || i == 25 || i == 28 || i == 31 ||
                   i == 48 || i == 57 || i == 80 || i == 81 || i == 111 || i == 175)
            continue;
        int shine = p[2] * p[2] / 1100 + p[0] * p[0] / 1800;
        out[4 * i] = char(9 + shine);
        out[4 * i + 1] = char(7 + shine);
        out[4 * i + 2] = char(15 + shine);
    }
    return out;
}
inline std::string guestColors(bool child, std::span<const uint8_t> colors) {
    if (!child)
        return costume(false, colors);
    if (colors.size() != 1024)
        return {};
    std::string result(reinterpret_cast<const char *>(colors.data()), 1024);
    for (unsigned i = 0; i < 1024; i += 4) {
        unsigned r = colors[i], g = colors[i + 1], b = colors[i + 2];
        if (b > r + 36 && b > g + 20) {
            auto shade = b * b / 1060;
            result[i] = char(9 + shade);
            result[i + 1] = char(6 + shade);
            result[i + 2] = char(13 + shade);
        } else if (r > g + 20 && b > g + 12 && r > b) {
            result[i] = char(r * 9 / 10);
            result[i + 1] = char(g / 3);
            result[i + 2] = char(b / 3);
        }
    }
    return result;
}

// Map only representable characters and the protagonist placeholder into
// native message markup. Never interpret a cartridge string as a command.
template <class Library>
std::map<unsigned, std::string> sceneText(const Library &lib, bool boat, bool englishDisc) {
    std::map<unsigned, std::string> out;
    auto add = [&](unsigned id) {
        if (auto translated = lib.events.find(id); translated != lib.events.end()) {
            out.emplace(id, translated->second);
            return;
        }
        auto it = lib.pages.find(id);
        if (it == lib.pages.end())
            return;
        const auto &page = it->second;
        bool father = id == 184 || id == 187 || id == 264 || id == 11432 || id == 11438 || id == 11439 ||
                      (id >= 11446 && id <= 11451) || id == 11456;
        if (lib.korean) {
            if (auto line = korean::storyLine(lib, page, father); !line.empty())
                out.emplace(id, std::move(line));
            return;
        }
        // Anonymous speakers in the English disc use a full-width marker.
        // An ASCII asterisk is a control character in these windows.
        bool anonymous = !lib.japanese && page.name.empty() && (id == 261 || id == 11426);
        std::string line = lib.japanese || anonymous ? "" : "[";
        line += father ? "@\x92\x6a@" : "@\x8f\x97@";
        unsigned col = 0;
        auto append = [&](unsigned c) {
            const auto &g = lib.glyphs[c];
            if (c == 1) {
                line += "@\x8e\xe5@";
                col += 4;
                return;
            }
            unsigned code = g.sjis;
            if (lib.spanish) {
                code = lib.spanishCell(g);
                if (code && code < 128 && code != g.sjis) {
                    line += char(code);
                    ++col;
                    return;
                }
            }
            if (code == 32 && lib.japanese)
                code = 0x8140;
            if (code < 32 || code == '@' || code == '[' || code == ']' ||
                (code >= 127 && (code < 0x8140 || code > 0xeffc || (code & 255) < 64 || (code & 255) == 127)))
                code = '?';
            if (code > 255)
                line += char(code >> 8);
            line += char(code);
            ++col;
        };
        // Match the names in the adjacent PS2 lines on the English disc.
        bool localNames = englishDisc && !lib.japanese && !lib.spanish && !lib.official;
        if (anonymous)
            line += "\x81\x96";
        else if (localNames && father)
            line += "Ludman";
        else if (localNames && id == 11454)
            line += "Flora";
        else
            for (auto c : page.name)
                append(c);
        if (lib.japanese) {
            line += "\x81\x75";
            ++col;
        } else if (!page.name.empty())
            line += ": ";
        auto message = std::span(page.line);
        if (anonymous && message.size() >= 3 && lib.glyphs[message[0]].code == '*' &&
            lib.glyphs[message[1]].code == ':' && lib.glyphs[message[2]].code == ' ')
            message = message.subspan(3);
        for (auto c : message) {
            if (lib.japanese && col + (c == 1 ? 4u : 1u) > 18) {
                line += "\n\x81\x40\x81\x40";
                col = 2;
            }
            // The Japanese field font has no U+72D9. Use its reading.
            if (lib.japanese && lib.glyphs[c].code == 0x72d9) {
                if (col > 16) {
                    line += "\n\x81\x40\x81\x40";
                    col = 2;
                }
                line += "\x82\xcb\x82\xe7";
                col += 2;
            } else
                append(c);
        }
        if (localNames && id == 11439) {
            auto at = line.find(" Nera,");
            if (at != std::string::npos)
                line.replace(at + 1, 4, "Flora");
        }
        if (lib.official && !englishDisc)
            line = story::guestLine(std::move(line));
        out.emplace(id, std::move(line));
    };
    if (boat) {
        for (unsigned id : {184, 187, 261, 264})
            add(id);
        if (out.size() != 4)
            out.clear();
    } else {
        for (unsigned id :
             {11426, 11428, 11429, 11430, 11432, 11434, 11435, 11436, 11438, 11439, 11442, 11443, 11444,
              11446, 11447, 11449, 11450, 11451, 11453, 11454, 11456, 11458, 11459, 11461, 11462})
            add(id);
    }
    return out;
}
} // namespace companions
