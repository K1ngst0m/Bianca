#pragma once
#include "../engine/translation.hpp"
#include <algorithm>
#include <span>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace companions::story {
// The two character inventories contain the entire font and the twelve
// controller symbols. They must not be turned into dialogue.
constexpr bool characterInventory(unsigned id) {
    return id == 1000001 || id == 1009999;
}

struct EnglishEntry {
    unsigned id;
    uint32_t japanese, english;
    std::string_view text, variant{};
};

struct Supplement {
    static constexpr EnglishEntry messages[]{
#include "story_english.inc"
    };

    static constexpr EnglishEntry continuations[]{
#include "story_continuations.inc"
    };

    static std::string_view lookup(unsigned id, bool jp, std::string_view source, bool more = false) {
        std::span<const EnglishEntry> entries =
            more ? std::span<const EnglishEntry>(continuations) : std::span<const EnglishEntry>(messages);
        auto it = std::lower_bound(entries.begin(), entries.end(), id,
                                   [](const EnglishEntry &v, unsigned key) { return v.id < key; });
        const auto hash = bianca::detail::translation::fingerprint(source);
        for (; it != entries.end() && it->id == id; ++it) {
            if (hash && (jp ? it->japanese : it->english) == hash)
                return !jp && !it->variant.empty() ? it->variant : it->text;
        }
        return {};
    }

    static std::string_view parameter(std::string_view key) {
        if (key.size() == 2 && key.front() == 'W' && key.back() >= '0' && key.back() <= '9') return key.substr(1);
        if (key == "\x8e\xe5") return "hero";
        if (key == "\x90\xe6") return "leader";
        if (key == "\x8e\x71") return "son";
        if (key == "\x96\xba") return "daughter";
        if (key == "\x8d\xc8") return "wife";
        if (key == "\x91\xdc") return "bag";
        if (key == "\x95\x5e") return "cat";
        return {};
    }
    static bool effect(std::string_view key) {
        // Only known presentation instructions. The order and values come
        // from the disc, never from a template or imported cartridge.
        static constexpr std::string_view cues[]{
            "\x8a\x67", "SE12",   "SE14", "SP0.4F", "SP0.5F", "WT15", "WT20", "WT30", "WT80",   "WT130",
            "WT570",    "FS04",   "FS06", "FS07",   "FS15",   "FS17", "FS18", "FS19", "FS23",   "FS25",
            "BG18",     "CR",     "CW",   "EV09",   "EV64",   "EF33", "EF37", "EF38", "S00_00", "S00_10",
            "S01_20",   "S01_30", "WK03", "WK04",   "WK05",   "WK06", "WK07", "WK08", "WK09",   "WK10",
            "I211",     "I214",   "I218", "I219",   "I220",   "I228", "I256"};
        return std::find(std::begin(cues), std::end(cues), key) != std::end(cues);
    }

    static bool inflection(std::string_view key) {
        static constexpr std::string_view grammar[]{
            "AR",    "ALB",   "AL1",  "AGHS", "AGHM", "AU1",    "AU2", "AG1SS", "AGHSS", "AG3SS", "AB1",
            "AG2SS", "AG5SS", "AGHE", "AG1M", "AG1E", "AG1SSU", "AS1", "AS2",   "AS3",   "AS4",   "T3"};
        return std::find(std::begin(grammar), std::end(grammar), key) != std::end(grammar);
    }

    // Bind each argument exactly once, even if its position in English
    // changes. A missing argument, unused cue or unknown command is an error.
    static std::string bind(std::string_view source, std::string_view pattern, bool jp, std::string &prefix) {
        if (pattern.empty() || pattern.find_first_of("@%[]") != pattern.npos) return {};
        struct Slot {
            std::string_view name, token;
        };
        std::vector<Slot> slots;
        std::string voice;
        // One English creature cry has a malformed speaker prefix. Its
        // valid word slot starts at the second marker.
        if (!jp && source.starts_with("[\xe7\x94\xb7@@W1@")) source.remove_prefix(5);
        for (size_t pos = 0; pos < source.size();) {
            const unsigned char c = source[pos++];
            if ((c >= 0x81 && c <= 0x9f) || (c >= 0xe0 && c <= 0xfc)) {
                if (pos == source.size()) return {};
                ++pos;
                continue;
            }
            if (c != '@') continue;
            const auto end = source.find('@', pos);
            if (end == source.npos || end == pos || end - pos > 8) return {};
            auto key = source.substr(pos, end - pos);
            auto token = source.substr(pos - 1, end - pos + 2);
            pos = end + 1;
            if (key == "\x92\x6a" || key == "\x8f\x97" || key == "\x92\xe1" || key == "ME\x81\x96") {
                voice += token;
            } else if (auto name = parameter(key); !name.empty()) {
                slots.push_back({name, token});
            } else if (effect(key)) {
                slots.push_back({"~", token});
            } else if (jp || !inflection(key)) {
                return {};
            }
            // The English patch's article, pronoun and ordinal selectors
            // are inflections of its old wording. Our templates supply them.
        }
        std::string result;
        for (size_t i = 0; i < pattern.size();) {
            const auto ch = pattern[i++];
            std::string_view name;
            if (ch == '{') {
                auto end = pattern.find('}', i);
                if (end == pattern.npos) return {};
                name = pattern.substr(i, end - i);
                i = end + 1;
            } else if (ch == '~') {
                name = "~";
            } else {
                if (ch == '}' || ch < 32 || ch > 126) return {};
                result += ch;
                continue;
            }
            auto found = std::find_if(slots.begin(), slots.end(), [&](auto s) { return s.name == name; });
            if (found == slots.end()) return {};
            result += found->token;
            slots.erase(found);
        }
        if (!slots.empty()) return {};
        prefix = voice;
        return result;
    }
};
} // namespace companions::story
