#pragma once
#include "story_text.hpp"
#include "cartridge.hpp"
#include <string>

namespace companions {
// Preserve the original message interpreter, including party names, pauses,
// fast text, history and choice windows. A cartridge can supply glyphs but
// cannot inject PS2 control sequences.
struct FamilyText {
    const Library &lib;
    bool english;
    static constexpr std::string_view hero = "@\x8e\xe5@", son = "@\x8e\x71@", daughter = "@\x96\xba@";
    std::optional<unsigned> reaction(std::string_view area, unsigned id) const {
        auto reply = lib.cue(area, id);
        if (reply >= 500000 && lib.debora.contains(reply))
            return reply;
        return {};
    }
    bool continues(unsigned key) const { return !lib.topicStarts.contains(key) && lib.pages.contains(key); }
    std::string battle(unsigned id) const {
        auto result = (*this)(id);
        if (result.starts_with("["))
            result.erase(0, 1);
        if (result.starts_with("@\x92\x6a@") || result.starts_with("@\x8f\x97@"))
            result.erase(0, 4);
        for (size_t p = 0; (p = result.find(hero, p)) != result.npos; p += 4)
            result.replace(p, 4, "@W1@");
        return lib.korean ? korean::battleLine(result) : result;
    }
    std::string operator()(unsigned id) const {
        if (auto translated = lib.events.find(id); translated != lib.events.end())
            return translated->second;
        auto it = lib.pages.find(id);
        if (it == lib.pages.end())
            return {};
        auto &page = it->second;
        const bool listed = (id >= 9861 && id <= 9863) || id == 9868 || id == 9870;
        if (lib.korean) {
            const auto name = korean::read(lib.glyphs, page.name.data(), page.name.data() + page.name.size());
            return korean::storyLine(lib, page, listed || page.name == Text{2} || korean::man(name));
        }
        auto plain = [&](const Text &s) {
            std::string result;
            for (auto c : s) {
                if (c == 1)
                    result += hero;
                else if (c == 2)
                    result += son;
                else if (c == 3)
                    result += daughter;
                else if (c == 5)
                    result += lib.japanese ? "\x83\x66\x83\x7b\x83\x89" : "Debora";
                else {
                    auto &g = lib.glyphs[c];
                    unsigned code = lib.spanishCell(g);
                    if (g.code == 0x2026 && !lib.japanese) {
                        result += "...";
                        continue;
                    }
                    if (code == 32 && lib.japanese)
                        code = 0x8140;
                    if (code < 32 || code == '@' || code == '[' || code == ']' || code == '%' ||
                        (code >= 127 &&
                         (code < 0x8140 || code > 0xeffc || (code & 255) < 64 || (code & 255) == 127)))
                        code = '?';
                    if (code > 255)
                        result += char(code >> 8);
                    result += char(code);
                }
            }
            return result;
        };
        auto tag = plain(page.name), text = plain(page.line);
        if (text.empty())
            return {};
        if (!lib.japanese && tag.empty() && text.starts_with("*: ")) {
            tag = "\x81\x96";
            text.erase(0, 3);
        }
        bool man = listed || tag == "Rodrigo Briscoletti" || tag == "Harry" || tag == "Sancho" || tag == "Priest" ||
                   tag == "Whitey" || tag == "Crispin" || tag == "Prince Albert" || tag == "Kon" ||
                   tag == son || tag == "\x90\x5f\x95\x83" || tag == "\x83\x54\x83\x93\x83\x60\x83\x87" ||
                   tag == "\x83\x8b\x83\x68\x83\x7d\x83\x93" || tag == "\x83\x77\x83\x93\x83\x8a\x81\x5b" ||
                   tag == "\x83\x49\x83\x57\x83\x8d\x83\x93" || tag == "\x83\x41\x83\x93\x83\x66\x83\x42" ||
                   tag == "\x83\x57\x83\x83\x83\x7e" || tag == "\x83\x5f\x83\x93\x83\x4a\x83\x93";
        if (!lib.japanese && !lib.spanish && !lib.official && english) {
            auto local = [](std::string &s) {
                for (auto [from, to] :
                     {std::pair<std::string_view, std::string_view>{"Rodrigo Briscoletti", "Ludman"},
                      {"Briscoletti", "Ludman"},
                      {"Nera", "Flora"},
                      {"Crispin", "Andy"},
                      {"Kon", "Jami"},
                      {"Harry", "Henry"}}) {
                    for (size_t i = 0; (i = s.find(from, i)) != s.npos; i += to.size())
                        s.replace(i, from.size(), to);
                }
            };
            local(tag);
            local(text);
        }
        std::string prefix;
        if (!tag.empty()) {
            prefix = man ? "@\x92\x6a@" : "@\x8f\x97@";
            if (!lib.japanese && tag != "\x81\x96")
                prefix = "[" + prefix;
            tag += lib.japanese ? "\x81\x75" : tag == "\x81\x96" ? "" : ": ";
        }
        auto line = tag + text;
        if (lib.official && !english)
            return story::guestLine(prefix + line);
        if (!lib.japanese)
            return prefix + line;
        auto trailing = [](std::string_view s) {
            return s.starts_with("\x81\x41") || s.starts_with("\x81\x42") || s.starts_with("\x81\x48") ||
                   s.starts_with("\x81\x49") || s.starts_with("\x81\x76");
        };
        unsigned width = 0;
        bool indent = false;
        for (size_t i = 0; i < line.size();) {
            const bool token = line[i] == '@';
            size_t bytes = token ? 4 : uint8_t(line[i]) >= 128 ? 2 : 1;
            if (bytes > line.size() - i)
                return {};
            unsigned w = token ? 4 : 1;
            auto word = std::string_view(line).substr(i, bytes);
            // Keep the last character with its closing punctuation.
            auto tail = std::string_view(line).substr(i + bytes);
            if (width + w > 18 || (width + w == 18 && trailing(tail) && !trailing(word))) {
                prefix += "\n\x81\x40\x81\x40";
                width = 2;
                indent = true;
            }
            if (!indent || word != "\x81\x40") {
                indent = false;
                prefix += word;
                width += w;
            }
            i += bytes;
        }
        return prefix;
    }
};
} // namespace companions
